#include "acpi.h"
#include "pit.h"
#include <arch/i686/io.h>
#include <core/memory.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/syscall.h>

// Where the BIOS leaves the pointer to the tables: at the end of the conventional memory,
// or in its own area
#define EBDA_BEGIN 0x00080000
#define EBDA_END 0x000A0000
#define BIOS_BEGIN 0x000E0000
#define BIOS_END 0x00100000
#define POINTER_ALIGNMENT 16

#define FIRST_VALID_ADDRESS 0x1000 // the first page isn't mapped
#define MAX_TABLE_SIZE 0x00400000

#define CONTROL_ENABLED 0x0001 // ACPI has the control, instead of the BIOS
#define CONTROL_SLEEP_TYPE_SHIFT 10
#define CONTROL_SLEEP_TYPE_MASK 0x1C00
#define CONTROL_SLEEP 0x2000

#define ENABLE_TIMEOUT 3000 // milliseconds
#define POWER_OFF_TIMEOUT 1000

// The bytecode of the tables
#define AML_ZERO 0x00
#define AML_ONE 0x01
#define AML_NAME 0x08
#define AML_BYTE 0x0A
#define AML_PACKAGE 0x12

typedef struct
{
  char Signature[8]; // "RSD PTR "
  uint8_t Checksum;
  char Manufacturer[6];
  uint8_t Revision;
  uint32_t RootTable;
} __attribute__((packed)) RootPointer;

typedef struct
{
  char Signature[4];
  uint32_t Length; // of all the table
  uint8_t Revision;
  uint8_t Checksum;
  char Creator[26];
} __attribute__((packed)) TableHeader;

_Static_assert(sizeof(RootPointer) == 20 && sizeof(TableHeader) == 36, "defined by the standard");

// "FACP"; only the beginning
typedef struct
{
  TableHeader Header;
  uint32_t FirmwareControl;
  uint32_t MainTable; // "DSDT"
  uint8_t Unused[4];
  uint32_t CommandPort;
  uint8_t EnableCommand;
  uint8_t DisableCommand;
  uint8_t Unused2[10];
  uint32_t ControlPortA;
  uint32_t ControlPortB; // 0 if there is only one
} __attribute__((packed)) FixedTable;

_Static_assert(offsetof(FixedTable, ControlPortA) == 64, "defined by the standard");

static bool g_CanPowerOff = false;
static uint16_t g_CommandPort, g_ControlPortA, g_ControlPortB;
static uint8_t g_EnableCommand;
static uint8_t g_SleepTypeA, g_SleepTypeB; // the values which mean "off"

static bool HasValidChecksum(const void *data, uint32_t size)
{
  uint8_t sum = 0;
  for (uint32_t i = 0; i < size; i++)
  {
    sum += ((const uint8_t *)data)[i];
  }
  return sum == 0;
}

static bool IsAccessible(uint32_t address, uint32_t size)
{
  uint32_t end;
  return address >= FIRST_VALID_ADDRESS && !__builtin_add_overflow(address, size, &end) &&
         (end <= USER_BASE || address >= USER_END);
}

// NULL if the table isn't valid. The signature can be NULL.
static const TableHeader *GetTable(uint32_t address, const char *signature)
{
  const TableHeader *table = (const TableHeader *)address;
  if (!IsAccessible(address, sizeof(TableHeader)) || table->Length < sizeof(TableHeader) ||
      table->Length > MAX_TABLE_SIZE || !IsAccessible(address, table->Length) ||
      (signature != NULL && memcmp(table->Signature, signature, sizeof(table->Signature)) != 0) ||
      !HasValidChecksum(table, table->Length))
  {
    return NULL;
  }
  return table;
}

static const TableHeader *FindRootTable(uint32_t begin, uint32_t end)
{
  for (uint32_t address = begin; address < end; address += POINTER_ALIGNMENT)
  {
    const RootPointer *pointer = (const RootPointer *)address;
    if (memcmp(pointer->Signature, "RSD PTR ", sizeof(pointer->Signature)) == 0 &&
        HasValidChecksum(pointer, sizeof(RootPointer)))
    {
      return GetTable(pointer->RootTable, "RSDT");
    }
  }
  return NULL;
}

// Reads a small number of the bytecode, and moves the position after it
static bool ReadNumber(const uint8_t **position, const uint8_t *end, uint8_t *numberOut)
{
  const uint8_t *code = *position;
  if (code < end && (*code == AML_ZERO || *code == AML_ONE))
  {
    *numberOut = *code;
    *position = code + 1;
    return true;
  }
  if (end - code >= 2 && *code == AML_BYTE)
  {
    *numberOut = code[1];
    *position = code + 2;
    return true;
  }
  return false;
}

// The values for each sleep state are in an object of the bytecode. A real driver runs all of
// it, but this one is always written in the same way: a name, and a package of numbers.
static bool FindSleepTypes(const TableHeader *table)
{
  const uint8_t *begin = (const uint8_t *)(table + 1);
  const uint8_t *end = (const uint8_t *)table + table->Length;

  for (const uint8_t *code = begin + 2; end - code >= 7; code++)
  {
    if (memcmp(code, "_S5_", 4) != 0 || code[4] != AML_PACKAGE ||
        !(code[-1] == AML_NAME || (code[-1] == '\\' && code[-2] == AML_NAME)))
    {
      continue;
    }

    const uint8_t *position = code + 5;
    position += 1 + (*position >> 6); // the length has from 1 to 4 bytes
    position += 1;                    // count of numbers
    if (ReadNumber(&position, end, &g_SleepTypeA) && ReadNumber(&position, end, &g_SleepTypeB))
    {
      return true;
    }
  }
  return false;
}

static bool ReadTables(void)
{
  const TableHeader *root = FindRootTable(EBDA_BEGIN, EBDA_END);
  if (root == NULL)
  {
    root = FindRootTable(BIOS_BEGIN, BIOS_END);
  }
  if (root == NULL)
  {
    return false;
  }

  const uint32_t *addresses = (const uint32_t *)(root + 1);
  uint32_t count = (root->Length - sizeof(TableHeader)) / sizeof(uint32_t);
  const FixedTable *fixed = NULL;
  bool hasSleepTypes = false;

  for (uint32_t i = 0; i < count; i++)
  {
    const TableHeader *table = GetTable(addresses[i], NULL);
    if (table == NULL)
    {
      continue;
    }
    if (memcmp(table->Signature, "FACP", 4) == 0 && table->Length >= sizeof(FixedTable))
    {
      fixed = (const FixedTable *)table;
      const TableHeader *mainTable = GetTable(fixed->MainTable, "DSDT");
      hasSleepTypes = hasSleepTypes || (mainTable != NULL && FindSleepTypes(mainTable));
    }
    else if (memcmp(table->Signature, "SSDT", 4) == 0) // more bytecode
    {
      hasSleepTypes = hasSleepTypes || FindSleepTypes(table);
    }
  }

  if (fixed == NULL || !hasSleepTypes || fixed->ControlPortA == 0)
  {
    return false;
  }
  g_CommandPort = fixed->CommandPort;
  g_EnableCommand = fixed->EnableCommand;
  g_ControlPortA = fixed->ControlPortA;
  g_ControlPortB = fixed->ControlPortB;
  return true;
}

void ACPI_Initialize(void)
{
  g_CanPowerOff = ReadTables();
  if (g_CanPowerOff)
  {
    dprintf("Found ACPI, with the power control at port %x.\n", g_ControlPortA);
  }
  else
  {
    dprintf("ACPI can't be used to turn off this computer.\n");
  }
}

static bool IsEnabled(void)
{
  return i686_inw(g_ControlPortA) & CONTROL_ENABLED;
}

static void Sleep(uint16_t port, uint8_t type)
{
  uint16_t value = i686_inw(port) & ~(CONTROL_SLEEP_TYPE_MASK | CONTROL_SLEEP);
  value |= (type << CONTROL_SLEEP_TYPE_SHIFT) & CONTROL_SLEEP_TYPE_MASK;
  i686_outw(port, value | CONTROL_SLEEP);
}

void ACPI_PowerOff(void)
{
  if (!g_CanPowerOff)
  {
    return;
  }
  dprintf("Turning off with ACPI.\n");

  if (!IsEnabled() && g_CommandPort != 0 && g_EnableCommand != 0)
  {
    i686_outb(g_CommandPort, g_EnableCommand);
    for (int i = 0; i < ENABLE_TIMEOUT / 10 && !IsEnabled(); i++)
    {
      PIT_Sleep(10);
    }
  }

  Sleep(g_ControlPortA, g_SleepTypeA);
  if (g_ControlPortB != 0)
  {
    Sleep(g_ControlPortB, g_SleepTypeB);
  }
  PIT_Sleep(POWER_OFF_TIMEOUT); // it isn't immediate
}

#include "pci.h"
#include <arch/i686/io.h>
#include <core/arrays.h>
#include <stddef.h>
#include <stdio.h>

#define ADDRESS_PORT 0xCF8
#define DATA_PORT 0xCFC
#define ADDRESS_ENABLE 0x80000000

// Registers of each device
#define REG_ID 0x00         // vendor, device
#define REG_CLASS 0x08      // revision, interface, subclass, class
#define REG_HEADER 0x0C     // the type is the third byte
#define REG_BUS_NUMBERS 0x18 // of a bridge: primary, secondary, last

#define NO_VENDOR 0xFFFF
#define HEADER_MULTIPLE_FUNCTIONS 0x80
#define HEADER_TYPE_MASK 0x7F
#define HEADER_TYPE_BRIDGE 1

#define DEVICES_PER_BUS 32
#define FUNCTIONS_PER_DEVICE 8
#define MAX_DEVICES 64

#define ANY_SUBCLASS 0xFF

static PCI_Device g_Devices[MAX_DEVICES];
static int g_Count = 0;

static uint32_t Read(int bus, int device, int function, int reg)
{
  i686_outl(ADDRESS_PORT, ADDRESS_ENABLE | (bus << 16) | (device << 11) | (function << 8) | reg);
  return i686_inl(DATA_PORT);
}

static void ScanBus(int bus);

// Returns the type of the header, or -1 if there is nothing
static int ScanFunction(int bus, int device, int function)
{
  uint32_t id = Read(bus, device, function, REG_ID);
  if ((id & 0xFFFF) == NO_VENDOR || g_Count == MAX_DEVICES)
  {
    return -1;
  }

  uint32_t class = Read(bus, device, function, REG_CLASS);
  int header = (Read(bus, device, function, REG_HEADER) >> 16) & 0xFF;

  g_Devices[g_Count++] = (PCI_Device){
      .Bus = bus,
      .Device = device,
      .Function = function,
      .VendorId = id & 0xFFFF,
      .DeviceId = id >> 16,
      .Class = class >> 24,
      .Subclass = (class >> 16) & 0xFF,
  };

  if ((header & HEADER_TYPE_MASK) == HEADER_TYPE_BRIDGE)
  {
    int secondary = (Read(bus, device, function, REG_BUS_NUMBERS) >> 8) & 0xFF;
    if (secondary > bus) // the numbers always increase, so this can't go around in circles
    {
      ScanBus(secondary);
    }
  }
  return header;
}

static void ScanBus(int bus)
{
  for (int device = 0; device < DEVICES_PER_BUS; device++)
  {
    int header = ScanFunction(bus, device, 0);
    if (header < 0 || !(header & HEADER_MULTIPLE_FUNCTIONS))
    {
      continue;
    }
    for (int function = 1; function < FUNCTIONS_PER_DEVICE; function++)
    {
      ScanFunction(bus, device, function);
    }
  }
}

void PCI_Initialize(void)
{
  // without a PCI bus, nothing remembers the address
  i686_outl(ADDRESS_PORT, ADDRESS_ENABLE);
  if (i686_inl(ADDRESS_PORT) != ADDRESS_ENABLE)
  {
    dprintf("There is no PCI bus.\n");
    return;
  }

  ScanBus(0);
  dprintf("Found %d PCI devices.\n", g_Count);
}

const PCI_Device *PCI_GetDevice(int index)
{
  return (index >= 0 && index < g_Count) ? &g_Devices[index] : NULL;
}

const char *PCI_GetTypeName(const PCI_Device *device)
{
  static const struct
  {
    uint8_t Class, Subclass;
    const char *Name;
  } types[] = {
      {0x01, 0x01, "IDE controller"},
      {0x01, 0x06, "SATA controller"},
      {0x01, 0x08, "NVMe disk"},
      {0x01, ANY_SUBCLASS, "Storage controller"},
      {0x02, 0x00, "Ethernet controller"},
      {0x02, ANY_SUBCLASS, "Network controller"},
      {0x03, ANY_SUBCLASS, "Display controller"},
      {0x04, ANY_SUBCLASS, "Multimedia device"},
      {0x05, ANY_SUBCLASS, "Memory controller"},
      {0x06, 0x00, "Host bridge"},
      {0x06, 0x01, "ISA bridge"},
      {0x06, 0x04, "PCI bridge"},
      {0x06, ANY_SUBCLASS, "Bridge"},
      {0x07, ANY_SUBCLASS, "Communication controller"},
      {0x08, ANY_SUBCLASS, "System device"},
      {0x09, ANY_SUBCLASS, "Input device"},
      {0x0C, 0x03, "USB controller"},
      {0x0C, 0x05, "SMBus controller"},
      {0x0C, ANY_SUBCLASS, "Serial bus controller"},
      {0x0D, ANY_SUBCLASS, "Wireless controller"},
  };

  for (size_t i = 0; i < SIZE(types); i++)
  {
    if (types[i].Class == device->Class &&
        (types[i].Subclass == device->Subclass || types[i].Subclass == ANY_SUBCLASS))
    {
      return types[i].Name;
    }
  }
  return "Unknown device";
}

const char *PCI_GetVendorName(const PCI_Device *device)
{
  static const struct
  {
    uint16_t Id;
    const char *Name;
  } vendors[] = {
      {0x1002, "AMD"},    {0x1013, "Cirrus Logic"}, {0x1022, "AMD"},     {0x10DE, "NVIDIA"},
      {0x10EC, "Realtek"}, {0x1234, "QEMU"},        {0x14E4, "Broadcom"}, {0x15AD, "VMware"},
      {0x1AF4, "Red Hat"}, {0x1B36, "Red Hat"},     {0x80EE, "VirtualBox"}, {0x8086, "Intel"},
  };

  for (size_t i = 0; i < SIZE(vendors); i++)
  {
    if (vendors[i].Id == device->VendorId)
    {
      return vendors[i].Name;
    }
  }
  return NULL;
}

#include "paging.h"
#include <stddef.h>
#include <sys/syscall.h>

#define ENTRY_COUNT 1024
#define LARGE_PAGE_SIZE (ENTRY_COUNT * PAGE_SIZE) // 4 MB

#define PAGE_PRESENT 0x001
#define PAGE_WRITABLE 0x002
#define PAGE_USER 0x004
#define PAGE_LARGE 0x080

#define CR0_EMULATE_FPU 0x00000004
#define CR0_WRITE_PROTECT 0x00010000
#define CR0_PAGING 0x80000000
#define CR4_LARGE_PAGES 0x00000010

_Static_assert(USER_BASE % LARGE_PAGE_SIZE == 0 && USER_END - USER_BASE == LARGE_PAGE_SIZE,
               "the area for programs must be covered by one page table");

typedef uint32_t PageTable[ENTRY_COUNT] __attribute__((aligned(PAGE_SIZE)));

static PageTable g_Directory;
static PageTable g_LowTable; // the first 4 MB, where the kernel is
static uint32_t *g_UserPages = NULL; // the page table of the current program

// defined in linker.ld
extern uint8_t __entry_start[];
extern uint8_t __data_start[];

static void ReloadPages(void)
{
  __asm__ volatile("mov %0, %%cr3" : : "r"(g_Directory) : "memory");
}

void i686_Paging_Initialize(void)
{
  for (uint32_t i = 0; i < ENTRY_COUNT; i++)
  {
    uint32_t address = i * PAGE_SIZE;
    bool isReadOnly = address >= (uint32_t)__entry_start && address < (uint32_t)__data_start;
    g_LowTable[i] = address | PAGE_PRESENT | (isReadOnly ? 0 : PAGE_WRITABLE);

    g_Directory[i] = (i * LARGE_PAGE_SIZE) | PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
  }

  g_LowTable[0] = 0; // so using a null pointer is an error

  g_Directory[0] = (uint32_t)g_LowTable | PAGE_PRESENT | PAGE_WRITABLE;
  g_Directory[USER_BASE / LARGE_PAGE_SIZE] = 0;

  uint32_t cr0, cr4;
  __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
  __asm__ volatile("mov %0, %%cr4" : : "r"(cr4 | CR4_LARGE_PAGES));
  ReloadPages();

  // We don't save the state of the FPU, so using it is an error
  __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
  __asm__ volatile("mov %0, %%cr0" : : "r"(cr0 | CR0_PAGING | CR0_WRITE_PROTECT | CR0_EMULATE_FPU) : "memory");
}

void i686_Paging_MapUser(uint32_t *pages, uint32_t address, uint32_t physicalAddress, bool writable)
{
  pages[(address - USER_BASE) / PAGE_SIZE] =
      physicalAddress | PAGE_PRESENT | PAGE_USER | (writable ? PAGE_WRITABLE : 0);
}

void i686_Paging_SetUserPages(uint32_t *pages)
{
  if (pages != g_UserPages) // reloading them is slow
  {
    g_UserPages = pages;
    g_Directory[USER_BASE / LARGE_PAGE_SIZE] =
        (pages != NULL) ? (uint32_t)pages | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER : 0;
    ReloadPages();
  }
}

bool i686_Paging_CheckUser(uint32_t address, uint32_t size, bool writable)
{
  if (g_UserPages == NULL || address < USER_BASE || address > USER_END || size > USER_END - address)
  {
    return false;
  }

  uint32_t required = PAGE_PRESENT | PAGE_USER | (writable ? PAGE_WRITABLE : 0);
  uint32_t end = address + size;

  for (uint32_t page = address & ~(PAGE_SIZE - 1); page < end; page += PAGE_SIZE)
  {
    if ((g_UserPages[(page - USER_BASE) / PAGE_SIZE] & required) != required)
    {
      return false;
    }
  }
  return true;
}

uint32_t i686_Paging_GetFaultAddress(void)
{
  uint32_t address;
  __asm__ volatile("mov %%cr2, %0" : "=r"(address));
  return address;
}

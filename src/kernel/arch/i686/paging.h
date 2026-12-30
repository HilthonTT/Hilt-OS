#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PAGE_SIZE 4096

// Virtual addresses are the same as the physical ones, and only the kernel can use
// them. The exception is the area for programs, from USER_BASE to USER_END.
void i686_Paging_Initialize(void);

// Each program has its own page table, which has the size of a page and starts empty
// (with zeros). This maps a page of the area for programs in one of them. The physical
// address must be a multiple of the page size.
void i686_Paging_MapUser(uint32_t *pages, uint32_t address, uint32_t physicalAddress, bool writable);

// Uses the page table of a program; NULL if no program is running
void i686_Paging_SetUserPages(uint32_t *pages);

// Can the current program access all of this memory?
bool i686_Paging_CheckUser(uint32_t address, uint32_t size, bool writable);

// The address which caused the last page fault
uint32_t i686_Paging_GetFaultAddress(void);

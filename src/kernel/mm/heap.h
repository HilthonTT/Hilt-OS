#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
  size_t Total;
  size_t Used; // including the overhead
} HeapStats;

void HEAP_Initialize(uintptr_t begin, uintptr_t end);
HeapStats HEAP_GetStats(void);

// The memory is not initialized. Returns NULL if there isn't enough.
void *kmalloc(size_t size);
void kfree(void *ptr);

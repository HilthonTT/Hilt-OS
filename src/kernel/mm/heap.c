#include "heap.h"

// First-fit allocator: the heap is a list of blocks, sorted by address, which
// covers all of it. Neighbouring free blocks are always merged.

#define ALIGNMENT 16

typedef struct Block
{
  struct Block *Previous;
  struct Block *Next;
  size_t Size; // without this header
  bool Used;
} __attribute__((aligned(ALIGNMENT))) Block;

static Block *g_FirstBlock = NULL;

static void MergeWithNext(Block *block)
{
  Block *next = block->Next;

  block->Size += sizeof(Block) + next->Size;
  block->Next = next->Next;
  if (block->Next != NULL)
  {
    block->Next->Previous = block;
  }
}

// Makes a block smaller, and creates a free block with what remains
static void Split(Block *block, size_t size)
{
  Block *rest = (Block *)((uint8_t *)(block + 1) + size);

  *rest = (Block){
      .Previous = block,
      .Next = block->Next,
      .Size = block->Size - size - sizeof(Block),
      .Used = false,
  };

  if (rest->Next != NULL)
  {
    rest->Next->Previous = rest;
  }
  block->Next = rest;
  block->Size = size;
}

void HEAP_Initialize(uintptr_t begin, uintptr_t end)
{
  begin = (begin + ALIGNMENT - 1) & ~(uintptr_t)(ALIGNMENT - 1);
  end &= ~(uintptr_t)(ALIGNMENT - 1);

  g_FirstBlock = (Block *)begin;
  *g_FirstBlock = (Block){.Size = end - begin - sizeof(Block)};
}

HeapStats HEAP_GetStats(void)
{
  HeapStats stats = {0, 0};

  for (const Block *block = g_FirstBlock; block != NULL; block = block->Next)
  {
    stats.Total += sizeof(Block) + block->Size;
    stats.Used += sizeof(Block) + (block->Used ? block->Size : 0);
  }

  return stats;
}

void *kmalloc(size_t size)
{
  if (size == 0 || size > SIZE_MAX - ALIGNMENT)
  {
    return NULL;
  }
  size = (size + ALIGNMENT - 1) & ~(size_t)(ALIGNMENT - 1);

  for (Block *block = g_FirstBlock; block != NULL; block = block->Next)
  {
    if (block->Used || block->Size < size)
    {
      continue;
    }

    if (block->Size - size > sizeof(Block))
    {
      Split(block, size);
    }
    block->Used = true;
    return block + 1;
  }

  return NULL;
}

void kfree(void *ptr)
{
  if (ptr == NULL)
  {
    return;
  }

  Block *block = (Block *)ptr - 1;
  block->Used = false;

  if (block->Next != NULL && !block->Next->Used)
  {
    MergeWithNext(block);
  }
  if (block->Previous != NULL && !block->Previous->Used)
  {
    MergeWithNext(block->Previous);
  }
}

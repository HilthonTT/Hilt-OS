#include "thread.h"
#include <arch/i686/io.h>
#include <arch/i686/switch.h>
#include <mm/heap.h>
#include <stdint.h>

#define MAX_THREADS 4

typedef struct
{
  uint32_t Esp; // when it isn't running
  bool IsWaiting;
} Thread;

static Thread g_Threads[MAX_THREADS]; // the first one is what runs since the start
static int g_ThreadCount = 1;
static int g_Current = 0;

bool THREAD_Create(void (*entry)(void), size_t stackSize)
{
  uint8_t *stack = kmalloc(stackSize);
  if (stack == NULL || g_ThreadCount == MAX_THREADS)
  {
    kfree(stack);
    return false;
  }

  g_Threads[g_ThreadCount] = (Thread){
      .Esp = i686_PrepareStack((uint32_t)(stack + stackSize), entry),
  };
  g_ThreadCount++;
  return true;
}

// Interrupts must be disabled
static void SwitchTo(int next)
{
  Thread *previous = &g_Threads[g_Current];
  g_Current = next;
  i686_SwitchStack(&previous->Esp, g_Threads[next].Esp);
}

static void WakeAll(void)
{
  for (int i = 0; i < g_ThreadCount; i++)
  {
    g_Threads[i].IsWaiting = false;
  }
}

void THREAD_Wait(void)
{
  uint32_t flags = i686_DisableInterrupts();
  g_Threads[g_Current].IsWaiting = true;

  for (int i = 1; i < g_ThreadCount; i++)
  {
    int next = (g_Current + i) % g_ThreadCount;
    if (!g_Threads[next].IsWaiting)
    {
      SwitchTo(next);
      i686_RestoreInterrupts(flags);
      return;
    }
  }

  // nobody has anything to do until something happens
  i686_WaitForInterrupt();
  i686_DisableInterrupts();
  WakeAll();
  i686_RestoreInterrupts(flags);
}

void THREAD_Preempt(void)
{
  uint32_t flags = i686_DisableInterrupts();
  WakeAll();
  if (g_ThreadCount > 1)
  {
    SwitchTo((g_Current + 1) % g_ThreadCount);
  }
  i686_RestoreInterrupts(flags);
}

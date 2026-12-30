#include "thread.h"
#include <arch/i686/gdt.h>
#include <arch/i686/io.h>
#include <arch/i686/paging.h>
#include <arch/i686/switch.h>
#include <mm/heap.h>
#include <stdint.h>

#define MAX_THREADS (PROCESS_MAX_COUNT + 2) // the shell and the desktop

typedef enum
{
  THREAD_UNUSED,
  THREAD_READY, // or running
  THREAD_WAITING,
  THREAD_FINISHED, // its stack has to be freed by another thread
} ThreadState;

typedef struct
{
  ThreadState State;
  uint32_t Esp; // when it isn't running
  uint8_t *Stack;
  uint32_t StackTop;
  Process *Process;
} Thread;

static Thread g_Threads[MAX_THREADS] = {{.State = THREAD_READY}}; // what runs since the start
static int g_Current = 0;

static void FreeFinishedThreads(void)
{
  for (int i = 0; i < MAX_THREADS; i++)
  {
    if (g_Threads[i].State == THREAD_FINISHED && i != g_Current)
    {
      kfree(g_Threads[i].Stack);
      g_Threads[i] = (Thread){.State = THREAD_UNUSED};
    }
  }
}

bool THREAD_Create(void (*entry)(void), size_t stackSize, Process *process)
{
  FreeFinishedThreads();
  for (int i = 0; i < MAX_THREADS; i++)
  {
    if (g_Threads[i].State != THREAD_UNUSED)
    {
      continue;
    }

    uint8_t *stack = kmalloc(stackSize);
    if (stack == NULL)
    {
      return false;
    }
    uint32_t top = (uint32_t)(stack + stackSize) & ~15u;
    uint32_t flags = i686_DisableInterrupts();
    g_Threads[i] = (Thread){
        .State = THREAD_READY,
        .Esp = i686_PrepareStack(top, entry),
        .Stack = stack,
        .StackTop = top,
        .Process = process,
    };
    i686_RestoreInterrupts(flags);
    return true;
  }
  return false;
}

Process *THREAD_GetProcess(void)
{
  return g_Threads[g_Current].Process;
}

// ---- Switching. Interrupts must be disabled ----

static void SwitchTo(int next)
{
  Thread *previous = &g_Threads[g_Current];
  Thread *thread = &g_Threads[next];

  g_Current = next;
  if (thread->Process != NULL)
  {
    i686_GDT_SetKernelStack(thread->StackTop); // for its next interrupt in ring 3
  }
  i686_Paging_SetUserPages(thread->Process != NULL ? thread->Process->Pages : NULL);
  i686_SwitchStack(&previous->Esp, thread->Esp);

  // we are back, or in another thread which just came back
  FreeFinishedThreads();
}

// Switches to the next thread that can run, so all of them have their turn. False if
// there isn't any other.
static bool SwitchToNext(void)
{
  for (int i = 1; i < MAX_THREADS; i++)
  {
    int next = (g_Current + i) % MAX_THREADS;
    if (g_Threads[next].State == THREAD_READY)
    {
      SwitchTo(next);
      return true;
    }
  }
  return false;
}

static void WakeAll(void)
{
  for (int i = 0; i < MAX_THREADS; i++)
  {
    if (g_Threads[i].State == THREAD_WAITING)
    {
      g_Threads[i].State = THREAD_READY;
    }
  }
}

void THREAD_Wait(void)
{
  uint32_t flags = i686_DisableInterrupts();
  g_Threads[g_Current].State = THREAD_WAITING;

  if (!SwitchToNext())
  {
    // nobody has anything to do until something happens
    i686_WaitForInterrupt();
    i686_DisableInterrupts();
    WakeAll();
  }
  i686_RestoreInterrupts(flags);
}

void THREAD_Preempt(void)
{
  uint32_t flags = i686_DisableInterrupts();
  WakeAll();
  SwitchToNext();
  i686_RestoreInterrupts(flags);
}

void THREAD_Exit(void)
{
  i686_DisableInterrupts();
  g_Threads[g_Current].State = THREAD_FINISHED;
  g_Threads[g_Current].Process = NULL;

  for (;;)
  {
    SwitchToNext(); // which only returns if everybody is waiting
    i686_WaitForInterrupt();
    i686_DisableInterrupts();
    WakeAll();
  }
}

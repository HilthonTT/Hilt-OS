#pragma once

#include <stdbool.h>
#include <stddef.h>

// Threads of the kernel. Inside of the kernel they are cooperative: another thread
// can only run when this one waits for something, so they don't need locks. Programs
// can be interrupted at any time.

bool THREAD_Create(void (*entry)(void), size_t stackSize);

// Waits for an interrupt, and lets other threads run in the meantime. It can return
// at any moment, so it must be called in a loop which checks if there is something to
// do. To not miss an interrupt, check it with interrupts disabled.
void THREAD_Wait(void);

// Runs the other threads. For the timer interrupt, while a program is running.
void THREAD_Preempt(void);

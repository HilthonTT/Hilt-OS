#pragma once

#include "process.h"
#include <stdbool.h>
#include <stddef.h>

// Threads of the kernel. Inside of the kernel they are cooperative: another thread
// can only run when this one waits for something, so they don't need locks. Programs,
// which have one thread each, can be interrupted at any time.

// The process is NULL for a thread which only belongs to the kernel. False if there
// isn't enough memory, or if there are too many threads.
bool THREAD_Create(void (*entry)(void), size_t stackSize, Process *process);

// Ends the current thread
void __attribute__((noreturn)) THREAD_Exit(void);

// The program that the current thread belongs to, or NULL
Process *THREAD_GetProcess(void);

// Waits for an interrupt, and lets other threads run in the meantime. It can return
// at any moment, so it must be called in a loop which checks if there is something to
// do. To not miss an interrupt, check it with interrupts disabled.
void THREAD_Wait(void);

// Runs the other threads. For the timer interrupt, while a program is running: this
// is how each one gets the same share of the processor.
void THREAD_Preempt(void);

[bits 32]

section .text

extern i686_ISR_Handler

; cpu pushes to the stack: eflags, cs, eip and, for some exceptions, an error code
; (preceded by ss and esp if the privilege level changes)

; Which exceptions push an error code: 8, 10-14, 17, 21, 29 and 30
ERROR_CODE_MASK equ (1 << 8) | (1 << 10) | (1 << 11) | (1 << 12) | (1 << 13) | (1 << 14) | (1 << 17) | (1 << 21) | (1 << 29) | (1 << 30)

; Generate the 256 interrupt entry points: isr_0, isr_1, ... isr_255
%macro ISR 1
isr_%1:
%if (%1 >= 32) || (((ERROR_CODE_MASK >> %1) & 1) == 0)
    push 0              ; push dummy error code
%endif
    push %1             ; push interrupt number
    jmp isr_common
%endmacro

%assign i 0
%rep 256
    ISR i
%assign i i+1
%endrep

isr_common:
    pusha               ; pushes in order: eax, ecx, edx, ebx, esp, ebp, esi, edi

    xor eax, eax        ; push ds
    mov ax, ds
    push eax

    mov ax, 0x10        ; use kernel data segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    cld                 ; the C code expects the direction flag to be clear
    push esp            ; pass pointer to stack to C, so we can access all the pushed information
    call i686_ISR_Handler
    add esp, 4

    pop eax             ; restore old segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa                ; pop what we pushed with pusha
    add esp, 8          ; remove error code and interrupt number
    iret                ; will pop: cs, eip, eflags (and ss, esp)

section .rodata

; void *const i686_ISR_EntryPoints[256]
global i686_ISR_EntryPoints
i686_ISR_EntryPoints:
%macro ISR_ADDRESS 1
    dd isr_%1
%endmacro

%assign i 0
%rep 256
    ISR_ADDRESS i
%assign i i+1
%endrep

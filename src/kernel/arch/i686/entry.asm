;
; Kernel entry point. Stage 2 calls it in 32-bit protected mode, with a pointer
; to the BootParams on the stack.
;

[bits 32]

KERNEL_STACK_SIZE equ 0x4000

extern KernelMain
extern __bss_start
extern __end

section .entry

global entry
entry:
    cli
    cld

    mov esi, [esp + 4]          ; BootParams

    ; clear bss (uninitialized data); this includes the stack, which isn't used yet
    mov edi, __bss_start
    mov ecx, __end
    sub ecx, edi
    xor eax, eax
    rep stosb

    ; switch from the bootloader's stack to our own
    mov esp, stack_top
    xor ebp, ebp

    push esi
    call KernelMain

.halt:
    cli
    hlt
    jmp .halt

section .bss

align 16
    resb KERNEL_STACK_SIZE
stack_top:

[bits 32]

; must match gdt.h
KERNEL_DATA_SEGMENT equ 0x10
USER_CODE_SEGMENT equ 0x18 | 3
USER_DATA_SEGMENT equ 0x20 | 3

EFLAGS_INTERRUPTS equ 0x202     ; enabled; bit 1 is always set

extern i686_GDT_SetKernelStack

section .text

; int __attribute__((cdecl)) i686_EnterUserMode(uint32_t eip, uint32_t esp);
global i686_EnterUserMode
i686_EnterUserMode:
    ; these belong to the caller
    push ebp
    push ebx
    push esi
    push edi

    mov esi, [esp + 20]         ; eip
    mov edi, [esp + 24]         ; esp

    ; Interrupts in ring 3 start with this stack, so they don't overwrite what we
    ; just saved
    mov [kernel_esp], esp
    push esp
    call i686_GDT_SetKernelStack
    add esp, 4

    cli                         ; until iret, the segments don't match
    mov ax, USER_DATA_SEGMENT
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; pretend that we return from an interrupt
    push USER_DATA_SEGMENT      ; ss
    push edi                    ; esp
    push EFLAGS_INTERRUPTS
    push USER_CODE_SEGMENT
    push esi                    ; eip

    ; don't leak anything to the program
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    iret

; void __attribute__((cdecl, noreturn)) i686_LeaveUserMode(int result);
global i686_LeaveUserMode
i686_LeaveUserMode:
    mov eax, [esp + 4]
    cli
    mov esp, [kernel_esp]       ; forget about everything that happened since then

    mov dx, KERNEL_DATA_SEGMENT
    mov ds, dx
    mov es, dx
    mov fs, dx
    mov gs, dx

    pop edi
    pop esi
    pop ebx
    pop ebp
    sti
    ret

section .bss
kernel_esp: resd 1

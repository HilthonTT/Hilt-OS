[bits 32]

; must match gdt.h
USER_CODE_SEGMENT equ 0x18 | 3
USER_DATA_SEGMENT equ 0x20 | 3

EFLAGS_INTERRUPTS equ 0x202     ; enabled; bit 1 is always set

section .text

; void __attribute__((cdecl, noreturn)) i686_EnterUserMode(uint32_t eip, uint32_t esp);
global i686_EnterUserMode
i686_EnterUserMode:
    mov esi, [esp + 4]          ; eip
    mov edi, [esp + 8]          ; esp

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

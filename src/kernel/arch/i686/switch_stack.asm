[bits 32]

section .text

; void __attribute__((cdecl)) i686_SwitchStack(uint32_t *oldEspOut, uint32_t newEsp);
global i686_SwitchStack
i686_SwitchStack:
    mov eax, [esp + 4]
    mov edx, [esp + 8]

    ; the caller expects that these don't change
    push ebp
    push ebx
    push esi
    push edi

    mov [eax], esp
    mov esp, edx

    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

; New threads start here, with the address of their function in ebx
global i686_StartThread
i686_StartThread:
    sti
    call ebx
    ud2                     ; it returned

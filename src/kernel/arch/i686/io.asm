[bits 32]

section .text

; void i686_outb(uint16_t port, uint8_t value);
global i686_outb
i686_outb:
    mov dx, [esp + 4]
    mov al, [esp + 8]
    out dx, al
    ret

; void i686_outw(uint16_t port, uint16_t value);
global i686_outw
i686_outw:
    mov dx, [esp + 4]
    mov ax, [esp + 8]
    out dx, ax
    ret

; uint8_t i686_inb(uint16_t port);
global i686_inb
i686_inb:
    mov dx, [esp + 4]
    xor eax, eax
    in al, dx
    ret

; void i686_Panic(void);
global i686_Panic
i686_Panic:
    cli
    hlt
    jmp i686_Panic      ; non-maskable interrupts can still wake up the CPU

; void i686_EnableInterrupts(void);
global i686_EnableInterrupts
i686_EnableInterrupts:
    sti
    ret

; uint32_t i686_DisableInterrupts(void);
global i686_DisableInterrupts
i686_DisableInterrupts:
    pushf
    pop eax
    cli
    ret

; void i686_RestoreInterrupts(uint32_t flags);
global i686_RestoreInterrupts
i686_RestoreInterrupts:
    push dword [esp + 4]
    popf
    ret

; void i686_WaitForInterrupt(void);
global i686_WaitForInterrupt
i686_WaitForInterrupt:
    sti                 ; takes effect after the next instruction, so an interrupt
    hlt                 ; can't sneak in between the two
    ret

;
; BIOS calls from protected mode.
;
; The BIOS only works in real mode, so every function here temporarily switches
; the CPU back to it. All pointers passed to the BIOS must be below 1 MB.
;

extern LoadGDT

%macro x86_EnterRealMode 0
    [bits 32]
    jmp word 18h:.pmode16         ; 1 - jump to 16-bit protected mode segment

.pmode16:
    [bits 16]
    ; 2 - load 16-bit data segments: the limits stay in effect in real mode
    mov ax, 20h
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; 3 - disable protected mode bit in cr0
    mov eax, cr0
    and al, ~1
    mov cr0, eax

    ; 4 - jump to real mode
    jmp word 00h:.rmode

.rmode:
    ; 5 - setup segments
    mov ax, 0
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; 6 - enable interrupts
    sti

%endmacro


%macro x86_EnterProtectedMode 0
    cli

    ; 1 - the BIOS may have left something else in ds
    mov ax, 0
    mov ds, ax
    call LoadGDT

    ; 2 - set protection enable flag in CR0
    mov eax, cr0
    or al, 1
    mov cr0, eax

    ; 3 - far jump into protected mode
    jmp dword 08h:.pmode

.pmode:
    ; we are now in protected mode!
    [bits 32]

    ; 4 - setup segment registers
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

%endmacro

; Start of a function which makes a BIOS call: creates a new call frame, saves
; the registers a cdecl function must preserve and enters real mode.
; The arguments are at [bp + 8], [bp + 12]...

%macro BiosFunctionBegin 0
    [bits 32]
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi

    x86_EnterRealMode
%endmacro

; End of a function which makes a BIOS call: goes back to protected mode and
; returns the value in eax.

%macro BiosFunctionEnd 0
    [bits 16]
    push eax

    x86_EnterProtectedMode

    pop eax
    cld                  ; the C code expects the direction flag to be clear
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
%endmacro

; Convert linear address to segment:offset address
; Args:
;    1 - linear address
;    2 - (out) target segment (e.g. es)
;    3 - (out) target 32-bit register to use (e.g. ebx)
;    4 - target lower 16-bit half of #3 (e.g. bx)

%macro LinearToSegOffset 4

    mov %3, %1      ; linear address to ebx
    shr %3, 4
    mov %2, %4
    mov %3, %1      ; linear address to ebx
    and %3, 0xf

%endmacro

section .text

; void x86_outb(uint16_t port, uint8_t value);
global x86_outb
x86_outb:
    [bits 32]
    mov dx, [esp + 4]
    mov al, [esp + 8]
    out dx, al
    ret

; bool x86_Disk_GetGeometry(uint8_t drive, uint16_t *sectorsOut, uint16_t *headsOut);
global x86_Disk_GetGeometry
x86_Disk_GetGeometry:
    BiosFunctionBegin

    mov dl, [bp + 8]     ; dl - disk drive
    mov ah, 08h
    mov di, 0            ; es:di - 0000:0000
    mov es, di
    stc
    int 13h

    mov eax, 1
    sbb eax, 0           ; 1 on success, 0 on fail
    jz .done

    ; sectors
    xor ch, ch           ; sectors - lower 6 bits in cl
    and cl, 3Fh
    LinearToSegOffset [bp + 12], es, esi, si
    mov [es:si], cx

    ; heads
    mov cl, dh           ; index of the last head - dh
    inc cx
    LinearToSegOffset [bp + 16], es, esi, si
    mov [es:si], cx

.done:
    BiosFunctionEnd


; bool x86_Disk_Reset(uint8_t drive);
global x86_Disk_Reset
x86_Disk_Reset:
    BiosFunctionBegin

    mov ah, 0
    mov dl, [bp + 8]     ; dl - drive
    stc
    int 13h

    mov eax, 1
    sbb eax, 0           ; 1 on success, 0 on fail

    BiosFunctionEnd


; bool x86_Disk_Read(uint8_t drive, uint16_t cylinder, uint16_t sector, uint16_t head,
;                    uint8_t count, void *lowerDataOut);
global x86_Disk_Read
x86_Disk_Read:
    BiosFunctionBegin

    mov dl, [bp + 8]     ; dl - drive

    mov ch, [bp + 12]    ; ch - cylinder (lower 8 bits)
    mov cl, [bp + 13]    ; cl - cylinder to bits 6-7
    shl cl, 6

    mov al, [bp + 16]    ; cl - sector to bits 0-5
    and al, 3Fh
    or cl, al

    mov dh, [bp + 20]    ; dh - head

    mov al, [bp + 24]    ; al - count

    LinearToSegOffset [bp + 28], es, ebx, bx

    mov ah, 02h
    stc
    int 13h

    mov eax, 1
    sbb eax, 0           ; 1 on success, 0 on fail

    BiosFunctionEnd


; bool x86_Disk_HasExtensions(uint8_t drive);
global x86_Disk_HasExtensions
x86_Disk_HasExtensions:
    BiosFunctionBegin

    mov ah, 41h
    mov bx, 55AAh
    mov dl, [bp + 8]     ; dl - drive
    stc
    int 13h

    mov eax, 0
    jc .done
    cmp bx, 0AA55h
    jne .done
    test cl, 1           ; bit 0 - extended reads are supported
    jz .done
    mov eax, 1

.done:
    BiosFunctionEnd


; bool x86_Disk_ExtendedRead(uint8_t drive, const DiskAddressPacket *packet);
global x86_Disk_ExtendedRead
x86_Disk_ExtendedRead:
    BiosFunctionBegin

    mov dl, [bp + 8]     ; dl - drive
    LinearToSegOffset [bp + 12], ds, esi, si

    mov ah, 42h
    stc
    int 13h

    mov eax, 1
    sbb eax, 0           ; 1 on success, 0 on fail

    BiosFunctionEnd


; bool x86_Memory_GetNextRegion(MemoryRegion *regionOut, uint32_t *continuationId);
global x86_Memory_GetNextRegion
x86_Memory_GetNextRegion:
    BiosFunctionBegin

    LinearToSegOffset [bp + 12], ds, esi, si
    mov ebx, [ds:si]     ; ebx - continuation id, 0 for the first call
    LinearToSegOffset [bp + 8], es, edi, di

    mov eax, 0E820h
    mov edx, 534D4150h   ; edx - signature "SMAP"
    mov ecx, 24          ; ecx - size of a region
    stc
    int 15h

    jc .fail
    cmp eax, 534D4150h
    jne .fail

    LinearToSegOffset [bp + 12], ds, esi, si
    mov [ds:si], ebx
    mov eax, 1
    jmp .done

.fail:
    mov eax, 0

.done:
    BiosFunctionEnd


; Turns the result of a VBE function (in ax) into a bool in eax:
; al = 4Fh if the function is supported, ah = 0 if it succeeded
%macro VbeResult 0
    cmp ax, 004Fh
    mov eax, 0
    jne .done
    mov eax, 1
.done:
%endmacro

; bool x86_Video_GetVbeInfo(void *infoOut);
global x86_Video_GetVbeInfo
x86_Video_GetVbeInfo:
    BiosFunctionBegin

    LinearToSegOffset [bp + 8], es, edi, di
    mov ax, 4F00h
    push ebp             ; some video BIOSes change ebp
    int 10h
    pop ebp

    VbeResult
    BiosFunctionEnd


; bool x86_Video_GetModeInfo(uint16_t mode, void *infoOut);
global x86_Video_GetModeInfo
x86_Video_GetModeInfo:
    BiosFunctionBegin

    LinearToSegOffset [bp + 12], es, edi, di
    mov cx, [bp + 8]
    mov ax, 4F01h
    push ebp
    int 10h
    pop ebp

    VbeResult
    BiosFunctionEnd


; bool x86_Video_SetMode(uint16_t mode);
global x86_Video_SetMode
x86_Video_SetMode:
    BiosFunctionBegin

    mov bx, [bp + 8]
    mov ax, 4F02h
    push ebp
    int 10h
    pop ebp

    VbeResult
    BiosFunctionEnd


; uint32_t x86_Video_GetFont(void);
global x86_Video_GetFont
x86_Video_GetFont:
    BiosFunctionBegin

    mov ax, 1130h        ; get font information
    mov bh, 06h          ; bh - which font: ROM 8x16
    push ebp
    int 10h              ; returns pointer to font in es:bp

    movzx ebx, bp
    xor eax, eax
    mov ax, es
    shl eax, 4
    add eax, ebx
    pop ebp

    BiosFunctionEnd

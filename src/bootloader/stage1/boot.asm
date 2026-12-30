;
; Stage 1: the boot sector.
;
; Loads stage 2 from the disk locations listed in stage2_location (filled in by
; the image build scripts) and jumps to it with:
;   - dl:  BIOS drive number
;   - esi: LBA of the file system this boot sector belongs to
;

org 0x7C00
bits 16

%define ENDL 0x0D, 0x0A


;
; FAT header
; These are only placeholders: when the image is created, mkfs.fat writes the
; real values. The space up to offset 90 is reserved for the larger FAT32 header.
;
jmp short start
nop

bdb_oem:                    db 'MSWIN4.1'           ; 8 bytes
bdb_bytes_per_sector:       dw 512
bdb_sectors_per_cluster:    db 1
bdb_reserved_sectors:       dw 1
bdb_fat_count:              db 2
bdb_dir_entries_count:      dw 0E0h
bdb_total_sectors:          dw 2880                 ; 2880 * 512 = 1.44MB
bdb_media_descriptor_type:  db 0F0h                 ; F0 = 3.5" floppy disk
bdb_sectors_per_fat:        dw 9                    ; 9 sectors/fat
bdb_sectors_per_track:      dw 18
bdb_heads:                  dw 2
bdb_hidden_sectors:         dd 0
bdb_large_sector_count:     dd 0

; extended boot record
ebr_drive_number:           db 0                    ; 0x00 floppy, 0x80 hdd, useless
                            db 0                    ; reserved
ebr_signature:              db 29h
ebr_volume_id:              db 12h, 34h, 56h, 78h   ; serial number, value doesn't matter
ebr_volume_label:           db 'NANOBYTE OS'        ; 11 bytes, padded with spaces
ebr_system_id:              db 'FAT12   '           ; 8 bytes

times 90-($-$$) db 0

;
; Code goes here
;

start:
    cli                         ; no interrupts until the stack is valid
    cld

    ; setup data segments
    mov ax, 0                   ; can't set ds/es directly
    mov ds, ax
    mov es, ax
    
    ; setup stack
    mov ss, ax
    mov sp, 0x7C00              ; stack grows downwards from where we are loaded in memory

    sti

    ; some BIOSes might start us at 07C0:0000 instead of 0000:7C00, make sure we are in the
    ; expected location
    push es
    push word .after
    retf

.after:

    ; BIOS should set DL to drive number
    mov [boot_drive], dl

    ; show loading message
    mov si, msg_loading
    call puts

    ; check extensions present
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    stc
    int 13h

    jc .no_disk_extensions
    cmp bx, 0xAA55
    jne .no_disk_extensions

    ; extensions are present
    mov byte [have_extensions], 1
    jmp .after_disk_extensions_check

.no_disk_extensions:
    mov byte [have_extensions], 0

.after_disk_extensions_check:
    ; load stage2
    mov si, stage2_location

    mov ax, STAGE2_LOAD_SEGMENT         ; set segment registers
    mov es, ax

    mov bx, STAGE2_LOAD_OFFSET

    mov dl, [boot_drive]

.next_range:
    ; each range is a 32-bit LBA and an 8-bit sector count; LBA 0 ends the list
    mov eax, [si]
    mov cl, [si + 4]
    add si, 5

    test eax, eax
    jz .read_finish

    ; Read one sector at a time. Without the disk extensions a single read can't
    ; cross a track boundary, and this way we never have to care about it.
.next_sector:
    call disk_read
    inc eax

    mov di, es                          ; advance by one sector (512 bytes = 32 paragraphs)
    add di, 32
    mov es, di

    dec cl
    jnz .next_sector
    jmp .next_range

.read_finish:
    ; jump to stage2
    mov esi, [bdb_hidden_sectors]       ; dl already contains the boot drive

    mov ax, STAGE2_LOAD_SEGMENT         ; set segment registers
    mov ds, ax
    mov es, ax

    jmp STAGE2_LOAD_SEGMENT:STAGE2_LOAD_OFFSET


;
; Error handlers
;

read_error:
    mov si, msg_read_failed
    call puts

wait_key_and_reboot:
    mov ah, 0
    int 16h                     ; wait for keypress
    jmp 0FFFFh:0                ; jump to beginning of BIOS, should reboot


;
; Prints a string to the screen
; Params:
;   - ds:si points to string
;
puts:
    ; save registers we will modify
    push si
    push ax
    push bx

.loop:
    lodsb               ; loads next character in al
    or al, al           ; verify if next character is null?
    jz .done

    mov ah, 0x0E        ; call bios interrupt
    mov bh, 0           ; set page number to 0
    int 0x10

    jmp .loop

.done:
    pop bx
    pop ax
    pop si
    ret

;
; Disk routines
;

;
; Converts an LBA address to a CHS address
; Parameters:
;   - ax: LBA address
; Returns:
;   - cx [bits 0-5]: sector number
;   - cx [bits 6-15]: cylinder
;   - dh: head
;

lba_to_chs:

    push ax
    push dx

    xor dx, dx                          ; dx = 0
    div word [bdb_sectors_per_track]    ; ax = LBA / SectorsPerTrack
                                        ; dx = LBA % SectorsPerTrack

    inc dx                              ; dx = (LBA % SectorsPerTrack + 1) = sector
    mov cx, dx                          ; cx = sector

    xor dx, dx                          ; dx = 0
    div word [bdb_heads]                ; ax = (LBA / SectorsPerTrack) / Heads = cylinder
                                        ; dx = (LBA / SectorsPerTrack) % Heads = head
    mov dh, dl                          ; dh = head
    mov ch, al                          ; ch = cylinder (lower 8 bits)
    shl ah, 6
    or cl, ah                           ; put upper 2 bits of cylinder in CL

    pop ax
    mov dl, al                          ; restore DL
    pop ax
    ret


;
; Reads a sector from a disk
; Parameters:
;   - eax: LBA address
;   - dl: drive number
;   - es:bx: memory address where to store read data
;
disk_read:

    push eax                            ; save registers we will modify
    push bx
    push cx
    push dx
    push si
    push di

    cmp byte [have_extensions], 1
    jne .no_disk_extensions

    ; with extensions
    mov [extensions_dap.lba], eax
    mov [extensions_dap.segment], es
    mov [extensions_dap.offset], bx

    mov ah, 0x42
    mov si, extensions_dap
    mov di, 3                           ; retry count
    jmp .retry

.no_disk_extensions:
    call lba_to_chs                     ; compute CHS
    mov ax, 0201h                       ; ah = read sectors, al = number of sectors
    mov di, 3                           ; retry count

.retry:
    pusha                               ; save all registers, we don't know what bios modifies
    stc                                 ; set carry flag, some BIOS'es don't set it
    int 13h                             ; carry flag cleared = success
    jnc .done                           ; jump if carry not set

    ; read failed
    popa
    call disk_reset

    dec di
    jnz .retry

    ; all attempts are exhausted
    jmp read_error

.done:
    popa

    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop eax                             ; restore registers modified
    ret


;
; Resets disk controller
; Parameters:
;   dl: drive number
;
disk_reset:
    pusha
    mov ah, 0
    stc
    int 13h
    jc read_error
    popa
    ret


msg_loading:            db 'Loading...', ENDL, 0
msg_read_failed:        db 'Read from disk failed!', ENDL, 0

boot_drive:             db 0
have_extensions:        db 0
extensions_dap:
    .size:              db 10h
                        db 0
    .count:             dw 1
    .offset:            dw 0
    .segment:           dw 0
    .lba:               dq 0

STAGE2_LOAD_SEGMENT     equ 0x0
STAGE2_LOAD_OFFSET      equ 0x500       ; must match src/bootloader/stage2/linker.ld

; must match STAGE2_LOCATION_OFFSET in build_scripts/image_common.sh
times 510-30-($-$$) db 0

stage2_location:        times 30 db 0

dw 0AA55h

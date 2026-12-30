;
; Master boot record: the first sector of a hard disk.
;
; Loads the boot sector of the active partition (stage 1) and jumps to it. The
; BIOS loads us at the address where the boot sector must go, so we have to move
; out of the way first.
;

org 0x0600
bits 16

%define ENDL 0x0D, 0x0A

LOAD_ADDR               equ 0x7C00
SECTOR_SIZE             equ 512
PARTITION_TABLE         equ 0x0600 + 446
PARTITION_ENTRY_SIZE    equ 16
PARTITION_LBA           equ 8                   ; offset in a partition entry
PARTITION_ACTIVE        equ 0x80
BOOT_SIGNATURE          equ 0xAA55

start:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, LOAD_ADDR
    sti

    ; move to 0x0600
    mov si, LOAD_ADDR
    mov di, 0x0600
    mov cx, SECTOR_SIZE / 2
    rep movsw
    jmp 0:.relocated

.relocated:
    ; find the active partition
    mov si, PARTITION_TABLE
    mov cx, 4

.next_partition:
    test byte [si], PARTITION_ACTIVE
    jnz .found
    add si, PARTITION_ENTRY_SIZE
    loop .next_partition

    mov si, msg_no_partition
    jmp fail

.found:
    ; Load its first sector. The CHS address in the partition table depends on
    ; the disk geometry, which BIOSes don't agree on, so use the LBA.
    mov eax, [si + PARTITION_LBA]
    mov [disk_address_packet.lba], eax

    push dx                             ; dl - drive number, set by the BIOS
    mov ah, 0x42
    mov si, disk_address_packet
    stc
    int 0x13
    pop dx

    mov si, msg_read_failed
    jc fail

    mov si, msg_not_bootable
    cmp word [LOAD_ADDR + SECTOR_SIZE - 2], BOOT_SIGNATURE
    jne fail

    jmp 0:LOAD_ADDR


; Prints the string at ds:si and stops
fail:
    lodsb
    test al, al
    jz .halt

    mov ah, 0x0E
    mov bh, 0
    int 0x10
    jmp fail

.halt:
    hlt
    jmp .halt


msg_no_partition:       db 'No active partition!', ENDL, 0
msg_read_failed:        db 'Read from disk failed!', ENDL, 0
msg_not_bootable:       db 'The active partition is not bootable!', ENDL, 0

disk_address_packet:
    .size:              db 0x10
                        db 0
    .count:             dw 1
    .offset:            dw LOAD_ADDR
    .segment:           dw 0
    .lba:               dq 0

; the rest of the sector contains the disk signature and the partition table
%if ($ - $$) > 440
    %error "the master boot record is too big"
%endif

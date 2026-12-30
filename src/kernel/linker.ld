ENTRY(entry)

/* must match KERNEL_LOAD_ADDR in src/libs/boot/bootparams.h */
phys = 0x00100000;

SECTIONS
{
    . = phys;

    .entry              : { __entry_start = .;      *(.entry)                   }
    .text               : { __text_start = .;       *(.text .text.*)            }
    .rodata             : { __rodata_start = .;     *(.rodata .rodata.*)        }

    /* everything before this is read-only; see arch/i686/paging.c */
    . = ALIGN(4096);
    .data               : { __data_start = .;       *(.data .data.*)            }
    .bss                : { __bss_start = .;        *(.bss .bss.*) *(COMMON)    }

    __end = .;

    /DISCARD/           : { *(.eh_frame) *(.comment) *(.note*) }
}

/* must match RAMDISK_LOAD_ADDR in src/libs/boot/bootparams.h */
ASSERT(__end <= 0x00400000, "the kernel is too big: it would overlap the ramdisk")

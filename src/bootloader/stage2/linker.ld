ENTRY(entry)

/* must match STAGE2_LOAD_OFFSET in src/bootloader/stage1/boot.asm */
phys = 0x00000500;

SECTIONS
{
    . = phys;

    .entry              : { __entry_start = .;      *(.entry)                   }
    .text               : { __text_start = .;       *(.text .text.*)            }
    .data               : { __data_start = .;       *(.data .data.*)            }
    .rodata             : { __rodata_start = .;     *(.rodata .rodata.*)        }
    __image_end = .;
    .bss                : { __bss_start = .;        *(.bss .bss.*) *(COMMON)    }

    __end = .;

    /DISCARD/           : { *(.eh_frame) *(.comment) *(.note*) }
}

/* stage 1 runs at 0x7C00, with its stack right below, while it loads this image */
ASSERT(__image_end <= 0x7A00, "stage2 is too big: it would overwrite stage1")

/* BIOS calls need our data and our stack (which starts at 0xFFF0) in the first 64 KB */
ASSERT(__end <= 0xE000, "stage2 leaves no room for its stack")

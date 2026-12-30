ENTRY(_start)

PHDRS
{
    code PT_LOAD FLAGS(5);  /* read and execute */
    data PT_LOAD FLAGS(6);  /* read and write */
}

SECTIONS
{
    . = 0x40000000;         /* USER_BASE in src/libs/sys/syscall.h */

    .text               : { *(.text .text.*)            } :code
    .rodata             : { *(.rodata .rodata.*)        } :code

    . = ALIGN(4096);
    .data               : { *(.data .data.*)            } :data
    .bss                : { *(.bss .bss.*) *(COMMON)    } :data

    /DISCARD/           : { *(.eh_frame) *(.comment) *(.note*) }
}

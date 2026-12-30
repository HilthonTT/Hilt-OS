; The fonts of the desktop; see tools/font

section .rodata

global g_FontData
align 4
g_FontData:
    incbin "kernel/assets/fonts.bin"

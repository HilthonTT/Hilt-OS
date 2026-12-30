; Where all the programs start. The kernel leaves argc and argv at the top of the stack.

[bits 32]

extern main
extern Exit

section .text

global _start
_start:
    call main               ; int main(int argc, char **argv)

    push eax
    call Exit

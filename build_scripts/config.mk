# Hard disk image size in bytes (16 MB)
MAKE_DISK_SIZE = 16777216

# Tools for programs which run on the host
export CFLAGS = -std=c11 -g -Wall -Wextra
export CC = gcc

# Tools for the bootloader and the kernel
export TARGET = i686-elf
export TARGET_ASM = nasm
export TARGET_ASMFLAGS = -f elf32 -g -F dwarf
export TARGET_CFLAGS = -std=c11 -g -O2 -Wall -Wextra
export TARGET_CC = $(TARGET)-gcc
export TARGET_OBJCOPY = $(TARGET)-objcopy

export BUILD_DIR = $(abspath build)

BINUTILS_VERSION = 2.37
BINUTILS_URL = https://ftp.gnu.org/gnu/binutils/binutils-$(BINUTILS_VERSION).tar.xz

GCC_VERSION = 11.2.0
GCC_URL = https://ftp.gnu.org/gnu/gcc/gcc-$(GCC_VERSION)/gcc-$(GCC_VERSION).tar.xz

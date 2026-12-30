NAME = stage2
SRC_ROOT = ../..
INCLUDES = libs
LINKER_SCRIPT = linker.ld
SOURCES = $(shell cd $(SRC_ROOT) && find bootloader/stage2 libs -type f \( -name "*.c" -o -name "*.asm" \) | sort)

include ../../../build_scripts/target.mk

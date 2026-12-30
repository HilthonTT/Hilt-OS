NAME = kernel
SRC_ROOT = ..
INCLUDES = kernel libs
LINKER_SCRIPT = linker.ld
SOURCES = $(shell cd $(SRC_ROOT) && find kernel libs -type f \( -name "*.c" -o -name "*.asm" \) | sort)

include ../../build_scripts/target.mk

# Every C file in this directory is a program. The results are in
# $(BUILD_DIR)/programs/, without an extension.

SRC_ROOT = ..
PROGRAMS = $(patsubst %.c, %, $(wildcard *.c))
# the file system of the OS has the same limit
LONG_NAMES = $(shell printf '%s\n' $(PROGRAMS) | grep '.\{9\}')
ifneq ($(LONG_NAMES),)
$(error The names of programs can have up to 8 characters: $(LONG_NAMES))
endif

OUT_DIR = $(BUILD_DIR)/programs
OBJ_DIR = $(BUILD_DIR)/programs.obj

# The last ones are parts of the kernel which don't depend on the rest of it. Only what a
# program uses is in the result.
LIB_SOURCES = programs/lib/start.asm programs/lib/hilt.c programs/lib/window.c \
	libs/core/ctype.c libs/core/date.c libs/core/format.c libs/core/memory.c libs/core/string.c \
	kernel/desktop/controls.c kernel/desktop/rect.c kernel/shell/calculator.c kernel/apps/text_buffer.c
LIB_OBJECTS = $(patsubst %, $(OBJ_DIR)/%.o, $(LIB_SOURCES))

override TARGET_CFLAGS += -Os -ffunction-sections -fdata-sections -ffreestanding -mgeneral-regs-only -fno-tree-loop-distribute-patterns \
	-I$(SRC_ROOT)/programs/lib -I$(SRC_ROOT)/libs -I$(SRC_ROOT)/kernel

.PHONY: all
.SECONDARY:

all: $(patsubst %, $(OUT_DIR)/%, $(PROGRAMS))

$(OUT_DIR)/%: $(OBJ_DIR)/programs/%.c.o $(LIB_OBJECTS) linker.ld
	@mkdir -p $(@D)
	@$(TARGET_CC) -T linker.ld -nostdlib -Wl,-s -Wl,--gc-sections -Wl,-z,max-page-size=4096 -o $@ $(OBJ_DIR)/programs/$*.c.o $(LIB_OBJECTS) -lgcc
	@echo "--> Created:  programs/$*"

$(OBJ_DIR)/%.c.o: $(SRC_ROOT)/%.c
	@mkdir -p $(@D)
	@$(TARGET_CC) $(TARGET_CFLAGS) -MMD -MP -c -o $@ $<

$(OBJ_DIR)/%.asm.o: $(SRC_ROOT)/%.asm
	@mkdir -p $(@D)
	@$(TARGET_ASM) $(TARGET_ASMFLAGS) -MD $(@:.o=.d) -o $@ $<

-include $(shell find $(OBJ_DIR) -name '*.d' 2>/dev/null)

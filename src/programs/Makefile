# Every C file in this directory is a program. The results are in
# $(BUILD_DIR)/programs/, without an extension.

SRC_ROOT = ..
PROGRAMS = $(patsubst %.c, %, $(wildcard *.c))
OUT_DIR = $(BUILD_DIR)/programs
OBJ_DIR = $(BUILD_DIR)/programs.obj
LIB_SOURCES = programs/lib/start.asm programs/lib/hilt.c \
	libs/core/ctype.c libs/core/format.c libs/core/memory.c libs/core/string.c
LIB_OBJECTS = $(patsubst %, $(OBJ_DIR)/%.o, $(LIB_SOURCES))

override TARGET_CFLAGS += -Os -ffreestanding -mgeneral-regs-only -fno-tree-loop-distribute-patterns \
	-I$(SRC_ROOT)/programs/lib -I$(SRC_ROOT)/libs -I$(SRC_ROOT)/kernel

.PHONY: all
.SECONDARY:

all: $(patsubst %, $(OUT_DIR)/%, $(PROGRAMS))

$(OUT_DIR)/%: $(OBJ_DIR)/programs/%.c.o $(LIB_OBJECTS) linker.ld
	@mkdir -p $(@D)
	@$(TARGET_CC) -T linker.ld -nostdlib -Wl,-s -Wl,-z,max-page-size=4096 -o $@ $(OBJ_DIR)/programs/$*.c.o $(LIB_OBJECTS) -lgcc
	@echo "--> Created:  programs/$*"

$(OBJ_DIR)/%.c.o: $(SRC_ROOT)/%.c
	@mkdir -p $(@D)
	@$(TARGET_CC) $(TARGET_CFLAGS) -MMD -MP -c -o $@ $<

$(OBJ_DIR)/%.asm.o: $(SRC_ROOT)/%.asm
	@mkdir -p $(@D)
	@$(TARGET_ASM) $(TARGET_ASMFLAGS) -MD $(@:.o=.d) -o $@ $<

-include $(shell find $(OBJ_DIR) -name '*.d' 2>/dev/null)

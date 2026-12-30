#
# Rules to build a flat binary which runs on the target. Used by stage 2 and the
# kernel, which must define:
#   NAME     - the results are $(BUILD_DIR)/$(NAME).bin and .elf (with debug info)
#   SRC_ROOT - path of the src/ directory
#   SOURCES  - C and assembly files, relative to SRC_ROOT
#   INCLUDES - directories with headers, relative to SRC_ROOT
#   LINKER_SCRIPT
#

OBJ_DIR = $(BUILD_DIR)/$(NAME)
OBJECTS = $(patsubst %, $(OBJ_DIR)/%.o, $(SOURCES))

# -mgeneral-regs-only: the FPU is never initialized
# -fno-tree-loop-distribute-patterns: don't turn the loops inside of memset() and
#  friends into calls to themselves
# (override: keep them when TARGET_CFLAGS is set on the command line)
override TARGET_CFLAGS += -ffreestanding -mgeneral-regs-only -fno-tree-loop-distribute-patterns \
	$(patsubst %, -I$(SRC_ROOT)/%, $(INCLUDES))

.PHONY: all clean

all: $(BUILD_DIR)/$(NAME).bin

$(BUILD_DIR)/$(NAME).bin: $(BUILD_DIR)/$(NAME).elf
	@$(TARGET_OBJCOPY) -O binary $< $@
	@echo "--> Created:  $(NAME).bin"

$(BUILD_DIR)/$(NAME).elf: $(OBJECTS) $(LINKER_SCRIPT)
	@$(TARGET_CC) -T $(LINKER_SCRIPT) -nostdlib -Wl,-Map=$(BUILD_DIR)/$(NAME).map -o $@ $(OBJECTS) -lgcc

$(OBJ_DIR)/%.c.o: $(SRC_ROOT)/%.c
	@mkdir -p $(@D)
	@$(TARGET_CC) $(TARGET_CFLAGS) -MMD -MP -c -o $@ $<
	@echo "--> Compiled: $*.c"

$(OBJ_DIR)/%.asm.o: $(SRC_ROOT)/%.asm
	@mkdir -p $(@D)
	@$(TARGET_ASM) $(TARGET_ASMFLAGS) -I$(SRC_ROOT)/ -MD $(@:.o=.d) -o $@ $<
	@echo "--> Compiled: $*.asm"

clean:
	@rm -rf $(OBJ_DIR) $(BUILD_DIR)/$(NAME).bin $(BUILD_DIR)/$(NAME).elf $(BUILD_DIR)/$(NAME).map

-include $(OBJECTS:.o=.d)

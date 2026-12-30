.PHONY: all clean

all: $(BUILD_DIR)/stage1.bin

$(BUILD_DIR)/stage1.bin: boot.asm
	@$(TARGET_ASM) -f bin -o $@ $<
	@echo "--> Created:  stage1.bin"

clean:
	@rm -f $(BUILD_DIR)/stage1.bin

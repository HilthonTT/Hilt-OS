.PHONY: all clean

all: $(BUILD_DIR)/mbr.bin

$(BUILD_DIR)/mbr.bin: mbr.asm
	@$(TARGET_ASM) -f bin -o $@ $<
	@echo "--> Created:  mbr.bin"

clean:
	@rm -f $(BUILD_DIR)/mbr.bin

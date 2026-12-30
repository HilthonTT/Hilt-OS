include build_scripts/config.mk

.PHONY: all floppy_image disk_image kernel bootloader mbr stage1 stage2 tools_fat \
	run run_disk debug test clean always

all: floppy_image disk_image tools_fat

include build_scripts/toolchain.mk

IMAGE_FILES = $(BUILD_DIR)/stage1.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin $(BUILD_DIR)/initrd.img
IMAGE_COMMON = build_scripts/image_common.sh

#
# Floppy image
#
floppy_image: $(BUILD_DIR)/main_floppy.img

$(BUILD_DIR)/main_floppy.img: $(IMAGE_FILES) build_scripts/make_floppy_image.sh $(IMAGE_COMMON)
	@./build_scripts/make_floppy_image.sh $@
	@echo "--> Created:  main_floppy.img"

#
# Disk image
#
disk_image: $(BUILD_DIR)/main_disk.raw

$(BUILD_DIR)/main_disk.raw: $(BUILD_DIR)/mbr.bin $(IMAGE_FILES) build_scripts/make_disk_image.sh $(IMAGE_COMMON)
	@./build_scripts/make_disk_image.sh $@ $(MAKE_DISK_SIZE)
	@echo "--> Created:  main_disk.raw"

#
# Ramdisk with the contents of rootfs/
#
$(BUILD_DIR)/initrd.img: $(shell find rootfs) build_scripts/make_initrd.sh | always
	@./build_scripts/make_initrd.sh $@ rootfs
	@echo "--> Created:  initrd.img"

#
# Bootloader
#
bootloader: mbr stage1 stage2

mbr: $(BUILD_DIR)/mbr.bin

$(BUILD_DIR)/mbr.bin: always
	@$(MAKE) --no-print-directory -C src/bootloader/mbr

stage1: $(BUILD_DIR)/stage1.bin

$(BUILD_DIR)/stage1.bin: always
	@$(MAKE) --no-print-directory -C src/bootloader/stage1

stage2: $(BUILD_DIR)/stage2.bin

$(BUILD_DIR)/stage2.bin: always
	@$(MAKE) --no-print-directory -C src/bootloader/stage2

#
# Kernel
#
kernel: $(BUILD_DIR)/kernel.bin

$(BUILD_DIR)/kernel.bin: always
	@$(MAKE) --no-print-directory -C src/kernel

#
# Tools
#
tools_fat: always
	@$(MAKE) --no-print-directory -C tools/fat

#
# Run
#
run: floppy_image
	@./scripts/run.sh floppy

run_disk: disk_image
	@./scripts/run.sh disk

debug: floppy_image
	@./scripts/debug.sh

test: all
	@python3 tests/run_tests.py

#
# Always
#
always:
	@mkdir -p $(BUILD_DIR)

#
# Clean
#
clean:
	@rm -rf $(BUILD_DIR)

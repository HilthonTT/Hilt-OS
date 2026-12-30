include build_scripts/config.mk

.PHONY: all floppy_image disk_image kernel bootloader mbr stage1 stage2 programs tools_fat \
	run run_disk debug test clean clean-disk always

all: floppy_image disk_image tools_fat

include build_scripts/toolchain.mk

IMAGE_FILES = $(BUILD_DIR)/stage1.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin $(BUILD_DIR)/initrd.img
IMAGE_COMMON = build_scripts/image_common.sh

ROOTFS = $(BUILD_DIR)/rootfs
PROGRAMS = $(patsubst src/programs/%.c, $(BUILD_DIR)/programs/%, $(wildcard src/programs/*.c))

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

$(BUILD_DIR)/main_disk.raw: $(BUILD_DIR)/mbr.bin $(ROOTFS) $(IMAGE_FILES) build_scripts/make_disk_image.sh $(IMAGE_COMMON)
	@./build_scripts/make_disk_image.sh $@ $(MAKE_DISK_SIZE) $(ROOTFS)
	@echo "--> Created:  main_disk.raw"

#
# The files of the OS: rootfs/ and the programs
#
$(ROOTFS): $(shell find rootfs) $(PROGRAMS)
	@rm -rf $@
	@cp -r rootfs $@
	@mkdir -p $@/bin
	@cp $(PROGRAMS) $@/bin
	@touch $@

programs: $(PROGRAMS)

$(PROGRAMS) &: always
	@$(MAKE) --no-print-directory -C src/programs

#
# Ramdisk with these files
#
$(BUILD_DIR)/initrd.img: $(ROOTFS) build_scripts/make_initrd.sh
	@./build_scripts/make_initrd.sh $@ $(ROOTFS)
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
# The hard disk stays, because it can have files of the user
clean:
	@find $(BUILD_DIR) -mindepth 1 -maxdepth 1 ! -name 'main_disk.raw*' -exec rm -rf {} + 2>/dev/null || true

clean-disk:
	@rm -f $(BUILD_DIR)/main_disk.raw $(BUILD_DIR)/main_disk.raw.files

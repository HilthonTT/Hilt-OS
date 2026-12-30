# Functions shared by the scripts which create bootable images

SECTOR_SIZE=512

# must match the location of stage2_location in src/bootloader/stage1/boot.asm
STAGE2_LOCATION_OFFSET=480

# The first bytes of the boot sector are a jump over the FAT header, which is
# written by mkfs.fat and must be preserved
BOOT_JUMP_SIZE=3
BOOT_CODE_OFFSET=90

# Prints the number of sectors that a file needs
file_sectors() {
    local size
    size=$(stat -c%s "$1")
    echo $(( (size + SECTOR_SIZE - 1) / SECTOR_SIZE ))
}

# Overwrites part of a file: write_at <file> <offset in bytes>, data comes from stdin
write_at() {
    dd of="$1" bs=1 seek="$2" conv=notrunc status=none
}

# Installs the boot sector: install_stage1 <file system image> <stage2 lba> <stage2 sectors>
install_stage1() {
    local target=$1 lba=$2 sectors=$3

    if (( sectors > 255 || lba > 255 )); then
        echo "Stage 2 is too big!" >&2
        return 1
    fi

    head -c $BOOT_JUMP_SIZE "$BUILD_DIR/stage1.bin" | write_at "$target" 0
    tail -c +$(( BOOT_CODE_OFFSET + 1 )) "$BUILD_DIR/stage1.bin" | write_at "$target" $BOOT_CODE_OFFSET

    # where to find stage 2: 32-bit little endian LBA, 8-bit sector count
    printf "$(printf '\\x%02x\\x00\\x00\\x00\\x%02x' "$lba" "$sectors")" |
        write_at "$target" $STAGE2_LOCATION_OFFSET
}

# Copies the files that stage 2 needs to a FAT file system
copy_boot_files() {
    mcopy -i "$1" "$BUILD_DIR/kernel.bin" "$BUILD_DIR/initrd.img" ::
}

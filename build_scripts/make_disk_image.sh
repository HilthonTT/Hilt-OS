#!/bin/bash

# Creates a bootable hard disk with a single partition. Stage 2 is in the unused
# space between the partition table and the partition.

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "Usage: $0 <image> <size in bytes>" >&2
    exit 1
fi

source "$(dirname "$0")/image_common.sh"

TARGET=$1
DISK_SECTORS=$(( ($2 + SECTOR_SIZE - 1) / SECTOR_SIZE ))
PARTITION=$TARGET.partition
PARTITION_LBA=2048
PARTITION_SECTORS=$(( DISK_SECTORS - PARTITION_LBA ))
STAGE2_LBA=1
STAGE2_SECTORS=$(file_sectors "$BUILD_DIR/stage2.bin")

if (( STAGE2_LBA + STAGE2_SECTORS > PARTITION_LBA )); then
    echo "Stage 2 is too big!" >&2
    exit 1
fi

# don't leave a broken image behind if something fails
trap 'rm -f "$TARGET"' ERR
trap 'rm -f "$PARTITION"' EXIT

# create partition table
rm -f "$TARGET" "$PARTITION"
truncate -s $(( DISK_SECTORS * SECTOR_SIZE )) "$TARGET"
parted -s "$TARGET" \
    mklabel msdos \
    mkpart primary fat16 ${PARTITION_LBA}s $(( DISK_SECTORS - 1 ))s \
    set 1 boot on

# this must not overwrite the partition table, which starts at offset 446
write_at "$TARGET" 0 <"$BUILD_DIR/mbr.bin"
dd if="$BUILD_DIR/stage2.bin" of="$TARGET" bs=$SECTOR_SIZE seek=$STAGE2_LBA conv=notrunc status=none

# create the partition in its own file, so there is no need for a loopback device
# (and root access); -h tells the bootloader where it starts
truncate -s $(( PARTITION_SECTORS * SECTOR_SIZE )) "$PARTITION"
mkfs.fat -h $PARTITION_LBA -n "HILT OS" "$PARTITION" >/dev/null
install_stage1 "$PARTITION" $STAGE2_LBA "$STAGE2_SECTORS"
copy_boot_files "$PARTITION"

dd if="$PARTITION" of="$TARGET" bs=$SECTOR_SIZE seek=$PARTITION_LBA conv=notrunc,sparse status=none

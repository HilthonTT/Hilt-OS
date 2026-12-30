#!/bin/bash

# Creates a bootable hard disk with two partitions: the first one has the kernel, and
# the second one the files of the user. Stage 2 is in the unused space between the
# partition table and the first partition.

set -euo pipefail

if [ $# -ne 3 ]; then
    echo "Usage: $0 <image> <size in bytes> <directory with the files>" >&2
    exit 1
fi

source "$(dirname "$0")/image_common.sh"

TARGET=$1
DISK_SECTORS=$(( ($2 + SECTOR_SIZE - 1) / SECTOR_SIZE ))
FILES=$3
PARTITION=$TARGET.partition
PARTITION_LBA=2048
PARTITION_SECTORS=16384 # 8 MB
DATA_LBA=$(( PARTITION_LBA + PARTITION_SECTORS ))
DATA_SECTORS=$(( DISK_SECTORS - DATA_LBA ))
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
    mkpart primary fat16 ${PARTITION_LBA}s $(( DATA_LBA - 1 ))s \
    mkpart primary fat16 ${DATA_LBA}s $(( DISK_SECTORS - 1 ))s \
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

# the kernel looks for this label: see src/kernel/fs/filesystem.h
rm -f "$PARTITION"
truncate -s $(( DATA_SECTORS * SECTOR_SIZE )) "$PARTITION"
mkfs.fat -F 16 -h $DATA_LBA -n "HILT DATA" "$PARTITION" >/dev/null
mcopy -s -i "$PARTITION" "$FILES"/* ::

dd if="$PARTITION" of="$TARGET" bs=$SECTOR_SIZE seek=$DATA_LBA conv=notrunc,sparse status=none

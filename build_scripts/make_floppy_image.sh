#!/bin/bash

# Creates a bootable 1.44 MB floppy. Stage 2 is in the reserved sectors of the
# file system, between the boot sector and the FAT.

set -euo pipefail

if [ $# -ne 1 ]; then
    echo "Usage: $0 <image>" >&2
    exit 1
fi

source "$(dirname "$0")/image_common.sh"

TARGET=$1
FLOPPY_SECTORS=2880
STAGE2_LBA=1
STAGE2_SECTORS=$(file_sectors "$BUILD_DIR/stage2.bin")

# don't leave a broken image behind if something fails
trap 'rm -f "$TARGET"' ERR

rm -f "$TARGET"
truncate -s $(( FLOPPY_SECTORS * SECTOR_SIZE )) "$TARGET"
mkfs.fat -F 12 -R $(( STAGE2_LBA + STAGE2_SECTORS )) -n "HILT OS" "$TARGET" >/dev/null

install_stage1 "$TARGET" $STAGE2_LBA "$STAGE2_SECTORS"
dd if="$BUILD_DIR/stage2.bin" of="$TARGET" bs=$SECTOR_SIZE seek=$STAGE2_LBA conv=notrunc status=none
copy_boot_files "$TARGET"

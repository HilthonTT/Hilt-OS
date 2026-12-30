#!/bin/bash

# Creates the ramdisk: a FAT12 file system with the contents of a directory

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "Usage: $0 <image> <directory>" >&2
    exit 1
fi

TARGET=$1
DIRECTORY=$2
SIZE_KB=896 # the bootloader and the kernel also need space in the floppy

trap 'rm -f "$TARGET"' ERR

rm -f "$TARGET"
mkfs.fat -F 12 -n "INITRD" -C "$TARGET" $SIZE_KB >/dev/null
mcopy -s -i "$TARGET" "$DIRECTORY"/* ::

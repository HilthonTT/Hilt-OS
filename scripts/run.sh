#!/bin/bash

# Boots the OS in QEMU: run.sh [floppy|disk] [QEMU options...]

set -euo pipefail

BUILD_DIR=$(dirname "$0")/../build
MEDIUM=${1:-floppy}
shift || true

case $MEDIUM in
floppy) DRIVE=(-drive "file=$BUILD_DIR/main_floppy.img,format=raw,if=floppy" -boot a) ;;
disk) DRIVE=(-drive "file=$BUILD_DIR/main_disk.raw,format=raw" -boot c) ;;
*)
    echo "Usage: $0 [floppy|disk] [QEMU options...]" >&2
    exit 1
    ;;
esac

exec qemu-system-i386 "${DRIVE[@]}" -serial stdio "$@"

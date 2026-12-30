#!/bin/bash

# Creates a bootable hard disk with two partitions: the first one has the kernel, and
# the second one the files of the user. Stage 2 is in the unused space between the
# partition table and the first partition.
#
# If the image already exists, the files which were created or changed in it are kept.
# To know which ones, <image>.files has the checksums of those that we installed.

set -euo pipefail

if [ $# -ne 3 ]; then
    echo "Usage: $0 <image> <size in bytes> <directory with the files>" >&2
    exit 1
fi

source "$(dirname "$0")/image_common.sh"

IMAGE=$1
MANIFEST=$IMAGE.files
TARGET=$IMAGE.new # the old image isn't touched until everything worked
DISK_SECTORS=$(( ($2 + SECTOR_SIZE - 1) / SECTOR_SIZE ))
FILES=$(realpath "$3")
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

WORK=$(mktemp -d)
trap 'rm -rf "$TARGET" "$PARTITION" "$WORK"' EXIT

# Is a virtual machine writing to the image? QEMU locks byte 101 of the file for that.
is_in_use() {
    awk -v inode="$(stat -c %i "$1")" '
        $2 == "OFDLCK" { split($6, id, ":"); if (id[3] == inode && $7 <= 101 && ($8 == "EOF" || $8 >= 101)) found = 1 }
        END { exit !found }' /proc/locks 2>/dev/null
}

# Copies what the user created or changed in the old image to a directory
keep_user_files() {
    local destination=$1 old=$WORK/old data=$IMAGE@@$(( DATA_LBA * SECTOR_SIZE )) contents path name

    if ! contents=$(mdir -b -i "$data" ::); then
        echo "Can't read the files in $IMAGE. Move it somewhere else to create a new one." >&2
        return 1
    fi
    if [ -z "$contents" ]; then
        return
    fi
    mkdir "$old"
    mcopy -s -n -m -i "$data" '::*' "$old"

    while IFS= read -r -d '' path; do
        name=${path,,} # the kernel writes short names in upper case
        if [ -d "$old/$path" ]; then
            mkdir -p "$destination/$name"
        elif [ ! -f "$MANIFEST" ] && [[ $name == bin/* ]]; then
            continue # from before we had checksums: it's one of our programs
        elif ! grep -qxF "$(sha256sum <"$old/$path" | cut -d' ' -f1)  $name" "$MANIFEST" 2>/dev/null; then
            if ! cmp -s "$old/$path" "$destination/$name"; then
                echo "    Kept:     $name"
            fi
            cp -p "$old/$path" "$destination/$name"
        fi
    done < <(cd "$old" && find . -mindepth 1 -printf '%P\0')
}

cp -r "$FILES" "$WORK/new"
if [ -f "$IMAGE" ]; then
    if is_in_use "$IMAGE"; then
        echo "$IMAGE is in use. Turn off the virtual machine first." >&2
        exit 1
    fi
    keep_user_files "$WORK/new"
fi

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
mcopy -s -m -i "$PARTITION" "$WORK/new"/* ::

dd if="$PARTITION" of="$TARGET" bs=$SECTOR_SIZE seek=$DATA_LBA conv=notrunc,sparse status=none

(cd "$FILES" && find . -type f -printf '%P\0' | xargs -0 sha256sum) >"$WORK/manifest"
mv "$TARGET" "$IMAGE"
mv "$WORK/manifest" "$MANIFEST"

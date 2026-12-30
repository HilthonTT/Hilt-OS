#!/bin/bash

# Creates the files of a release: images which don't have anything of the user, their
# checksums, and the text for the page of the release. Run "make" before.

set -euo pipefail

if [ $# -ne 1 ]; then
    echo "Usage: $0 <directory>" >&2
    exit 1
fi

SCRIPTS=$(realpath "$(dirname "$0")")
export BUILD_DIR=${BUILD_DIR:-$SCRIPTS/../build}
DIRECTORY=$1
VERSION=$(sed -n 's/^#define OS_VERSION "\(.*\)"$/\1/p' "$SCRIPTS/../src/kernel/version.h")
DISK_SIZE=$(sed -n 's/^MAKE_DISK_SIZE = //p' "$SCRIPTS/config.mk")
NAME=hilt-os-$VERSION

if [ -e "$DIRECTORY" ]; then
    echo "$DIRECTORY already exists." >&2
    exit 1
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$DIRECTORY"
DIRECTORY=$(realpath "$DIRECTORY")

cp "$BUILD_DIR/main_floppy.img" "$DIRECTORY/$NAME-floppy.img"

# not the one in build/, which can have files of the user
"$SCRIPTS/make_disk_image.sh" "$WORK/$NAME-disk.raw" "$DISK_SIZE" "$BUILD_DIR/rootfs"
(cd "$WORK" && python3 -m zipfile -c "$DIRECTORY/$NAME-disk.zip" "$NAME-disk.raw")

(cd "$DIRECTORY" && sha256sum "$NAME"-* >SHA256SUMS)

cat >"$DIRECTORY/notes.md" <<EOF
Images of Hilt OS $VERSION, a hobby operating system for 32-bit x86. They are meant for a
virtual machine: it isn't tested on real computers.

| | |
|---|---|
| \`$NAME-disk.zip\` | Hard disk, where files are saved. Extract it first. |
| \`$NAME-floppy.img\` | Floppy disk. Files are only kept in memory. |

To run them with [QEMU](https://www.qemu.org/download/):

\`\`\`sh
qemu-system-i386 -drive file=$NAME-disk.raw,format=raw
qemu-system-i386 -drive file=$NAME-floppy.img,format=raw,if=floppy -boot a
\`\`\`

Click on the window to use the mouse in it, and press Ctrl+Alt+G to release it.

GitHub Actions built these files from the source code of this tag, and ran the tests.
To check where a file comes from: \`gh attestation verify <file> --repo ${GITHUB_REPOSITORY:-<owner>/<repository>}\`.

SHA-256:

\`\`\`
$(cat "$DIRECTORY/SHA256SUMS")
\`\`\`
EOF

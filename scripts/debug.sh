#!/bin/bash

# Boots the floppy image in Bochs, with the graphical debugger

set -euo pipefail

# Bochs looks for bx_enh_dbg.ini in the current directory
cd "$(dirname "$0")/bochs"
exec bochs -q -f bochsrc.txt

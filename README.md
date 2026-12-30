# Hilt OS

A small 32-bit x86 operating system, written from scratch in C and assembly: a
two-stage bootloader, a kernel with its own drivers and file system, programs which
run in user mode, and a graphical desktop.

It started by following the
[**nanobyte** "Building an OS" YouTube series](https://www.youtube.com/playlist?list=PLFjM7v6KGMpiH2G-kT781ByCNC_0pKpPN)
and continues from there. This is a learning project.

![A tour of the desktop](docs/images/desktop.gif)

| | |
|---|---|
| ![Windows on the desktop](docs/images/desktop.png) | ![Terminal](docs/images/terminal.png) |
| ![Settings, with the night wallpaper](docs/images/night.png) | ![Notes, with the forest wallpaper](docs/images/forest.png) |
| ![Writing a BASIC program](docs/images/basic.gif) | ![Snake](docs/images/snake.gif) |
| ![Launcher](docs/images/launcher.png) | ![Graphics demo](docs/images/gradient.gif) |
| ![Kernel panic](docs/images/panic.png) |

## Features

- **Desktop** with glass windows, a dock, a launcher, a clock and a calendar. Its
  applications are a terminal, a file manager, notes, a picture viewer, a calculator and
  the settings
- **Wallpapers**: the landscapes are made by
  [a program in this repository](tools/wallpaper/main.c), and any JPEG image can be used
- **Programs** in user mode (ring 3), loaded from ELF files. Each one can only use its
  own memory: if it crashes, the rest of the system continues. Ctrl+C stops it
- **Files** are saved on the hard disk, in a FAT16 partition with the contents of
  [`rootfs/`](rootfs). From a floppy, they are only kept in memory
- **Shell** with line editing, history, completion of names (Tab), pipes (`|`), and
  saving the output to a file (`>` and `>>`)
- **Memory protection**: the code of the kernel is read-only, and programs can't
  access anything of the kernel
- **Drivers**: ATA hard disks, PS/2 keyboard and mouse, framebuffer, timer (PIT), real
  time clock and serial port
- **Boots from a floppy or a hard disk**, from FAT12, FAT16 or FAT32
- Works without the desktop too: with little memory it uses the whole screen as a
  console, and without a graphics mode, the [80x25 text mode](docs/images/text-mode.png)

| Commands | |
|---|---|
| `ls`, `tree`, `cd`, `pwd`, `cat`, `hexdump` | Explore the files |
| `edit`, `open` | Edit a file in the terminal, or open it in a window |
| `touch`, `mkdir`, `cp`, `mv`, `rm` | Change the files |
| `echo`, `calc`, `date`, `history`, `clear`, `help` | Tools |
| `sysinfo`, `meminfo`, `uptime` | Show information about the system |
| `crash` | Divide by zero in the kernel, to see a kernel panic |
| `reboot`, `shutdown` | `shutdown` only works in virtual machines, because there is no ACPI driver |
| `snake`, `gradient` | A game and a graphics demo |

| Programs | |
|---|---|
| `basic` | BASIC interpreter: `basic` is interactive, `basic file.bas` runs a file |
| `grep`, `sort`, `wc` | Work with text, from a file or a pipe |
| `tetris`, `life` | Tetris, and Conway's Game of Life |
| `fault` | Breaks the rules in different ways, to show the memory protection |
| `hello` | A minimal example |

### Limitations

It runs one program at a time. File names have up to 8 characters, plus 3 for the
extension. There is no network, sound or USB driver (USB keyboards and mice only work if
the BIOS emulates PS/2 ones). It is tested in QEMU and Bochs, not on real computers.

### Writing a program

Every C file in [`src/programs/`](src/programs) becomes a program in `/bin`. Its library
is [`hilt.h`](src/programs/lib/hilt.h), and [`hello.c`](src/programs/hello.c) is a good
start:

```c
#include <hilt.h>

int main(int argc, char **argv)
{
  printf("Hello, %s!\n", (argc > 1) ? argv[1] : "world");
  return 0;
}
```

## Building

On Debian or Ubuntu, install the dependencies:

```sh
sudo apt install build-essential nasm mtools dosfstools parted qemu-system-x86 \
    wget xz-utils bison flex texinfo libgmp-dev libmpfr-dev libmpc-dev
```

Build the cross-compiler (binutils and GCC for `i686-elf`). This takes a few
minutes and is only needed once; the result is in `toolchain/`:

```sh
make toolchain
```

Then build the OS. This doesn't need root access:

```sh
make
```

The results are in `build/`:

| File | |
|---|---|
| `main_floppy.img` | Bootable 1.44 MB floppy |
| `main_disk.raw` | Bootable 32 MB hard disk: a partition for the kernel, and one for the files |
| `initrd.img` | Ramdisk, included in both |
| `programs/` | The programs |
| `mbr.bin`, `stage1.bin`, `stage2.bin`, `kernel.bin` | Parts of the OS |
| `stage2.elf`, `kernel.elf` | The same, with debug information for GDB |
| `tools/fat.out` | Tool to read FAT images |

## Running

```sh
make run_disk   # boot the hard disk in QEMU
make run        # boot the floppy in QEMU
make debug      # boot the floppy in Bochs, with its graphical debugger
```

Click on the QEMU window to use the mouse in it, and press Ctrl+Alt+G to release it.

The files you save are in `build/main_disk.raw`. **If you change the source code, `make`
creates that image again, without them.** Copy it somewhere else to keep them.

To use your own wallpaper, copy a JPEG image (not a progressive one) to
`rootfs/pictures/`, run `make`, and choose it in Settings. Its name can have up to 8
characters, plus `.jpg`.

Everything that is printed also goes to the serial port, which QEMU shows in the
terminal. `scripts/run.sh` passes any other options to QEMU. For example, to debug
the kernel with GDB:

```sh
scripts/run.sh floppy -s -S
gdb build/kernel.elf -ex "target remote :1234" -ex "hbreak KernelMain" -ex continue
```

## Testing

```sh
make test
```

This runs unit tests on the host, compares our FAT driver with `mtools` and
`fsck.fat`, and boots both images in QEMU, where it presses keys, moves the mouse and
checks the output. It also turns off the virtual computer right after saving a file, and
runs programs which try to break the kernel.
`python3 scripts/capture.py` updates the pictures in this file (it needs `ffmpeg`).

## How it boots

1. On a hard disk, the BIOS loads the **master boot record**
   ([`mbr.asm`](src/bootloader/mbr/mbr.asm)), which loads the first sector of the
   active partition. On a floppy, the BIOS does that by itself.
2. That sector is **stage 1** ([`boot.asm`](src/bootloader/stage1/boot.asm)). It
   loads stage 2 from a list of sectors, which the image build scripts write in it:
   the reserved sectors of the file system on a floppy, or the space before the
   partition on a hard disk.
3. **Stage 2** ([`stage2/`](src/bootloader/stage2)) switches to 32-bit protected
   mode. It goes back to real mode every time it needs the BIOS: to get the memory
   map, to load `kernel.bin` and `initrd.img` from the FAT file system, and to set
   the graphics mode.
4. The **kernel** ([`main.c`](src/kernel/main.c)) gets all of that information in
   a [`BootParams`](src/libs/boot/bootparams.h) structure. It sets up the heap, the
   console, interrupts, paging and drivers. Then it mounts the data partition of the hard
   disk, or the ramdisk if there isn't any, and starts the desktop and the shell in two
   threads.

| Address | |
|---|---|
| `0x00000500` | Stage 2, and its stack up to `0x0000FFF0` |
| `0x00007C00` | Stage 1 |
| `0x00020000` | Stage 2 disk buffer |
| `0x00100000` | Kernel |
| `0x00400000` | Ramdisk, followed by the heap |
| `0x40000000` | The program which is running (virtual address) |

## Repository layout

```
├── src/
│   ├── bootloader/
│   │   ├── mbr/            # master boot record, for hard disks
│   │   ├── stage1/         # boot sector
│   │   └── stage2/         # loads the kernel
│   ├── kernel/
│   │   ├── arch/i686/      # GDT, IDT, interrupts, paging, user mode, port I/O
│   │   ├── hal/            # hardware abstraction layer
│   │   ├── drivers/        # disk, keyboard, mouse, timer, clock, serial port
│   │   │   └── console/    # text console, framebuffer and VGA text mode
│   │   ├── mm/             # memory map and heap
│   │   ├── fs/             # files, on the disk or in memory
│   │   ├── shell/          # status bar, command line and commands
│   │   ├── process/        # programs, system calls and threads
│   │   ├── desktop/        # graphics, windows, dock, icons, JPEG decoder
│   │   │   └── apps/       # terminal, files, notes, pictures, calculator, settings
│   │   ├── assets/         # fonts
│   │   └── apps/           # text editor, snake and the graphics demo
│   ├── programs/           # programs which run in user mode, and their library
│   └── libs/               # shared by the bootloader, the kernel and the tools
│       ├── boot/           # what the bootloader tells the kernel
│       ├── core/           # strings, memory, printf formatting
│       ├── fat/            # FAT driver
│       └── sys/            # numbers of the system calls
├── rootfs/                 # files of the OS
├── tools/fat/              # reads files from FAT images on the host
├── tools/font/             # converts the fonts; not needed to build the OS
├── tools/wallpaper/        # draws the landscapes; not needed to build the OS
├── tests/                  # unit tests and tests in QEMU
├── build_scripts/          # configuration, build rules and image creation
├── scripts/                # run, debug and take screenshots
└── docs/images/
```

The `fat` tool uses the same driver as the OS, so it is useful to debug it:

```sh
build/tools/fat.out build/initrd.img /                    # list a directory
build/tools/fat.out build/initrd.img docs/boot.txt        # print a file
build/tools/fat.out build/main_disk.raw / 2048            # partition at sector 2048
```

## Cleaning

```sh
make clean                # remove build/
make clean-toolchain      # remove the sources and build files of the cross-compiler
make clean-toolchain-all  # remove the cross-compiler
```

## Credits

The bootloader, the interrupt handling and the general structure come from the
[nanobyte "Building an OS" series](https://www.youtube.com/playlist?list=PLFjM7v6KGMpiH2G-kT781ByCNC_0pKpPN).

The fonts of the desktop are made from [Inter](https://rsms.me/inter) and
[JetBrains Mono](https://www.jetbrains.com/mono), under the
[SIL Open Font License](src/kernel/assets/LICENSE.txt). The look of the desktop is inspired
by [justOS](https://github.com/justapps-it/justOS); no code or images were taken from it.

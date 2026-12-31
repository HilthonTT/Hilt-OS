<p align="center"><img src="docs/images/logo.svg" width="112" alt="Logo of Hilt OS"></p>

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
| ![Start menu](docs/images/start.png) | ![Searching in the start menu](docs/images/search.png) |
| ![Tiled windows](docs/images/tiling.png) | ![Paint, with the light theme](docs/images/light.png) |
| ![Tetris and Mines at the same time](docs/images/programs.png) | ![Kernel panic](docs/images/panic.png) |
| ![Writing a BASIC program](docs/images/basic.gif) | ![Snake](docs/images/snake.gif) |
| ![Graphics demo](docs/images/gradient.gif) | ![Files, and its menu](docs/images/files.png) |

## Features

- **Desktop** in black, white and gray, with a taskbar, four workspaces, notifications and
  a calendar. Its applications are a terminal, a file manager, notes, a picture viewer,
  Paint, a system monitor, a calculator and the settings
- **File manager** which creates, renames, copies, moves and deletes files and folders, with
  a menu on the right button
- **Start menu** which searches in applications, actions and files, calculates, and runs
  commands
- **Windows** can be snapped to the sides of the screen, tiled, and resized, with the mouse
  or with [keyboard shortcuts](#keyboard-shortcuts)
- **Themes**: black, graphite and light. The waves of the wallpaper are drawn by the kernel
  in the same colors. The landscapes are made by
  [a program in this repository](tools/wallpaper/main.c), and any JPEG or BMP image can be
  used
- **Screenshots** with the Print Screen key, saved as BMP files
- **Programs** in user mode (ring 3), loaded from ELF files. Up to 16 run at the same time,
  with a fair share of the processor. Each one can only use its own memory: if it
  crashes, the others continue
- **Programs with windows**, like Tetris, the calculator and the notes: they send a list of
  shapes to the desktop, which draws them, and receive clicks and keys
- **Files** are saved on the hard disk, in a FAT16 partition with the contents of
  [`rootfs/`](rootfs), with the date when they were modified. From a floppy, they are only
  kept in memory
- **Shell** with line editing, history, completion of names (Tab), pipes (`|`),
  saving the output to a file (`>` and `>>`), quotes (`"`), several commands in a line (`;`),
  and programs in the background (`&`). The terminal remembers the last 500 lines: go back
  with Page Up or the wheel of the mouse
- **Scripts**: `run` runs the commands of a text file, and `/startup.txt` runs when the
  system starts. Press Ctrl+C to skip it
- **Memory protection**: the code of the kernel is read-only, and programs can't
  access anything of the kernel
- **Drivers**: ATA hard disks, PS/2 keyboard and mouse, framebuffer, timer (PIT), real
  time clock, serial port, PC speaker, and the PCI bus. ACPI is only used to turn off the
  computer
- **Kernel log** with the time of each message, on the serial port and with `dmesg`
- **Boots from a floppy or a hard disk**, from FAT12, FAT16 or FAT32
- Works without the desktop too: with little memory it uses the whole screen as a
  console, and without a graphics mode, the [80x25 text mode](docs/images/text-mode.png)

| Commands | |
|---|---|
| `ls`, `tree`, `cd`, `pwd`, `cat`, `hexdump` | Explore the files |
| `edit`, `open` | Edit a file in the terminal, or open it in a window |
| `touch`, `mkdir`, `cp`, `mv`, `rm` | Change the files. `cp -r` and `rm -r` work with whole directories |
| `df` | Show how much space is free |
| `echo`, `calc`, `date`, `history`, `clear`, `help` | Tools |
| `run` | Run the commands of a text file |
| `notify`, `screenshot` | Show a notification on the desktop, and save an image of the screen |
| `sysinfo`, `meminfo`, `uptime` | Show information about the system |
| `lspci`, `dmesg` | Show the devices of the computer, and the messages of the kernel |
| `ps`, `kill` | Show the programs which are running, and stop them. Ctrl+C stops the one in the foreground |
| `crash` | Divide by zero in the kernel, to see a kernel panic |
| `reboot`, `shutdown` | Restart, or turn off the computer |
| `snake`, `gradient` | A game and a graphics demo |

| Programs | |
|---|---|
| `basic` | BASIC interpreter: `basic` is interactive, `basic file.bas` runs a file |
| `grep`, `sort`, `wc`, `head`, `tail` | Work with text, from a file or a pipe |
| `find` | Find files by their name, for example `find *.txt /` |
| `cal` | Show the calendar of a month |
| `beep`, `play` | Play a tone, or a melody: `play c d e f g-`, or `cat docs/ode.txt \| play` |
| `sleep` | Wait some seconds, for scripts |
| `tetris`, `mines`, `life` | Tetris, Minesweeper, and Conway's Game of Life |
| `notes`, `calcpad` | The notes and the calculator of the desktop |
| `fault` | Breaks the rules in different ways, to show the memory protection |
| `hello` | A minimal example |

### Keyboard shortcuts

The Super (Windows) key does the same as Alt here. QEMU's window may not pass on all of
them, if the system that it runs on uses them too.

| | |
|---|---|
| Super, or Alt+Space | Start menu |
| Alt+Tab | Next window |
| Alt+Left, Alt+Right | Snap the window to half of the screen |
| Alt+Up, Alt+Down | Maximize; restore or minimize |
| Alt+T | Tile the windows of the workspace |
| Alt+Q | Close the window |
| Alt+1 to 4 | Go to a workspace |
| Alt+Shift+1 to 4 | Move the window to a workspace |
| Print Screen | Save a screenshot in `/shots` |

In Files, Enter opens what is selected and Backspace goes to the parent folder. F2 renames,
Delete deletes, Ctrl+N creates a folder, and Ctrl+X, Ctrl+C and Ctrl+V cut, copy and paste.

### Limitations

It only uses one processor. The kernel can't be interrupted by other programs while it
does something for one of them, for example reading a big file. File names have up to 8
characters, plus 3 for the extension. There is no network, sound card or USB driver (USB
keyboards and mice only work if the BIOS emulates PS/2 ones). It is tested in QEMU and
Bochs, not on real computers.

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

Programs can also have a window, with the drawing functions and controls of the desktop:
see [`window.h`](src/programs/lib/window.h), and [`calcpad.c`](src/programs/calcpad.c) for
an example.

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

The files you save are in `build/main_disk.raw`. When you change the source code, `make`
creates that image again, but keeps everything that you created or changed in it. If you
changed a file of the OS, your version stays; delete it to get the new one. Turn off the
virtual machine before running `make`.

To use your own wallpaper, copy a JPEG (not a progressive one) or BMP image to
`rootfs/pictures/`, run `make`, and choose it in Settings. Its name can have up to 8
characters, plus `.jpg` or `.bmp`. Drawings made with Paint can be used too.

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

## Releases

To make a release, change the version in [`version.h`](src/kernel/version.h) and commit it.
Then push a tag with the same version:

```sh
git tag v1.2
git push origin v1.2
```

GitHub Actions [builds and tests that commit](.github/workflows/build.yml), and
[creates a draft](.github/workflows/release.yml) with the images, their checksums, and a
signed proof that they were built from this source code. Check the draft on the Releases
page of the repository and publish it there. `build_scripts/make_release.sh <directory>`
creates the same files locally.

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
   threads. Every program gets another one.

| Address | |
|---|---|
| `0x00000500` | Stage 2, and its stack up to `0x0000FFF0` |
| `0x00007C00` | Stage 1 |
| `0x00020000` | Stage 2 disk buffer |
| `0x00100000` | Kernel |
| `0x00400000` | Ramdisk, followed by the heap |
| `0x40000000` | The program which is running (virtual address): each one has its own page table |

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
│   │   ├── drivers/        # disk, keyboard, mouse, timer, clock, serial port, speaker, PCI, ACPI
│   │   │   └── console/    # text console, framebuffer and VGA text mode
│   │   ├── mm/             # memory map and heap
│   │   ├── fs/             # files, on the disk or in memory
│   │   ├── shell/          # status bar, command line and commands
│   │   ├── process/        # programs, system calls and threads
│   │   ├── desktop/        # graphics, windows, menus, taskbar, themes, icons, images
│   │   │   └── apps/       # start menu, terminal, files, paint, monitor...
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
├── build_scripts/          # configuration, build rules, images and releases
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
make clean                # remove build/, except the hard disk with your files
make clean-disk           # remove the hard disk, with your files
make clean-toolchain      # remove the sources and build files of the cross-compiler
make clean-toolchain-all  # remove the cross-compiler
```

## Contributing

Bug reports and pull requests are welcome: see [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Credits

The bootloader, the interrupt handling and the general structure come from the
[nanobyte "Building an OS" series](https://www.youtube.com/playlist?list=PLFjM7v6KGMpiH2G-kT781ByCNC_0pKpPN).

The fonts of the desktop are made from [Inter](https://rsms.me/inter) and
[JetBrains Mono](https://www.jetbrains.com/mono), under the
[SIL Open Font License](src/kernel/assets/LICENSE.txt). The look of the desktop is inspired
by Linux desktops and Windows 11, and its features by other small systems, like
[PatchworkOS](https://github.com/KaiNorberg/PatchworkOS),
[SnowflakeOS](https://github.com/29jm/SnowflakeOS),
[opuntiaOS](https://github.com/opuntiaOS-Project/opuntiaOS) and
[justOS](https://github.com/justapps-it/justOS). No code or images were taken from them.

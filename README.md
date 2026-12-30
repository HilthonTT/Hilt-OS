# Hilt OS

A small 32-bit x86 operating system: a two-stage bootloader written in assembly
and C, and a kernel with its own drivers, memory allocator, file system and shell.

It started by following the
[**nanobyte** "Building an OS" YouTube series](https://www.youtube.com/playlist?list=PLFjM7v6KGMpiH2G-kT781ByCNC_0pKpPN)
and continues from there. This is a learning project.

![Booting and using the shell](docs/images/boot.gif)

| | |
|---|---|
| ![Text editor](docs/images/editor.gif) | ![Snake](docs/images/snake.gif) |
| ![Graphics demo](docs/images/gradient.gif) | ![Commands](docs/images/commands.png) |
| ![Help](docs/images/help.png) | ![Kernel panic](docs/images/panic.png) |

## Features

- **Boots from a floppy or a hard disk**, from FAT12, FAT16 or FAT32
- **Graphics**: a 1024x768 framebuffer console with a status bar and its
  own [color theme](src/kernel/drivers/console/theme.c), which falls back to the
  [80x25 text mode](docs/images/text-mode.png) if the video card can't do it
- **Interrupts**: GDT, IDT, exceptions with a register dump, and hardware
  interrupts through the 8259 PIC
- **Drivers**: PS/2 keyboard, timer (PIT), real time clock and serial port
- **Memory**: BIOS memory map and a heap (`kmalloc` / `kfree`)
- **Files**: a FAT ramdisk with the contents of [`rootfs/`](rootfs). Files can be
  created, edited and deleted, but the changes are lost when the computer is
  turned off
- **Shell** with line editing, history (up and down), completion of commands and
  file names (Tab), and saving the output to a file (`>` and `>>`)

| Commands | |
|---|---|
| `ls`, `tree`, `cd`, `pwd`, `cat`, `hexdump` | Explore the files |
| `edit` | Full screen text editor |
| `touch`, `mkdir`, `cp`, `mv`, `rm` | Change the files |
| `echo`, `calc`, `date`, `history`, `clear`, `help` | Tools |
| `sysinfo`, `meminfo`, `uptime` | Show information about the system |
| `crash` | Divide by zero, to see a kernel panic |
| `reboot`, `shutdown` | `shutdown` only works in virtual machines, because there is no ACPI driver |
| `snake`, `gradient` | A game and a graphics demo |

Everything runs in kernel mode: there are no processes, system calls or paging.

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
| `main_disk.raw` | Bootable 16 MB hard disk with one partition |
| `initrd.img` | Ramdisk, included in both |
| `mbr.bin`, `stage1.bin`, `stage2.bin`, `kernel.bin` | Parts of the OS |
| `stage2.elf`, `kernel.elf` | The same, with debug information for GDB |
| `tools/fat.out` | Tool to read FAT images |

## Running

```sh
make run        # boot the floppy in QEMU
make run_disk   # boot the hard disk in QEMU
make debug      # boot the floppy in Bochs, with its graphical debugger
```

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
`fsck.fat`, and
boots both images in QEMU, where it presses keys and checks the output.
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
   console, interrupts and drivers, mounts the ramdisk and starts the shell.

| Address | |
|---|---|
| `0x00000500` | Stage 2, and its stack up to `0x0000FFF0` |
| `0x00007C00` | Stage 1 |
| `0x00020000` | Stage 2 disk buffer |
| `0x00100000` | Kernel |
| `0x00400000` | Ramdisk, followed by the heap |

## Repository layout

```
├── src/
│   ├── bootloader/
│   │   ├── mbr/            # master boot record, for hard disks
│   │   ├── stage1/         # boot sector
│   │   └── stage2/         # loads the kernel
│   ├── kernel/
│   │   ├── arch/i686/      # GDT, IDT, interrupts, port I/O
│   │   ├── hal/            # hardware abstraction layer
│   │   ├── drivers/        # keyboard, timer, clock, serial port
│   │   │   └── console/    # text console, framebuffer and VGA text mode
│   │   ├── mm/             # memory map and heap
│   │   ├── fs/             # ramdisk and paths
│   │   ├── shell/          # status bar, command line and commands
│   │   └── apps/           # text editor, snake and the graphics demo
│   └── libs/               # shared by the bootloader, the kernel and the tools
│       ├── boot/           # what the bootloader tells the kernel
│       ├── core/           # strings, memory, printf formatting
│       └── fat/            # FAT driver
├── rootfs/                 # files that end up in the ramdisk
├── tools/fat/              # reads files from FAT images on the host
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

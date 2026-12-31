# Contributing to Hilt OS

Thanks for your interest! This is a learning project, so simple code which is easy to read is
more important than speed or completeness. Bug reports, fixes, new programs, drivers and
better explanations are all welcome.

For something big, like a new subsystem, open an
[issue](https://github.com/HilthonTT/Hilt-OS/issues) first, to agree on the idea before you
write it.

## Reporting a bug

Please include:

- What you did, what you expected, and what happened
- Where it ran: QEMU, Bochs, another virtual machine or a real computer, and if it started
  from the floppy or from the hard disk
- What `sysinfo` and `dmesg` print. If the system doesn't start, copy the output of the serial
  port, which QEMU shows in the terminal
- For a kernel panic, a picture of the screen. The address in `eip` shows where it was:
  `toolchain/i686-elf/bin/i686-elf-addr2line -fe build/kernel.elf <eip>`

## Getting started

The README explains how to [build](README.md#building), [run](README.md#running) and
[debug](README.md#running) the OS, [how it boots](README.md#how-it-boots) and
[where everything is](README.md#repository-layout). In short:

```sh
make toolchain   # only once; it takes some minutes
make
make run_disk
```

## Where to add things

| | |
|---|---|
| A program | A new C file in [`src/programs/`](src/programs) is enough: it becomes a command. Its library is [`hilt.h`](src/programs/lib/hilt.h), and [`window.h`](src/programs/lib/window.h) is for windows |
| A shell command | The table in [`commands.c`](src/kernel/shell/commands.c). If it doesn't need anything from the kernel, make a program instead |
| A driver | [`src/kernel/drivers/`](src/kernel/drivers), initialized from [`main.c`](src/kernel/main.c). Use `dprintf` for messages: they appear in `dmesg` |
| A system call | Before `SYSCALL_COUNT` in [`syscall.h`](src/libs/sys/syscall.h), then in [`syscall.c`](src/kernel/process/syscall.c), and a function for it in `hilt.h` |
| A file of the OS | [`rootfs/`](rootfs). Names have up to 8 characters, plus 3 for the extension |

New source files are found by the build automatically.

### Rules of the kernel

- Threads are cooperative inside of the kernel, so they don't need locks. Something that waits
  must call `THREAD_Wait` in a loop, or everything else stops.
- Data which is shared with an interrupt handler needs `i686_DisableInterrupts` and
  `i686_RestoreInterrupts`.
- There is no floating point: the state of the FPU isn't saved.
- Never trust what a program sends. System calls get its memory with `GetBuffer` and
  `GetString`, which check it.
- It must also work without the desktop, and without a hard disk.

## Style

Follow the code around yours. The most important things:

- 2 spaces, and braces in their own line, also for only one statement
- `MODULE_Function` for what other files use, `Function` for static functions, `g_Name` for
  global variables, `Name` for the fields of structures, and `UPPER_CASE` for constants
- Everything that isn't used by other files is `static`
- Comments in simple English, which explain why and not what. Headers explain how to use each
  function, if its name isn't enough
- No warnings: the code is compiled with `-Wall -Wextra`

## Testing

```sh
make test                                       # everything
python3 tests/run_tests.py test_files test_pci  # only some of them, after make
```

Please add a test for each new feature, and for each bug that you fix:

- [`unit_tests.c`](tests/unit_tests.c) is for code which doesn't depend on the hardware. It
  runs on the host
- [`run_tests.py`](tests/run_tests.py) starts the OS in QEMU, writes commands and checks what
  they print. Every function whose name begins with `test_` is a test

If the desktop looks different, look at it with every theme. `python3 scripts/capture.py`
updates the pictures of the README, and can also make only some of them.

## Commits and pull requests

- One change in each commit, and each commit must build and pass the tests
- The first line begins with the type of change: `feat:`, `fix:`, `docs:`, `test:` or `ci:`.
  For example, `feat: scroll back in the terminal`. If it isn't obvious, explain the reason
  below
- Update the README, and [`rootfs/readme.txt`](rootfs/readme.txt) if it is useful there
- GitHub Actions builds and tests every pull request

Don't copy code from other projects, unless their license allows it and you say where it comes
from. Your contributions will be under the [MIT License](LICENSE) of this project.

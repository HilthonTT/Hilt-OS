#!/usr/bin/env python3
"""Tests of the finished build; use "make test" to run them.

The names of the tests to run can be passed as arguments. They are independent
from each other, so they run in parallel."""

import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from qemu import BUILD_DIR, Qemu

ROOT = Path(__file__).resolve().parent.parent
VERSION = re.search(r'OS_VERSION "(.*)"', (ROOT / "src/kernel/version.h").read_text())[1]
FAT_TOOL = BUILD_DIR / "tools" / "fat.out"


def check_equal(actual, expected):
    assert actual == expected, f"expected {expected!r}, got {actual!r}"


def check_contains(text, *parts):
    for part in parts:
        assert part in text, f"{part!r} not found in:\n{text}"


# ---- host tests ----


def build_unit_tests(directory):
    program = Path(directory) / "unit_tests"
    subprocess.run(
        ["gcc", "-std=c11", "-g", "-Wall", "-Wextra", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast",
         "-I", ROOT / "src/libs", "-idirafter", ROOT / "src/kernel", "-o", program,
         ROOT / "tests/unit_tests.c",
         ROOT / "src/libs/core/format.c", ROOT / "src/libs/core/date.c", ROOT / "src/libs/fat/fat.c", ROOT / "src/libs/fat/fat_write.c",
         ROOT / "src/kernel/log.c", ROOT / "src/kernel/mm/heap.c", ROOT / "src/kernel/fs/filesystem.c",
         ROOT / "src/kernel/shell/calculator.c",
         ROOT / "src/kernel/process/elf.c", ROOT / "src/kernel/desktop/jpeg.c", ROOT / "src/kernel/desktop/bmp.c"],
        check=True)
    return program


def test_unit():
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([build_unit_tests(directory)], check=True)


def test_elf():
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([build_unit_tests(directory), "elf", BUILD_DIR / "programs/basic"], check=True)


def test_images():
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([build_unit_tests(directory), "jpeg", ROOT / "rootfs/pictures/night.jpg"], check=True)


def test_fat_writes():
    """Our driver modifies images; fsck.fat and mtools must agree with the result."""
    with tempfile.TemporaryDirectory() as directory:
        program = build_unit_tests(directory)
        long_name = Path(directory) / "long file name.text"
        long_name.write_text("long")

        def check(image, options, size_kb):
            subprocess.run(["mkfs.fat", *options, "-C", image, str(size_kb)], check=True, stdout=subprocess.DEVNULL)
            subprocess.run(["mcopy", "-i", image, long_name, "::"], check=True)
            subprocess.run([program, image], check=True)
            fsck = subprocess.run(["fsck.fat", "-n", image], capture_output=True, text=True)
            assert fsck.returncode == 0, fsck.stdout
            kept = subprocess.run(["mtype", "-i", image, "::kept.txt"], capture_output=True, check=True)
            check_equal(kept.stdout, b"kept")

        with ThreadPoolExecutor() as executor:
            for result in [
                    executor.submit(check, Path(directory) / "12.img", ["-F", "12", "-s", "1"], 1440),
                    executor.submit(check, Path(directory) / "16.img", ["-F", "16", "-s", "4"], 16 * 1024),
                    executor.submit(check, Path(directory) / "32.img", ["-F", "32", "-s", "1"], 40 * 1024)]:
                result.result()


def check_fat(fat_type, size_kb, sectors_per_cluster):
    """Compares what our driver reads with what mtools wrote."""
    def read(path):
        return subprocess.run([FAT_TOOL, image, path], check=True, capture_output=True).stdout

    contents = {
        "empty.txt": b"",
        "small.txt": b"small",
        "sector.bin": random.Random(1).randbytes(512),
        "big.bin": random.Random(2).randbytes(300_001),
        "noext": b"no extension",
    }

    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "test.img"
        subprocess.run(["mkfs.fat", "-F", str(fat_type), "-s", str(sectors_per_cluster),
                        "-n", "LABEL", "-C", image, str(size_kb)], check=True, stdout=subprocess.DEVNULL)

        tree = Path(directory) / "tree"
        (tree / "dir/sub").mkdir(parents=True)
        for name, data in contents.items():
            (tree / name).write_bytes(data)
            (tree / "dir/sub" / name).write_bytes(data)
        for i in range(100):  # a directory with more than one cluster
            (tree / "dir" / f"file{i}").write_text(str(i))
        (tree / "long file name.text").write_text("long")
        subprocess.run(["mcopy", "-s", "-i", image, *sorted(tree.iterdir()), "::"], check=True)

        # fragment a file: fill the hole of a deleted one
        (Path(directory) / "frag.bin").write_bytes(contents["big.bin"][::-1])
        subprocess.run(["mdel", "-i", image, "::dir/file10", "::dir/file50", "::sector.bin"], check=True)
        subprocess.run(["mcopy", "-i", image, Path(directory) / "frag.bin", "::"], check=True)

        for name, data in contents.items():
            if name != "sector.bin":
                check_equal(read(name), data)
            check_equal(read("/DIR//sub/" + name.upper()), data)
            check_equal(read("dir/sub/../../dir/./sub/" + name), data)
        check_equal(read("frag.bin"), contents["big.bin"][::-1])
        check_equal(read("dir/file99"), b"99")

        listing = read("dir").decode().split()
        check_equal(sum(name.startswith("file") for name in listing), 98)
        check_contains(read("/").decode(), "noext ", "big.bin ", "300001", "longfi~1.tex")
        assert "label" not in read("/").decode()

        for path in ("missing", "small.txt/x", "dir/file10", "toolongname.txt", "a.b.c"):
            result = subprocess.run([FAT_TOOL, image, path], capture_output=True)
            assert result.returncode != 0, path


def test_fat12():
    check_fat(12, 1440, 1)


def test_fat16():
    check_fat(16, 16 * 1024, 4)


def test_fat32():
    check_fat(32, 40 * 1024, 1)


# ---- tests in QEMU ----


def check_shell(medium, drive, console, options=()):
    """Boots, and tries all the commands which only print something."""
    rootfs = ROOT / "rootfs"

    with Qemu(medium, options) as qemu:
        check_contains(qemu.wait_for("hilt:"), "Found 8259 PIC.", f"Hilt OS {VERSION}", f"started from the {drive}")

        for file in ("readme.txt", "docs/boot.txt", "mydir/test.txt"):
            check_equal(qemu.run("cat " + file), (rootfs / file).read_text())

        check_contains(qemu.run("ls"), "  docs/\n", "readme.txt", "26 bytes", "bin/")
        check_contains(qemu.run("tree"), "/\n", "  docs/\n", "    boot.txt\n")
        qemu.run("cd MyDir/../docs")
        check_equal(qemu.run("pwd"), "/docs\n")
        check_contains(qemu.run("ls"), "boot.txt")
        check_contains(qemu.run("cat ../test.txt"), "Hello world from a file!!!")
        check_contains(qemu.run("cd nothing"), "nothing: no such file or directory")
        check_contains(qemu.run("cd boot.txt"), "boot.txt: not a directory")
        check_contains(qemu.run("cat ."), ".: is a directory")
        qemu.run("cd")
        check_equal(qemu.run("hexdump test.txt"),
                    "00000000  48 65 6c 6c 6f 20 77 6f 72 6c 64 20 66 72 6f 6d  Hello world from\n"
                    "00000010  20 61 20 66 69 6c 65 21 21 21                     a file!!!\n")

        check_equal(qemu.run("echo Hello, World! (1+1=2)"), "Hello, World! (1+1=2)\n")
        check_equal(qemu.run("calc (1 + 2) * 0x10"), "48  0x30\n")
        check_equal(qemu.run("calc 1/0"), "calc: division by zero\n")
        check_contains(qemu.run("help"), "shutdown")
        check_contains(qemu.run("meminfo"), "usable", "Heap")
        check_contains(qemu.run("sysinfo"), "Hilt OS", console, "FAT")
        check_contains(qemu.run("nonsense"), "nonsense: command not found")
        check_contains(qemu.run("cat"), "Usage: cat")
        check_contains(qemu.run("date"), time.strftime("%Y-", time.gmtime()))

        for _ in range(3):  # scroll the whole screen
            qemu.run("help")


def test_floppy():
    check_shell("floppy", "floppy disk", "Desktop terminal, 100x32")


def test_disk():
    check_shell("disk", "hard disk", "Desktop terminal, 100x32")


def test_text_mode():
    # this video card doesn't support our sizes with 32 bits per pixel
    check_shell("floppy", "floppy disk", "VGA text mode, 80x25", ["-vga", "cirrus"])


def test_line_editing():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check_line(expected):
            """Presses enter, and checks the output of the command."""
            qemu.press("ret")
            qemu.wait_for("\n")
            check_equal(qemu.wait_for("hilt:"), expected)
            qemu.wait_for_prompt()

        def press_all(*keys):
            for key in keys:
                qemu.press(key)

        qemu.type("echo abd\bc")
        check_line("abc\n")
        press_all("up")
        check_line("abc\n")

        # change it in the middle: echo abc -> echo XbY
        press_all("up", "left", "delete")
        qemu.type("Y")
        press_all("left", "left", "left", "delete")
        qemu.type("X")
        check_line("XbY\n")
        qemu.type("cho home")
        press_all("home")
        qemu.type("e")
        press_all("end")
        qemu.type("!")
        check_line("home!\n")

        # history
        press_all("up", "up", "up", "down")
        check_line("XbY\n")
        qemu.type("nonsense")
        press_all("up", "down")
        qemu.type("echo empty")
        check_line("empty\n")
        check_contains(qemu.run("history"), "1  echo abc\n", "3  echo home!\n")
        qemu.wait_for_prompt()

        qemu.type("echo cancelled")
        qemu.press("ctrl", "c")
        check_equal(qemu.wait_for("^C\n").count("\n"), 0)
        qemu.wait_for_prompt()

        # completion of commands, directories and files
        qemu.type("hexd\tdo\tbo\t")
        qemu.press("ret")
        check_contains(qemu.wait_for("hilt:"), "hexdump docs/boot.txt \n00000000  48 6f 77")
        qemu.wait_for_prompt()
        qemu.type("s\t")
        check_contains(qemu.wait_for("hilt:"), "sysinfo", "shutdown", "snake")
        qemu.wait_for("$ s")
        qemu.type("y\t")
        qemu.press("ret")
        check_contains(qemu.wait_for("hilt:"), "Processor")


def test_files():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check(command, expected=""):
            check_equal(qemu.run(command), expected)

        check("echo one > a.txt")
        check("echo two >> a.txt")
        check("cat a.txt", "one\ntwo\n")
        check("mkdir work")
        check("mkdir work", "work: already exists\n")
        check("cp a.txt work")
        check("mv a.txt work/B.TXT")
        check("cat a.txt", "a.txt: no such file or directory\n")
        check("cat work/a.txt work/b.txt", "one\ntwo\none\ntwo\n")
        check("mv work/a.txt WORK", "work/a.txt: is the same file\n")
        check("cat work/a.txt", "one\ntwo\n")
        check("rm work", "work: the directory is not empty\n")
        check("cd work")
        check("rm a.txt b.txt")
        check("rm .", ".: is the current directory\n")
        check("cd ..")
        check("rm work")
        check("cd work", "work: no such file or directory\n")

        # directories are moved with everything in them
        check("mkdir one")
        check("mkdir two")
        check("echo inside > one/a.txt")
        check("mv one two")
        check("mv two/one two/new")
        check("cat two/new/a.txt", "inside\n")
        check("mv two two/new", "two: a directory can't be inside itself\n")
        check("cd two/new")
        check("mv /two /other", "/two: the current directory is in it\n")
        check("cd /")
        check("echo old > b.txt")
        check("mv two/new/a.txt b.txt")  # replaces it
        check("cat b.txt", "inside\n")
        check("rm two/new two b.txt")
        check("touch empty")
        check_contains(qemu.run("ls"), "empty                0 bytes")
        check("echo x > much-too-long.txt", "much-too-long.txt: invalid name; "
              "names have up to 8 characters, plus 3 for the extension\n")
        check("echo x >", "missing output file\n")

        # errors aren't saved
        check("cat nothing > out.txt", "nothing: no such file or directory\n")
        check("cat out.txt")


def test_programs():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check(command, expected=""):
            check_equal(qemu.run(command), expected)

        check("hello", "Hello, world!\n")
        check("bin/hello you there", "Hello, you!\n")
        check("hello > hello.txt")
        check("cat hello.txt", "Hello, world!\n")
        check("./readme.txt", "/readme.txt: not a program\n")
        check("./docs", "/docs: not a program\n")
        check("cp bin/hello copy")
        check("./copy", "Hello, world!\n")

        # pipes
        readme = (ROOT / "rootfs/readme.txt").read_text()
        summary = f"{readme.count(chr(10))} lines, {len(readme.split())} words, {len(readme)} bytes\n"
        check("wc readme.txt", summary)
        check("cat readme.txt | wc", summary)
        check("cat readme.txt | sort | grep THE",
              "".join(line + "\n" for line in sorted(readme.splitlines()) if "the" in line.lower()))
        check("sort readme.txt | wc > count.txt")
        check("cat count.txt", summary)
        check("ls | ", "missing command\n")
        check("echo a > b.txt | wc", "only the last command can write to a file\n")
        check("wc nothing", "nothing: can't read this file\nwc: failed with code 1\n")

        # full screen
        qemu.type("life\n")
        time.sleep(0.5)
        qemu.type("q")
        qemu.wait_for_prompt()


def test_shell_syntax():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check(command, expected=""):
            check_equal(qemu.run(command), expected)

        # quotes
        check('echo "a  b" c"  "d ""e', "a  b c  d e\n")
        check('echo "a | b; c > d &"', "a | b; c > d &\n")
        check("echo don't", "don't\n")
        check('echo "open', 'missing "\n')
        check('cat readme.txt | grep "hard disk"',
              "".join(line + "\n" for line in (ROOT / "rootfs/readme.txt").read_text().splitlines() if "hard disk" in line))
        check('echo a | grep ""', "a\n")

        # the spaces around a > are optional
        check("echo one>a.txt")
        check("echo two>>a.txt; cat a.txt", "one\ntwo\n")
        check("echo x > a.txt b", "nothing can follow the output file\n")
        check("> a.txt", "missing command\n")

        # several commands
        check("cd docs; pwd; ; cd ..; pwd;", "/docs\n/\n")
        check("nothing; echo after", "nothing: command not found. Type 'help' for a list of commands.\nafter\n")
        check("echo a | wc; echo b", "1 lines, 1 words, 2 bytes\nb\n")
        for command in ("fault loop; echo after\n", "fault loop | wc; echo after\n"):  # Ctrl+C stops all of them
            qemu.type(command)
            time.sleep(0.4)
            qemu.press("ctrl", "c")
            qemu.wait_for("^C\n")
            check_equal(qemu.wait_for("hilt:"), "")
            qemu.wait_for_prompt()

        # completion after a separator
        qemu.type("echo a;sysi\t")
        qemu.press("ret")
        check_contains(qemu.wait_for("hilt:"), "Processor")


def write_file(qemu, name, *lines):
    """With echo, because it is faster than an editor."""
    for i, line in enumerate(lines):
        qemu.run(f'echo "{line}" {">>" if i else ">"} {name}')
        qemu.wait_for_prompt()


def test_scripts():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        write_file(qemu, "a.txt", "# a comment", "", "  echo one | wc; echo two", "cd docs", "pwd", "nothing", "run /b.txt")
        write_file(qemu, "b.txt", "echo in b > /c.txt", "cat /c.txt")
        expected = ("1 lines, 1 words, 4 bytes\ntwo\n/docs\n"
                    "nothing: command not found. Type 'help' for a list of commands.\nin b\n")
        check_equal(qemu.run("run a.txt"), expected)
        qemu.run("cd /")

        # its output can be captured, even if it also captures the output of its commands
        qemu.run("run a.txt | sort > /sorted.txt; cd /")
        check_equal(qemu.run("cat sorted.txt"), "/docs\n1 lines, 1 words, 4 bytes\nin b\ntwo\n")

        check_equal(qemu.run("run docs"), "docs: is a directory\n")
        write_file(qemu, "loop.txt", "run /loop.txt", "echo end")
        check_equal(qemu.run("run loop.txt"), "/loop.txt: too many scripts inside of others\n" + "end\n" * 4)

        # Ctrl+C stops all of them
        write_file(qemu, "b.txt", "echo begin", "sleep 100", "echo no")
        qemu.type("run a.txt; echo no\n")
        qemu.wait_for("begin\n")
        time.sleep(0.3)
        qemu.press("ctrl", "c")
        qemu.wait_for("^C\n")
        check_equal(qemu.wait_for("hilt:"), "")
        qemu.wait_for_prompt()
        check_equal(qemu.run("echo fine"), "fine\n")


def test_startup_script():
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        shutil.copy(BUILD_DIR / "main_disk.raw", disk)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            write_file(qemu, "startup.txt", "echo from the script", "reboot")
        with Qemu(disk) as qemu:
            qemu.wait_for("from the script\n")
            qemu.process.wait(timeout=10)
        with Qemu(disk) as qemu:  # it can be skipped
            qemu.wait_for("to skip it.\n")
            time.sleep(0.2)
            qemu.press("ctrl", "c")
            check_equal(qemu.wait_for("hilt:"), "")
            qemu.wait_for_prompt()
            check_equal(qemu.run("echo fine"), "fine\n")


def test_kernel_log():
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()
        check_contains(qemu.run("dmesg"), f"] Hilt OS {VERSION} with ", "Found ACPI", "PCI devices.\n",
                       "Found an ATA disk with ", "The files are on the hard disk, in FAT16.\n", "with the desktop.\n")
        qemu.run("fault kernel")
        check_contains(qemu.run("dmesg | tail -1"), "fault crashed: ")


def test_pci():
    """Compares what lspci shows with what QEMU says."""
    def get_devices(buses):
        for bus in buses:
            for device in bus["devices"]:
                yield (f"{bus['bus']:02x}:{device['slot']:02x}.{device['function']:x}  "
                       f"{device['id']['vendor']:04x}:{device['id']['device']:04x}")
                if "pci_bridge" in device:
                    yield from get_devices([{"bus": device["pci_bridge"]["bus"]["secondary"],
                                             "devices": device["pci_bridge"].get("devices", [])}])

    with Qemu("floppy", ["-device", "pci-bridge,id=bridge,chassis_nr=1", "-device", "e1000,bus=bridge,addr=3"]) as qemu:
        qemu.wait_for_prompt()
        output = qemu.run("lspci")
        expected = sorted(get_devices(qemu.command("query-pci")))
        assert any(device.startswith("01:03.0") for device in expected), expected
        check_equal(sorted(line[2:20] for line in output.splitlines()), expected)
        check_contains(output, "IDE controller            Intel\n", "PCI bridge ", "Ethernet controller ")


def test_speaker():
    """Records the sound, and measures its frequency."""
    def get_sounds(path):
        """(frequency, duration) of each one. The silences aren't in the file."""
        data = path.read_bytes()[44:]  # after the header; 44100 Hz, 16 bits, 2 channels
        samples = [sample[0] for sample in struct.iter_unpack("<hh", data[:len(data) // 4 * 4])]
        changes = [i for i in range(1, len(samples)) if (samples[i] > 0) != (samples[i - 1] > 0)]
        sounds = []  # lengths of the half waves
        for length in (end - begin for begin, end in zip(changes, changes[1:])):
            if not sounds or abs(length / sounds[-1][0] - 1) > 0.15:
                sounds.append([])
            sounds[-1].append(length)
        return [(44100 / 2 * len(sound) / sum(sound), sum(sound) / 44100) for sound in sounds if len(sound) > 10]

    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "sound.wav"
        with Qemu("floppy", ["-audiodev", f"wav,id=audio,path={path}", "-machine", "pcspk-audiodev=audio"]) as qemu:
            qemu.wait_for_prompt()
            qemu.run("beep 440 500")
            qemu.run("sleep 1")
            qemu.run("play a5-")
            qemu.run("sleep 1")
            check_contains(qemu.run("beep 5"), "Usage: beep")
            check_contains(qemu.run("play c h"), "h: not a note")
            qemu.command("quit")
            qemu.process.wait(timeout=10)
        sounds = get_sounds(path)

    expected = [(440, 0.5), (880, 0.42), (262, 0.2)]
    assert len(sounds) == len(expected), sounds
    for (frequency, duration), (expected_frequency, expected_duration) in zip(sounds, expected):
        assert abs(frequency / expected_frequency - 1) < 0.03, sounds
        # the clock of QEMU is late if the computer is busy
        assert expected_duration * 0.9 < duration < expected_duration * 2.5, sounds


def test_directory_trees():
    """cp -r and rm -r, dates and the free space."""
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check(command, expected=""):
            check_equal(qemu.run(command), expected)

        space = qemu.run("df")
        total, used, free, percentage = map(int, re.findall(r"\d+", space))
        assert total == used + free and percentage == used * 100 // total, space
        check("mkdir a a/b; echo one > a/one.txt; echo two > a/b/two.txt")
        assert qemu.run("df") != space
        today = time.strftime("%Y-%m-%d ", time.gmtime())
        check_contains(qemu.run("ls a"), "one.txt              4 bytes  " + today)

        check("cp a c", "a: is a directory; use cp -r to copy it\n")
        check("cp -r a", "Usage: cp -r <from> <to>\n")
        check("rm -r", "Usage: rm -r <path>...\n")
        check("cp -r a c")
        check("cat c/one.txt c/b/two.txt", "one\ntwo\n")
        check("cp -r a c")  # in it, because it exists
        check("cat c/a/b/two.txt", "two\n")
        check("cp -r a a/b/x", "a/b/x: a directory can't be inside itself\n")
        check("cp -r / all", "all: a directory can't be inside itself\n")
        check("cp -r a/one.txt d.txt; cat d.txt; rm d.txt", "one\n")

        # never the current directory
        check("rm a", "a: the directory is not empty\n")
        check("cd a/b")
        check("rm -r /a", "/a: the current directory is in it\n")
        check("rm -r /", "/: the current directory is in it\n")
        check("rm -r .", ".: is the current directory\n")
        check("cat two.txt", "two\n")
        check("cd /")
        check("rm -r /", "/: is the current directory\n")
        check("rm -r a c nothing", "nothing: no such file or directory\n")
        check("cat a/one.txt", "a/one.txt: no such file or directory\n")
        check("df", space)

        # the file manager can delete the directory where the shell is
        check("mkdir zz zz/in; cd zz/in")
        qemu.wait_for_prompt()
        qemu.click_taskbar("files")
        qemu.type("z")
        qemu.press("delete")
        time.sleep(0.1)
        qemu.press("ret")
        qemu.click_taskbar("terminal")
        qemu.type("pwd\n")
        qemu.wait_for("The current directory doesn't exist anymore. This is /\n/\n")


def test_text_programs():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def check(command, expected=""):
            check_equal(qemu.run(command), expected)

        lines = (ROOT / "rootfs/readme.txt").read_text().splitlines(keepends=True)
        check("head readme.txt", "".join(lines[:10]))
        check("tail readme.txt", "".join(lines[-10:]))
        check("cat readme.txt | head -2", "".join(lines[:2]))
        check("cat readme.txt | tail -3", "".join(lines[-3:]))
        check("tail -999 readme.txt | wc", qemu.run("wc readme.txt"))
        check("tail -1 test.txt", "Hello world from a file!!!\n")  # without a newline at the end
        check_contains(qemu.run("head -x readme.txt"), "Usage: head")

        check("find bo*.txt docs", "docs/boot.txt\n")
        check("find BOOT", "docs/boot.txt\n")
        check("find b??t.* /", "/docs/boot.txt\n")
        assert sorted(qemu.run("find *.txt").split()) == ["docs/boot.txt", "docs/ode.txt", "mydir/test.txt", "readme.txt", "test.txt"]
        check("find mydir", "mydir/\n")
        check("find nothing", "nothing found\n")
        check_contains(qemu.run("find x readme.txt"), "readme.txt: not a directory")

        check_contains(qemu.run("cal 2 2028"), "  February 2028\n  Mo  Tu  We  Th  Fr  Sa  Su\n       1   2   3   4   5   6\n",
                       "  28  29\n")
        check_contains(qemu.run("cal"), time.strftime("%Y", time.gmtime()))
        check_contains(qemu.run("cal 13"), "Usage: cal")


def test_protection():
    """Programs can't break the kernel, or use its memory."""
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        before = qemu.run("meminfo")
        for kind, reason in {
                "null": "Page Fault", "kernel": "Page Fault", "code": "Page Fault", "stack": "Page Fault",
                "halt": "General Protection Fault", "divide": "Divide by zero error",
                "syscall": "invalid pointer in a system call"}.items():
            check_contains(qemu.run("fault " + kind), f"fault crashed: {reason} at 4000")
        check_contains(qemu.run("cat stolen.txt"), "no such file")

        for command in ("fault loop", "life", "basic"):
            qemu.type(command + "\n")
            time.sleep(0.4)
            qemu.press("ctrl", "c")
            qemu.wait_for("^C")
            qemu.wait_for_prompt()

        check_equal(qemu.run("hello"), "Hello, world!\n")
        check_equal(qemu.run("meminfo"), before)  # no leaks


def list_programs(qemu):
    """Names and processor time (in seconds) of the programs which are running, by id."""
    lines = [line.split() for line in qemu.run("ps").splitlines()[1:]]
    return {int(line[0]): (line[1], float(line[4])) for line in lines}


def wait_for_programs(qemu, *names):
    """Waits until only these programs are running."""
    deadline = time.monotonic() + 10
    while sorted(name for name, _ in list_programs(qemu).values()) != sorted(names):
        assert time.monotonic() < deadline, f"{list_programs(qemu)} instead of {names}"
        time.sleep(0.05)


def test_background():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        before = qemu.run("meminfo")

        # all of them get the same share of the processor
        for _ in range(3):
            check_contains(qemu.run("fault loop &"), "] fault")
        begin = list_programs(qemu)
        time.sleep(3)
        times = [time_used - begin[id][1] for id, (_, time_used) in list_programs(qemu).items()]
        assert len(times) == 3 and min(times) > 0.3 and max(times) < 1.2 * min(times), times

        # the others continue, also when one crashes
        check_equal(qemu.run("cat test.txt | wc"), "0 lines, 5 words, 26 bytes\n")
        check_contains(qemu.run("kill 2 99"), "99: there is no program")
        wait_for_programs(qemu, "fault", "fault")
        qemu.type("fault null &\n")
        qemu.wait_for("fault crashed: Page Fault")
        qemu.wait_for_prompt()

        # their output isn't mixed with what is captured
        qemu.type("hello background &\nhello pipe | wc\n")
        qemu.wait_for("Hello, background!")
        qemu.wait_for("1 lines, 2 words, 13 bytes")
        qemu.wait_for_prompt()

        # Ctrl+C is only for the one in the foreground
        qemu.type("fault loop\n")
        time.sleep(0.2)
        qemu.press("ctrl", "c")
        qemu.wait_for("^C")
        qemu.wait_for_prompt()
        wait_for_programs(qemu, "fault", "fault")
        qemu.run("kill 1 3")
        wait_for_programs(qemu)

        check_contains(qemu.run("ls | wc &"), "can't use")
        check_contains(qemu.run("ls &"), "program not found")
        check_equal(qemu.run("&"), "missing command\n")
        check_equal(qemu.run("meminfo"), before)  # no leaks

        for _ in range(16):
            qemu.run("fault loop &")
        check_contains(qemu.run("hello"), "Too many programs")
        qemu.run("kill " + " ".join(map(str, list_programs(qemu))))
        wait_for_programs(qemu)
        check_equal(qemu.run("meminfo"), before)


def find_close_button(width, height, index):
    """Where it is in the window of a program, which was the first (0), second... to be opened."""
    offset = 32 * (0, 1, 2, -2, -1)[index % 5]
    left, top = 8 + (1264 - width) // 2 + offset, 8 + (736 - height) // 2 + offset
    return left + width - 22, top + 20


def test_program_windows():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        before = qemu.run("meminfo")

        # the shell can be used while the window is open
        close_button = find_close_button(436, 560, 0)  # of the game
        desktop = int.from_bytes(qemu.read_pixel(*close_button), "big")
        qemu.type("tetris\n")
        qemu.wait_for_prompt()
        qemu.type(" " * 16, delay=0.03)
        assert int.from_bytes(qemu.read_pixel(*close_button), "big") != desktop
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu, "tetris")
        qemu.open_app("tetris")
        qemu.type("q")
        time.sleep(0.3)  # then, the terminal is in front again
        wait_for_programs(qemu)

        # what is written before the window appears isn't lost
        qemu.click_taskbar("notes")
        qemu.type("one\n")
        qemu.click_taskbar("calculator")
        qemu.type("6*7\n")
        qemu.click_taskbar("notes")
        qemu.type("two")
        qemu.press("ctrl", "s")
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu, "notes", "calcpad")
        check_equal(qemu.run("cat notes.txt"), "one\ntwo")
        qemu.run("rm notes.txt")
        qemu.run("kill " + " ".join(map(str, list_programs(qemu))))
        wait_for_programs(qemu)

        # wrong contents don't break the desktop
        qemu.type("fault window\n")
        qemu.wait_for("refused refused refused refused refused accepted")
        qemu.wait_for("fault crashed: invalid pointer in a system call")
        time.sleep(0.3)
        wait_for_programs(qemu)

        # a program which doesn't answer stops when its window is closed twice
        qemu.type("fault hang\n")
        time.sleep(0.5)
        qemu.click_taskbar("files")  # the desktop works
        qemu.click_taskbar("files")
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu, "fault")
        qemu.click_taskbar("terminal")  # minimizes it
        for _ in range(2):
            qemu.click(*find_close_button(300, 240, 4))
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu)
        qemu.wait_for_prompt()
        check_equal(qemu.run("meminfo"), before)


def test_basic():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        primes = [n for n in range(2, 101) if all(n % d for d in range(2, n))]
        check_equal(qemu.run("basic basic/primes.bas"), "".join(f"{n} " for n in primes) + "\n")

        qemu.type("basic\n")
        qemu.wait_for("> ")

        def check(line, expected=""):
            qemu.type(line + "\n")
            qemu.wait_for(line + "\n")
            check_equal(qemu.wait_for("> "), expected)

        check('print 1+2*3; " "; (1+2)*3; " "; -7/2; " "; 7 % 4', "7 9 -3 3\n")
        check("print 2>1; 1>2; 1<>1; 2<=2; 3>=4; 5=5", "100101\n")
        check("print 1/0", "division by zero\n")
        check("next", "NEXT without FOR\n")
        check("goto 5", "there is no line with that number\n")
        check("hello", "expected a variable, from A to Z\n")
        check("99999999999 print 1", "the number is too big\n")
        check("list")  # it wasn't added
        check("30 return")
        check("10 for i = 3 to 1 step -1: gosub 20: next i: end")
        check("20 print i*i;", "")
        check("25 print \",\";", "")
        check("run", "9,4,1,")
        check("20")
        check("run", "Line 10: there is no line with that number\n")
        check("list", '10 for i = 3 to 1 step -1: gosub 20: next i: end\n25 print ",";\n30 return\n')
        check("save test.bas")
        check("new")
        check("list")
        check("load test.bas")
        check("50 input x: print x*2")
        qemu.type("exit\n")
        qemu.wait_for_prompt()
        check_contains(qemu.run("cat test.bas"), "10 for i = 3")

        qemu.type("basic basic/guess.bas\n")
        qemu.wait_for("Your guess? ")
        low, high = 1, 100
        while True:
            guess = (low + high) // 2
            qemu.type(f"{guess}\n")
            qemu.wait_for("\n")
            answer = qemu.wait_for("\n")
            if "Correct" in answer:
                break
            low, high = (guess + 1, high) if "small" in answer else (low, guess - 1)
            assert low <= high
        qemu.wait_for_prompt()


def get_file_position(index):
    """Center of an icon in Files, when it is in the middle of the screen."""
    return 427 + 41 + index % 5 * 108 + 54, 166 + 62 + index // 5 * 100 + 30


def test_desktop():
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        shutil.copy(BUILD_DIR / "main_disk.raw", disk)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()

            # keys only go to the window in front
            qemu.click_taskbar("notes")
            qemu.type("Written in a window\n")
            qemu.press("ctrl", "s")
            qemu.type("not saved")
            qemu.click_taskbar("terminal")
            check_equal(qemu.run("cat notes.txt"), "Written in a window\n")
            qemu.wait_for_prompt()

            # Files opens directories and programs: bin, and its first file
            qemu.click_taskbar("files")
            qemu.double_click(*get_file_position(1))
            qemu.double_click(*get_file_position(0))
            check_contains(qemu.wait_for("\n"), "/bin/")
            qemu.press("ctrl", "c")

            # move the terminal, and find the button to minimize it at the new position
            time.sleep(0.2)
            minimize = 990, 78
            symbol = int.from_bytes(qemu.read_pixel(*minimize), "big")
            qemu.move_mouse(500, 70)
            qemu.hold_button(True)
            qemu.move_mouse(400, 90)
            qemu.hold_button(False)
            qemu.move_mouse(20, 700)
            qemu.wait_for_pixel(minimize[0] - 100, minimize[1] + 20, symbol)

            # the start menu closes when something else is clicked
            before = qemu.read_pixel(420, 700)
            qemu.click_taskbar("start")
            time.sleep(0.2)
            assert qemu.read_pixel(420, 700) != before
            qemu.click(1240, 300)
            qemu.wait_for_pixel(420, 700, int.from_bytes(before, "big"))

            qemu.click_taskbar("settings")
            waves = qemu.read_pixel(1240, 300)
            qemu.click(455 + 22 + 80, 146 + 174 + 138 + 50)  # the fourth wallpaper
            deadline = time.monotonic() + 20
            while (night := qemu.read_pixel(1240, 300)) == waves and time.monotonic() < deadline:
                time.sleep(0.05)
            assert night != waves
            qemu.open_app("theme: graphite")
            time.sleep(1.5)
            qemu.move_mouse(20, 700)
            titles = qemu.read_pixel(640, 754)

            # turning off saves the notes
            qemu.open_app("shut down")
            try:
                qemu.click(470 + 20 + 156 + 72, 616 + 66 + 21)
            except (ConnectionError, OSError):
                pass  # it's already off
            qemu.process.wait(timeout=10)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            check_equal(qemu.run("cat notes.txt"), "Written in a window\nnot saved")
            check_equal(qemu.run("cat desktop.cfg"), "/pictures/night.jpg\nGraphite\n")
            check_equal(qemu.read_pixel(1240, 300), night)
            check_equal(qemu.read_pixel(640, 754), titles)


def test_window_management():
    """Snapping, workspaces and the keyboard shortcuts."""
    terminal = (900, 600)
    background = 0x0C0C0E  # of the terminal
    plate = 0x0E0E10  # of the other windows

    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.wait_for_pixel(*terminal, background)

        # another workspace is empty, and the terminal is still in the first one
        qemu.press("alt", "2")
        qemu.wait_for_other_pixel(*terminal, background)
        qemu.press("alt", "1")
        qemu.wait_for_pixel(*terminal, background)

        # take it to the third one
        qemu.press("alt", "shift", "3")
        qemu.press("alt", "1")
        qemu.wait_for_other_pixel(*terminal, background)
        qemu.press("alt", "tab")  # goes to its workspace
        qemu.wait_for_pixel(*terminal, background)
        qemu.press("alt", "1")

        # the left half, the right half, everything, and back to the normal size
        qemu.click_taskbar("monitor")
        qemu.wait_for_pixel(640, 640, plate)
        qemu.press("alt", "left")
        qemu.wait_for_pixel(30, 700, plate)
        qemu.wait_for_other_pixel(1250, 700, plate)
        qemu.press("alt", "right")
        qemu.wait_for_pixel(1250, 700, plate)
        qemu.wait_for_other_pixel(30, 700, plate)
        qemu.press("alt", "up")
        qemu.wait_for_pixel(30, 700, plate)
        qemu.wait_for_pixel(1250, 700, plate)
        qemu.press("alt", "down")
        qemu.wait_for_other_pixel(30, 700, plate)
        qemu.wait_for_other_pixel(1250, 700, plate)
        qemu.wait_for_pixel(640, 640, plate)

        # the same with the mouse, at the border of the screen
        qemu.move_mouse(500, 90 + 30)
        qemu.hold_button(True)
        qemu.move_mouse_by(-600, 100)
        qemu.hold_button(False)
        qemu.wait_for_pixel(30, 700, plate)
        qemu.press("alt", "down")

        # a corner changes the size: 720x560, in the middle
        qemu.move_mouse(1000 - 4, 656 - 4)
        qemu.hold_button(True)
        qemu.move_mouse_by(200, 60)
        qemu.hold_button(False)
        qemu.wait_for_pixel(1180, 700, plate)
        qemu.press("alt", "q")
        qemu.wait_for_other_pixel(1180, 700, plate)

        # the shortcuts didn't write anything
        qemu.press("alt", "3")
        check_equal(qemu.run("echo fine"), "fine\n")


def test_scrolling_back():
    """The terminal remembers the lines which aren't on its screen anymore."""
    def read_terminal(qemu):
        time.sleep(0.3)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "screen.ppm"
            qemu.screenshot(path)
            rows = path.read_bytes()[-1280 * 800 * 3:]
        # without the last line, where the cursor is
        return [rows[(y * 1280 + 240) * 3:(y * 1280 + 1020) * 3] for y in range(120, 640)]

    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.move_mouse(20, 700)
        qemu.run("clear")
        qemu.run("cat readme.txt")
        qemu.wait_for_prompt()
        first = read_terminal(qemu)
        qemu.run("cat docs/boot.txt docs/boot.txt docs/boot.txt")
        qemu.wait_for_prompt()
        last = read_terminal(qemu)
        assert first != last

        for _ in range(3):  # further than the beginning
            qemu.press("pgup")
        top = read_terminal(qemu)
        assert top != last
        for _ in range(3):
            qemu.press("pgdn")
        assert read_terminal(qemu) == last

        # the wheel does the same, and writing goes back to the end
        qemu.move_mouse(640, 300)
        for _ in range(40):
            qemu.hold_button(True, "wheel-up")
            qemu.hold_button(False, "wheel-up")
        qemu.move_mouse(20, 700)
        assert read_terminal(qemu) == top
        qemu.type("x\b")
        assert read_terminal(qemu) == last


def test_failed_launch():
    """An error of the desktop doesn't break the line which is being written."""
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.run("rm bin/mines")
        qemu.wait_for_prompt()
        qemu.type("echo half")
        qemu.open_app("mines")
        qemu.wait_for("echo half\n/bin/mines: not a program\nhilt:/$ echo half")
        qemu.type(" done\n")
        qemu.wait_for("half done\n")


def test_shortcuts_with_caps_lock():
    background = 0x0C0C0E  # of the terminal
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.wait_for_pixel(900, 600, background)

        # a popup doesn't come back with its workspace
        qemu.press("meta_l")
        qemu.wait_for_other_pixel(900, 600, background)
        qemu.press("alt", "2")
        qemu.press("alt", "1")
        qemu.wait_for_pixel(900, 600, background)

        qemu.press("caps_lock")
        qemu.press("alt", "q")
        qemu.wait_for_other_pixel(900, 600, background)


def test_start_menu():
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()

        # it runs commands, and finds files in any directory
        qemu.open_app("echo from the menu")
        qemu.wait_for("\nfrom the menu\n")
        qemu.wait_for_prompt()
        qemu.open_app("primes")
        qemu.wait_for("2 3 5 7")
        qemu.wait_for_prompt()

        # it is closed with the same key, and the keys go to the terminal again
        qemu.press("meta_l")
        qemu.press("meta_l")
        check_equal(qemu.run("echo closed"), "closed\n")

        # Monitor stops programs
        qemu.open_app("mines")
        time.sleep(0.5)
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu, "mines")
        qemu.click_taskbar("monitor")
        time.sleep(0.2)
        qemu.click(1000 - 28 - 35, 96 + 40 + 218 + 19)
        qemu.click_taskbar("terminal")
        wait_for_programs(qemu)


def test_saved_images():
    """Screenshots and drawings are valid files, with the right contents."""
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        shutil.copy(BUILD_DIR / "main_disk.raw", disk)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            screen = Path(directory) / "screen.ppm"
            qemu.move_mouse(20, 700)
            qemu.press("print")
            time.sleep(4)  # it is a big file
            check_contains(qemu.run("ls shots"), "shot1.bmp")

            qemu.click_taskbar("paint")
            time.sleep(0.5)
            qemu.click(500, 300)
            qemu.press("ctrl", "s")
            time.sleep(2)
            qemu.click_taskbar("terminal")
            check_contains(qemu.run("ls pictures"), "paint1.bmp")
            qemu.run("open pictures/paint1.bmp")
            time.sleep(1)
            check_equal(qemu.read_pixel(640, 400), b"\xff\xff\xff")
            qemu.screenshot(screen)

        partition = Path(directory) / "data.img"
        partition.write_bytes(disk.read_bytes()[(2048 + 16384) * 512:])
        for name, size, position, color in (
                ("shots/shot1.bmp", (1280, 800), (900, 600), 0x0C0C0E),
                ("pictures/paint1.bmp", (640, 440), (500 - 366, 300 - 176), 0x111113)):
            output = Path(directory) / "image.bmp"
            output.unlink(missing_ok=True)
            subprocess.run(["mcopy", "-i", partition, f"::{name}", output], check=True)
            image = output.read_bytes()
            check_equal(struct.unpack("<ii", image[18:26]), size)
            offset = 54 + (size[1] - 1 - position[1]) * size[0] * 3 + position[0] * 3
            check_equal(int.from_bytes(image[offset:offset + 3], "little"), color)


def test_file_manager():
    """Everything that Files can do. The terminal and fsck.fat check the result."""
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        shutil.copy(BUILD_DIR / "main_disk.raw", disk)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()

            def check(command, expected):
                qemu.click_taskbar("terminal")
                check_equal(qemu.run(command), expected)
                qemu.wait_for_prompt()
                qemu.click_taskbar("files")

            def list_files(path):
                qemu.click_taskbar("terminal")
                names = [line.split()[0] for line in qemu.run(f"ls {path}").splitlines()]
                qemu.wait_for_prompt()
                qemu.click_taskbar("files")
                return names

            def click_menu(position, y):
                """The y is relative to the mouse, where the menu opens."""
                qemu.click(*position, "right")
                time.sleep(0.1)
                qemu.click(position[0] + 60, position[1] + y)
                time.sleep(0.1)

            empty = 1000, 600
            qemu.click_taskbar("files")
            before = list_files("/")

            # a new folder, whose name can be written
            click_menu(empty, 20)
            qemu.type("Work\n")
            assert "work/" in list_files("/")
            qemu.type("\n")  # it's selected: open it

            # a file, with the button at the top: the menu is under it
            qemu.click(1050 - 35, 126 + 40 + 31)
            time.sleep(0.1)
            qemu.click(1040, 126 + 40 + 52 + 5 + 48)
            qemu.type("a\n")  # the extension stays
            assert list_files("/work") == ["a.txt"]

            # a wrong name can be corrected, and cancelled
            qemu.press("f2")
            qemu.type("a*b\n")
            for _ in range(3):
                qemu.press("backspace")
            qemu.type("b\n")
            assert list_files("/work") == ["b.txt"]
            qemu.press("f2")
            qemu.type("other")
            qemu.press("esc")
            assert list_files("/work") == ["b.txt"]

            # copies have another name, and nothing is replaced
            qemu.click_taskbar("terminal")
            qemu.run("echo contents > /work/b.txt")
            qemu.wait_for_prompt()
            qemu.click_taskbar("files")
            time.sleep(1.2)  # it notices the change
            qemu.press("ctrl", "c")
            qemu.press("ctrl", "v")
            qemu.press("ctrl", "v")
            check("cat /work/b2.txt /work/b3.txt", "contents\ncontents\n")

            # copy the folder, with everything; it can't be copied into itself
            qemu.press("backspace")
            qemu.press("ctrl", "c")
            qemu.press("ctrl", "v")
            assert list_files("/work2") == ["b.txt", "b2.txt", "b3.txt"]
            qemu.type("w\n")  # the next one with this letter is work
            qemu.press("ctrl", "v")
            assert list_files("/work") == ["b.txt", "b2.txt", "b3.txt"]

            # move a file to another folder, with the menu
            click_menu(get_file_position(0), 5 + 32 + 9 + 16)  # cut b.txt
            qemu.press("backspace")
            qemu.type("d\n")  # docs
            qemu.press("ctrl", "v")
            check("cat /docs/b.txt", "contents\n")
            assert list_files("/work") == ["b2.txt", "b3.txt"]

            # deleting asks before
            qemu.press("delete")
            time.sleep(0.1)
            qemu.press("esc")
            check("cat /docs/b.txt", "contents\n")
            qemu.press("delete")
            time.sleep(0.1)
            qemu.press("ret")
            check("cat /docs/b.txt", "/docs/b.txt: no such file or directory\n")

            # and folders are deleted with their files
            qemu.press("backspace")
            for _ in range(2):
                qemu.type("w")
                qemu.press("delete")
                time.sleep(0.1)
                qemu.click(440 + 400 - 22 - 55, 297 + 158 - 22 - 18)
            check_equal(list_files("/"), before)

            # the keys of the desktop don't arrive at the terminal
            qemu.click_taskbar("terminal")
            qemu.press("f2")
            check_equal(qemu.run("echo fine"), "fine\n")

        partition = Path(directory) / "data.img"
        partition.write_bytes(disk.read_bytes()[(2048 + 16384) * 512:])
        fsck = subprocess.run(["fsck.fat", "-n", partition], capture_output=True, text=True)
        assert fsck.returncode == 0, fsck.stdout


def test_desktop_multitasking():
    """The desktop works while a program is busy, and doesn't stop it."""
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.type("fault loop\n")
        time.sleep(0.3)
        qemu.click_taskbar("notes")
        qemu.type("Still working")
        qemu.press("ctrl", "s")
        qemu.press("ctrl", "c")  # it isn't for the program
        time.sleep(0.2)
        assert "^C" not in qemu.output()

        qemu.click_taskbar("terminal")
        qemu.press("ctrl", "c")
        qemu.wait_for("^C")
        qemu.wait_for_prompt()
        check_equal(qemu.run("cat notes.txt"), "Still working")

        # the message about a crash of the kernel is visible, whatever is on the screen
        qemu.wait_for_prompt()
        qemu.type("open readme.txt\n")
        time.sleep(0.2)
        qemu.click_taskbar("terminal")
        qemu.type("crash\n")
        qemu.wait_for("The system has been halted")
        qemu.wait_for_pixel(1000, 600, 0x0C0C0E)


def test_persistence():
    """Files are kept on the hard disk, even if the power goes off right after saving."""
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        shutil.copy(BUILD_DIR / "main_disk.raw", disk)

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            check_contains(qemu.run("sysinfo"), "FAT16", "on the hard disk")
            qemu.run("mkdir work")
            qemu.run("cat readme.txt readme.txt > work/copy.txt")
            qemu.run("rm test.txt")
            qemu.run("echo saved > note.txt")
            # leaving the block kills QEMU

        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            check_equal(qemu.run("cat note.txt"), "saved\n")
            check_equal(qemu.run("cat work/copy.txt"), 2 * (ROOT / "rootfs/readme.txt").read_text())
            check_contains(qemu.run("cat test.txt"), "no such file")

        partition = Path(directory) / "data.img"
        partition.write_bytes(disk.read_bytes()[(2048 + 16384) * 512:])
        fsck = subprocess.run(["fsck.fat", "-n", partition], capture_output=True, text=True)
        assert fsck.returncode == 0, fsck.stdout

        # without our label it isn't our partition: don't touch it
        subprocess.run(["fatlabel", partition, "OTHER"], check=True, capture_output=True)
        image = disk.read_bytes()[:(2048 + 16384) * 512] + partition.read_bytes()
        disk.write_bytes(image)
        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            check_contains(qemu.run("sysinfo"), "in memory")
            qemu.run("echo x > other.txt")
        assert disk.read_bytes() == image


def test_rebuild_keeps_files():
    """Building the disk image again doesn't delete what the user has in it."""
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "disk.raw"
        files = Path(directory) / "files"
        shutil.copytree(BUILD_DIR / "rootfs", files)

        def build(expected_code=0):
            result = subprocess.run([ROOT / "build_scripts/make_disk_image.sh", disk, str(32 * 1024 * 1024), files],
                                    env={**os.environ, "BUILD_DIR": str(BUILD_DIR)}, capture_output=True, text=True)
            assert result.returncode == expected_code, result.stdout + result.stderr
            return result.stdout + result.stderr

        build()
        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            qemu.run("mkdir work")
            qemu.run("echo mine > work/new.txt")
            qemu.run("echo changed > test.txt")
            qemu.run("rm docs/boot.txt")
            check_contains(build(expected_code=1), "in use")

        # a new version of the OS
        (files / "readme.txt").write_text("new version\n")
        (files / "test.txt").write_text("new version\n")
        (files / "bin/wc").unlink()
        build()
        build()  # nothing else changes
        with Qemu(disk) as qemu:
            qemu.wait_for_prompt()
            check_equal(qemu.run("cat work/new.txt"), "mine\n")
            check_equal(qemu.run("cat test.txt"), "changed\n")
            check_equal(qemu.run("cat readme.txt"), "new version\n")
            check_contains(qemu.run("wc"), "command not found")
            assert "no such file" not in qemu.run("cat docs/boot.txt")

        # an image which can't be read isn't replaced
        broken = bytes(32 * 1024 * 1024)
        disk.write_bytes(broken)
        check_contains(build(expected_code=1), "Can't read")
        assert disk.read_bytes() == broken


def test_little_memory_without_desktop():
    with Qemu("floppy", ["-m", "16"]) as qemu:
        qemu.wait_for_prompt()
        check_contains(qemu.run("sysinfo"), "VBE framebuffer, 156x44")
        check_contains(qemu.run("open test.txt"), "needs the desktop")
        check_contains(qemu.run("calcpad"), "needs the desktop")
        qemu.wait_for_prompt()

        # programs which can have a window use the whole screen instead
        qemu.type("tetris\n")
        time.sleep(0.3)
        for _ in range(16):  # let the pieces pile up
            qemu.press("spc", delay=0.04)
        qemu.wait_for("Game over! Your score: ")
        qemu.wait_for_prompt()
        check_equal(qemu.run("cat readme.txt | grep hilt | wc"), "1 lines, 4 words, 20 bytes\n")


def test_full_disk():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.run("cat readme.txt readme.txt > a.txt")
        for source, destination in ("ab", "bc", "cd"):  # each one is 3 times bigger
            check_equal(qemu.run("cat {0}.txt {0}.txt {0}.txt > {1}.txt".format(source, destination)), "")

        results = [qemu.run(f"cp d.txt {i}.txt") for i in range(8)]
        first_error = next(i for i, result in enumerate(results) if result)
        assert first_error > 0
        for i in range(first_error, 8):
            check_equal(results[i], f"{i}.txt: not enough space\n")
            check_contains(qemu.run(f"cat {i}.txt"), "no such file")

        # deleting something makes space
        qemu.run("rm 0.txt")
        check_equal(qemu.run("cp d.txt new.txt"), "")
        check_contains(qemu.run("cat test.txt"), "Hello world from a file!!!")


def test_editor():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        def edit(name, *keys):
            """Opens the editor and presses keys: names, tuples or text (after a =)."""
            qemu.type(f"edit {name}\n")
            for key in keys:
                if isinstance(key, tuple):
                    qemu.press(*key)
                elif key.startswith("="):
                    qemu.type(key[1:])
                else:
                    qemu.press(key)
            qemu.wait_for_prompt()

        save, leave = ("ctrl", "s"), ("ctrl", "q")

        edit("new.txt", "=first line\nthird\n", "up", "=second\n", save, leave)
        check_equal(qemu.run("cat new.txt"), "first line\nsecond\nthird\n")
        qemu.wait_for_prompt()

        # the column is kept when moving over a shorter line
        edit("new.txt", "end", "down", "down", "=!", "up", "home", "delete", "=S", "pgdn", "=end", save, leave)
        check_equal(qemu.run("cat new.txt"), "first line\nSecond\nthird!\nend")
        qemu.wait_for_prompt()

        edit("new.txt", "=lost", leave, leave)
        check_equal(qemu.run("cat new.txt"), "first line\nSecond\nthird!\nend")


def test_small_memory():
    with Qemu("floppy", ["-m", "10"]) as qemu:
        qemu.wait_for_prompt()
        check_contains(qemu.run("cat test.txt"), "Hello world")


def test_big_memory():
    with Qemu("disk", ["-m", "3G"]) as qemu:
        qemu.wait_for_prompt()
        check_contains(qemu.run("meminfo"), "usable")


def test_uptime():
    def read_uptime():
        return float(qemu.run("uptime").split(":")[-1])

    with Qemu() as qemu:
        qemu.wait_for_prompt()
        begin, begin_uptime = time.monotonic(), read_uptime()
        time.sleep(3)
        elapsed, uptime = time.monotonic() - begin, read_uptime() - begin_uptime
        assert abs(elapsed - uptime) < 1, f"{uptime} seconds instead of {elapsed}"


def test_apps():
    with Qemu() as qemu:
        qemu.wait_for_prompt()

        # going up from the start position, the snake hits the wall
        qemu.type("snake\n")
        time.sleep(0.5)
        qemu.press("up")
        qemu.wait_for("Game over! Your score: ")
        qemu.wait_for_prompt()

        qemu.type("snake\nq")
        qemu.wait_for("Game over! Your score: 0")
        qemu.wait_for_prompt()

        qemu.type("gradient\n")
        time.sleep(0.5)
        qemu.press("spc")
        qemu.wait_for_prompt()
        check_contains(qemu.run("echo still alive"), "still alive")


def test_crash():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.type("crash\n")
        check_contains(qemu.wait_for("The system has been halted"),
                       "KERNEL PANIC", "Divide by zero error (exception 0, error code 0)", "eip 001")


def check_exits(command):
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.type(command)
        try:
            qemu.press("ret")
        except ConnectionError:
            pass  # it was faster than us
        qemu.process.wait(timeout=10)


def test_reboot():
    check_exits("reboot")  # QEMU runs with -no-reboot


def test_shutdown():
    check_exits("shutdown")


def test_acpi():
    for machine in ("pc", "q35"):
        with Qemu("floppy", ["-machine", machine]) as qemu:
            qemu.wait_for_prompt()
            check_contains(qemu.run("dmesg"), "Found ACPI")
            qemu.type("shutdown")
            try:
                qemu.press("ret")
            except ConnectionError:
                pass  # it was faster than us
            qemu.process.wait(timeout=10)
            assert qemu.output().endswith("Turning off with ACPI.\n")
    with Qemu("floppy", ["-no-acpi"]) as qemu:
        qemu.wait_for_prompt()
        check_contains(qemu.run("dmesg"), "ACPI can't be used")


def run_test(test):
    begin = time.monotonic()
    try:
        test()
        error = None
    except Exception:
        error = traceback.format_exc()
    return test.__name__, time.monotonic() - begin, error


def main():
    tests = {name: test for name, test in globals().items() if name.startswith("test_")}
    selected = [tests[name] for name in sys.argv[1:]] or tests.values()
    failures = 0

    with ThreadPoolExecutor(max_workers=max(2, (os.cpu_count() or 2) // 2)) as executor:
        for name, duration, error in executor.map(run_test, selected):
            print(f"{'FAIL' if error else 'ok':4}  {name} ({duration:.1f}s)", flush=True)
            if error:
                failures += 1
                print(error)

    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()

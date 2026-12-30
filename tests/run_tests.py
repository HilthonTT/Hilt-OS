#!/usr/bin/env python3
"""Tests of the finished build; use "make test" to run them.

The names of the tests to run can be passed as arguments. They are independent
from each other, so they run in parallel."""

import os
import random
import subprocess
import sys
import tempfile
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from qemu import BUILD_DIR, Qemu

ROOT = Path(__file__).resolve().parent.parent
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
         ROOT / "src/libs/core/format.c", ROOT / "src/libs/fat/fat.c", ROOT / "src/libs/fat/fat_write.c",
         ROOT / "src/kernel/mm/heap.c", ROOT / "src/kernel/fs/filesystem.c",
         ROOT / "src/kernel/shell/calculator.c"],
        check=True)
    return program


def test_unit():
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([build_unit_tests(directory)], check=True)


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
        check_contains(qemu.wait_for("hilt:"), "Found 8259 PIC.", "Hilt OS 1.0", f"started from the {drive}")

        for file in ("readme.txt", "docs/boot.txt", "mydir/test.txt"):
            check_equal(qemu.run("cat " + file), (rootfs / file).read_text())

        check_contains(qemu.run("ls"), "  docs/\n", "readme.txt", "26 bytes")
        check_contains(qemu.run("tree"), "/\n", "  docs/\n    boot.txt\n")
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
        check_contains(qemu.run("sysinfo"), "Hilt OS", console, "FAT12, 256 KB")
        check_contains(qemu.run("nonsense"), "nonsense: command not found")
        check_contains(qemu.run("cat"), "Usage: cat")
        check_contains(qemu.run("date"), time.strftime("%Y-", time.gmtime()))

        for _ in range(3):  # scroll the whole screen
            qemu.run("help")


def test_floppy():
    check_shell("floppy", "floppy disk", "VBE framebuffer, 124x42")


def test_disk():
    check_shell("disk", "hard disk", "VBE framebuffer, 124x42")


def test_text_mode():
    # this video card doesn't support 1024x768 with 32 bits per pixel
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
        check("touch empty")
        check_contains(qemu.run("ls"), "empty                0 bytes")
        check("echo x > much-too-long.txt", "much-too-long.txt: invalid name; "
              "names have up to 8 characters, plus 3 for the extension\n")
        check("echo x >", "missing output file\n")

        # errors aren't saved
        check("cat nothing > out.txt", "nothing: no such file or directory\n")
        check("cat out.txt")


def test_full_disk():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.run("help > a.txt")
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
                       "KERNEL PANIC", "Divide by zero error (exception 0, error code 0)", "eip 0010")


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

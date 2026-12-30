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


def test_unit():
    with tempfile.TemporaryDirectory() as directory:
        program = Path(directory) / "unit_tests"
        subprocess.run(
            ["gcc", "-std=c11", "-g", "-Wall", "-Wextra", "-fsanitize=address,undefined",
             "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast",
             "-I", ROOT / "src/libs", "-idirafter", ROOT / "src/kernel", "-o", program,
             ROOT / "tests/unit_tests.c",
             ROOT / "src/libs/core/format.c", ROOT / "src/libs/fat/fat.c",
             ROOT / "src/kernel/mm/heap.c", ROOT / "src/kernel/fs/filesystem.c"],
            check=True)
        subprocess.run([program], check=True)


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
        check_contains(qemu.wait_for("nanobyte:"), "Found 8259 PIC.", f"Booted from drive {drive}h")

        for file in ("readme.txt", "docs/boot.txt", "mydir/test.txt"):
            text = (rootfs / file).read_text()
            check_equal(qemu.run("cat " + file).removeprefix("/$ "), text)

        check_contains(qemu.run("ls"), "<DIR>  docs", "readme.txt", "26  test.txt")
        check_contains(qemu.run("cd MyDir/../docs"), "")
        check_contains(qemu.run("pwd"), "/docs\n")
        check_contains(qemu.run("ls"), "boot.txt")
        check_contains(qemu.run("cat ../test.txt"), "Hello world from a file!!!")
        check_contains(qemu.run("cd nothing"), "nothing: no such file or directory")
        check_contains(qemu.run("cd boot.txt"), "boot.txt: not a directory")
        check_contains(qemu.run("cat ."), ".: is a directory")
        qemu.run("cd")
        check_contains(qemu.run("hexdump test.txt"),
                       "00000000  48 65 6c 6c 6f 20 77 6f 72 6c 64 20 66 72 6f 6d  Hello world from\n"
                       "00000010  20 61 20 66 69 6c 65 21 21 21                     a file!!!\n")

        check_contains(qemu.run("echo Hello, World! (1+1=2)"), "Hello, World! (1+1=2)\n")
        check_contains(qemu.run("help"), "shutdown")
        check_contains(qemu.run("meminfo"), "usable", "Heap:")
        check_contains(qemu.run("sysinfo"), console, "FAT12, 256 KB")
        check_contains(qemu.run("nonsense"), "nonsense: command not found")
        check_contains(qemu.run("cat"), "Usage: cat")
        check_contains(qemu.run("date"), time.strftime("%Y-", time.gmtime()))

        # line editing and history
        qemu.type("echo abd\bc\n")
        qemu.wait_for("\nabc\n")
        qemu.press("up")
        qemu.press("ret")
        qemu.wait_for("\nabc\n")
        qemu.type("echo cancelled")
        qemu.press("ctrl", "c")
        check_equal(qemu.wait_for("^C\n").count("\n"), 0)

        qemu.wait_for_prompt()
        for _ in range(3):  # scroll the whole screen
            qemu.run("help")


def test_floppy():
    check_shell("floppy", "00", "VBE framebuffer, 128x48")


def test_disk():
    check_shell("disk", "80", "VBE framebuffer, 128x48")


def test_text_mode():
    # this video card doesn't support 1024x768 with 32 bits per pixel
    check_shell("floppy", "00", "VGA text mode, 80x25", ["-vga", "cirrus"])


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
        check_contains(qemu.wait_for("KERNEL PANIC!"), "Unhandled exception 0: Divide by zero error", "eip=0010")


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

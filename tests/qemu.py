"""Runs the OS in QEMU: presses keys, reads the serial port, takes screenshots."""

import json
import socket
import subprocess
import tempfile
import time
from pathlib import Path

BUILD_DIR = Path(__file__).resolve().parent.parent / "build"

BOOT_MEDIA = {
    "floppy": ["-drive", f"file={BUILD_DIR}/main_floppy.img,format=raw,if=floppy,snapshot=on", "-boot", "a"],
    "disk": ["-drive", f"file={BUILD_DIR}/main_disk.raw,format=raw,snapshot=on", "-boot", "c"],
}

KEY_DELAY = 0.005  # seconds

PROMPT_START = "hilt:"
PROMPT = "$ "

# QEMU names of the keys which aren't letters or digits
KEY_NAMES = {
    " ": "spc", "\n": "ret", "\b": "backspace", "\t": "tab", ".": "dot", "/": "slash", "-": "minus",
    ",": "comma", ";": "semicolon", "'": "apostrophe", "=": "equal", "\\": "backslash",
}
SHIFTED_KEYS = dict(zip('!@#$%^&*()_+:"<>?|', "1234567890-=;',./\\"))


class Qemu:
    def __init__(self, medium="floppy", options=()):
        self._directory = tempfile.TemporaryDirectory(prefix="hilt-")
        directory = Path(self._directory.name)
        self._serial = directory / "serial.txt"
        self._serial.touch()
        self._position = 0

        self.process = subprocess.Popen(
            ["qemu-system-i386", "-display", "none", "-no-reboot",
             "-serial", f"file:{self._serial}",
             "-qmp", f"unix:{directory}/qmp,server=on,wait=off",
             *BOOT_MEDIA[medium], *options],
            stdin=subprocess.DEVNULL)
        try:
            self._connect(directory / "qmp")
        except BaseException:
            self.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        self.process.kill()
        self.process.wait()
        self._directory.cleanup()

    def _connect(self, path):
        self._socket = socket.socket(socket.AF_UNIX)
        self._socket.settimeout(10)
        deadline = time.monotonic() + 10
        while True:
            try:
                self._socket.connect(str(path))
                break
            except OSError:
                if time.monotonic() > deadline or self.process.poll() is not None:
                    raise
                time.sleep(0.02)
        self._qmp = self._socket.makefile("rw")
        self._qmp.readline()  # greeting
        self.command("qmp_capabilities")

    def command(self, name, **arguments):
        self._qmp.write(json.dumps({"execute": name, "arguments": arguments}) + "\n")
        self._qmp.flush()
        while True:
            line = self._qmp.readline()
            if not line:
                raise ConnectionError("QEMU exited")
            reply = json.loads(line)
            if "error" in reply:
                raise RuntimeError(reply["error"]["desc"])
            if "return" in reply:
                return reply["return"]
            # anything else is an event

    def press(self, *keys, delay=KEY_DELAY):
        """Presses keys together, by their QEMU names, and releases them."""
        for is_down in (True, False):
            for key in keys if is_down else reversed(keys):
                self.command("input-send-event", events=[
                    {"type": "key", "data": {"down": is_down, "key": {"type": "qcode", "data": key}}}])
            time.sleep(delay)

    def type(self, text, delay=KEY_DELAY):
        for char in text:
            if char in SHIFTED_KEYS or char.isupper():
                char = SHIFTED_KEYS.get(char, char.lower())
                self.press("shift", KEY_NAMES.get(char, char), delay=delay)
            else:
                self.press(KEY_NAMES.get(char, char), delay=delay)

    def output(self):
        """Everything received from the serial port."""
        return self._serial.read_bytes().decode("cp437").replace("\r\n", "\n")

    def wait_for(self, text, timeout=20):
        """Returns the output up to the next occurrence of the text."""
        deadline = time.monotonic() + timeout
        while True:
            output = self.output()
            end = output.find(text, self._position)
            if end >= 0:
                result = output[self._position:end]
                self._position = end + len(text)
                return result
            if time.monotonic() > deadline or self.process.poll() is not None:
                raise AssertionError(f"{text!r} not found in the output:\n{output[self._position:]}")
            time.sleep(0.02)

    def run(self, command):
        """Runs a shell command and returns its output."""
        self.type(command + "\n")
        self.wait_for(command + "\n")
        return self.wait_for(PROMPT_START)

    def wait_for_prompt(self):
        self.wait_for(PROMPT)

    def screenshot(self, path):
        """Saves the screen as a PPM image."""
        self.command("screendump", filename=str(Path(path).resolve()))

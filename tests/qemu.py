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

# icons of the taskbar, from left to right
TASKBAR = ["start", "terminal", "files", "notes", "pictures", "paint", "monitor", "calculator", "settings"]

# QEMU names of the keys which aren't letters or digits
KEY_NAMES = {
    " ": "spc", "\n": "ret", "\b": "backspace", "\t": "tab", ".": "dot", "/": "slash", "-": "minus",
    ",": "comma", ";": "semicolon", "'": "apostrophe", "=": "equal", "\\": "backslash",
}
SHIFTED_KEYS = dict(zip('!@#$%^&*()_+:"<>?|', "1234567890-=;',./\\"))


def taskbar_position(name):
    return 640 + 44 * (TASKBAR.index(name) - len(TASKBAR) // 2), 776


class VMStoppedError(RuntimeError):
    """The computer was turned off, but QEMU hasn't exited yet."""


class Qemu:
    def __init__(self, medium="floppy", options=()):
        """The medium can also be the path of a disk image, which will be modified."""
        self._directory = tempfile.TemporaryDirectory(prefix="hilt-")
        directory = Path(self._directory.name)
        self._serial = directory / "serial.txt"
        self._serial.touch()
        self._position = 0

        self.process = subprocess.Popen(
            ["qemu-system-i386", "-display", "none", "-no-reboot",
             "-serial", f"file:{self._serial}",
             "-qmp", f"unix:{directory}/qmp,server=on,wait=off",
             *(BOOT_MEDIA.get(medium) or ["-drive", f"file={medium},format=raw", "-boot", "c"]), *options],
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
                description = reply["error"]["desc"]
                raise (VMStoppedError if description == "VM not running" else RuntimeError)(description)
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

    def move_mouse(self, x, y):
        """Moves the mouse to a position on the screen."""
        # the mouse only knows relative movements, so go to the corner first
        self.move_mouse_by(-2000, -2000)  # to the corner
        self.move_mouse_by(x, y)
        time.sleep(0.05)

    def move_mouse_by(self, x, y):
        while x or y:
            step_x, step_y = (max(min(value, 100), -100) for value in (x, y))
            self._send_movement(step_x, step_y)
            x, y = x - step_x, y - step_y

    def _send_movement(self, x, y):
        self.command("input-send-event", events=[
            {"type": "rel", "data": {"axis": axis, "value": value}} for axis, value in (("x", x), ("y", y))])
        time.sleep(0.005)

    def hold_button(self, is_down, button="left"):
        self.command("input-send-event", events=[{"type": "btn", "data": {"down": is_down, "button": button}}])
        time.sleep(0.05)

    def click(self, x, y, button="left"):
        self.move_mouse(x, y)
        self.hold_button(True, button)
        self.hold_button(False, button)

    def double_click(self, x, y):
        self.click(x, y)
        self.hold_button(True)
        self.hold_button(False)

    def click_taskbar(self, name):
        """Clicks on an icon of the taskbar, at the bottom of the desktop."""
        self.click(*taskbar_position(name))

    def open_app(self, name):
        """Searches it in the start menu."""
        self.press("meta_l")
        self.type(name + "\n")

    def read_pixel(self, x, y):
        """Color of a pixel, as 3 bytes."""
        path = Path(self._directory.name) / "pixel.ppm"
        self.screenshot(path)
        image = path.read_bytes()
        width = int(image.split()[1])
        offset = len(image) - width * int(image.split()[2]) * 3 + (y * width + x) * 3
        return image[offset:offset + 3]

    def wait_for_pixel(self, x, y, color, timeout=20):
        """Waits until a pixel has a color, which is 0xRRGGBB."""
        deadline = time.monotonic() + timeout
        while (actual := self.read_pixel(x, y)) != color.to_bytes(3, "big"):
            if time.monotonic() > deadline:
                raise AssertionError(f"the pixel at {x}, {y} is {actual.hex()} instead of {color:06x}")
            time.sleep(0.05)

    def wait_for_other_pixel(self, x, y, color, timeout=20):
        """Waits until a pixel doesn't have a color anymore, which is 0xRRGGBB."""
        deadline = time.monotonic() + timeout
        while self.read_pixel(x, y) == color.to_bytes(3, "big"):
            if time.monotonic() > deadline:
                raise AssertionError(f"the pixel at {x}, {y} is still {color:06x}")
            time.sleep(0.05)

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

    def run_until_exit(self, command):
        """Runs a shell command which turns off or restarts the computer."""
        self.type(command)
        try:
            self.press("ret")
        except (ConnectionError, VMStoppedError):
            pass  # it was faster than us, before the key was released
        self.process.wait(timeout=10)

    def wait_for_prompt(self):
        self.wait_for(PROMPT)

    def screenshot(self, path):
        """Saves the screen as a PPM image."""
        self.command("screendump", filename=str(Path(path).resolve()))

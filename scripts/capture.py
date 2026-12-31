#!/usr/bin/env python3
"""Takes the screenshots and records the GIFs in docs/images; needs ffmpeg.

The names of the captures to make can be passed as arguments, for example "snake"."""

import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))

from qemu import Qemu, taskbar_position  # noqa: E402

OUTPUT_DIR = ROOT / "docs" / "images"
TYPING_DELAY = 0.04
TERMINAL_CROP = "860:664:210:44"


def ffmpeg(*arguments):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *map(str, arguments)], check=True)


def take_screenshot(qemu, name):
    time.sleep(0.2)  # let it finish drawing
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "screen.ppm"
        qemu.screenshot(image)
        ffmpeg("-i", image, OUTPUT_DIR / f"{name}.png")


class Recorder:
    """Records the screen to a GIF, while the code inside of the with block runs."""

    def __init__(self, qemu, name, fps=10, width=768, colors=32, crop=None):
        self._qemu = qemu
        self._output = OUTPUT_DIR / f"{name}.gif"
        self._fps = fps
        self._filters = [f"crop={crop}"] if crop else []
        self._filters.append(f"scale={width}:-1:flags=area")
        self._colors = colors
        self._stop = threading.Event()
        self._lock = threading.Lock()
        self._error = None

    def __enter__(self):
        self._directory = tempfile.TemporaryDirectory()
        self._frames = []  # (time, path)

        # the connection to QEMU is shared with the thread that presses keys
        command = self._qemu.command

        def locked_command(*args, **kwargs):
            with self._lock:
                return command(*args, **kwargs)

        self._qemu.command = locked_command
        self._thread = threading.Thread(target=self._record)
        self._thread.start()
        return self

    def _record(self):
        try:
            next_frame = time.monotonic()
            while not self._stop.is_set():
                path = Path(self._directory.name) / f"{len(self._frames):05}.ppm"
                self._frames.append((time.monotonic(), path))
                self._qemu.screenshot(path)
                next_frame += 1 / self._fps
                time.sleep(max(0, next_frame - time.monotonic()))
        except Exception as error:
            self._error = error

    def __exit__(self, exception_type, *_):
        self._stop.set()
        self._thread.join()
        del self._qemu.command  # back to the method of the class
        with self._directory:
            if self._error:
                raise self._error
            if exception_type is None:
                self._encode()

    def _encode(self):
        # use the real duration of the frames, so the speed is right
        times = [frame_time for frame_time, _ in self._frames] + [time.monotonic()]
        frame_list = Path(self._directory.name) / "frames.txt"
        frame_list.write_text("".join(
            f"file '{path}'\nduration {end - begin:.3f}\n"
            for (begin, path), end in zip(self._frames, times[1:])))

        filters = ",".join(self._filters)
        ffmpeg("-f", "concat", "-safe", "0", "-i", frame_list, "-filter_complex",
               f"fps={self._fps},{filters},split[a][b];"
               f"[a]palettegen=max_colors={self._colors}:stats_mode=full[p];"
               "[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle",
               self._output)


def type_slowly(qemu, text):
    qemu.type(text, delay=TYPING_DELAY)


class Mouse:
    """Moves the mouse smoothly, like a person would do it."""

    def __init__(self, qemu, x=600, y=640):
        self._qemu = qemu
        self._x, self._y = x, y
        qemu.move_mouse(x, y)

    def go(self, x, y, duration=0.45):
        start_x, start_y = self._x, self._y
        steps = max(int(duration / 0.02), 1)
        for step in range(1, steps + 1):
            position = step / steps
            position = position * position * (3 - 2 * position)  # slower at both ends
            new_x, new_y = (round(start + (end - start) * position) for start, end in ((start_x, x), (start_y, y)))
            self._qemu.move_mouse_by(new_x - self._x, new_y - self._y)
            self._x, self._y = new_x, new_y
            time.sleep(0.01)
        time.sleep(0.15)

    def click(self, x, y):
        self.go(x, y)
        self._qemu.hold_button(True)
        self._qemu.hold_button(False)
        time.sleep(0.5)

    def click_taskbar(self, name):
        self.click(*taskbar_position(name))

    def drag(self, from_x, from_y, to_x, to_y):
        self.go(from_x, from_y)
        self._qemu.hold_button(True)
        self.go(to_x, to_y, 0.8)
        self._qemu.hold_button(False)


def draw(mouse, points):
    """Draws a line in Paint, without lifting the button."""
    mouse.go(*points[0], 0.2)
    mouse._qemu.hold_button(True)
    for point in points[1:]:
        mouse.go(*point, 0.25)
    mouse._qemu.hold_button(False)


def draw_picture(mouse):
    """The logo, in Paint, which is in the middle of the screen."""
    mouse.click(338, 387)  # the thickest brush
    draw(mouse, [(610, 325), (610, 490)])
    draw(mouse, [(760, 295), (760, 460)])
    draw(mouse, [(610, 410), (760, 370)])
    mouse.click(293, 263)  # red
    draw(mouse, [(560, 550), (810, 550)])


def play_tetris(qemu, delay, pause):
    for keys in (["left"] * 4, ["right"] * 4, ["left"], ["up", "right", "right"], ["left"] * 2, ["up"]):
        for key in keys:
            qemu.press(key, delay=delay)
        qemu.press("spc")
        time.sleep(pause)


def capture_desktop():
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()
        mouse = Mouse(qemu)
        with Recorder(qemu, "desktop", fps=10, width=900, colors=128):
            time.sleep(1)
            type_slowly(qemu, "sysinfo\n")
            time.sleep(1.2)

            # two windows next to each other
            mouse.click(990, 78)  # minimize the terminal
            mouse.click_taskbar("start")
            time.sleep(0.6)
            type_slowly(qemu, "mon")
            time.sleep(0.7)
            qemu.type("\n")
            mouse.click_taskbar("files")
            mouse.click(320, 255)  # Pictures
            mouse.click(320, 183)  # Home
            time.sleep(0.4)
            qemu.press("alt", "t")
            time.sleep(2)

            # draw in another workspace
            mouse.click(54, 776)
            mouse.click_taskbar("paint")
            draw_picture(mouse)
            qemu.press("ctrl", "s")
            time.sleep(1.6)

            # the themes
            mouse.click_taskbar("settings")
            for index in (2, 1, 0):
                mouse.click(557 + 174 * index, 228)
                time.sleep(1.2)

            # a program with a window
            mouse.click(84, 776)
            qemu.press("meta_l")
            time.sleep(0.6)
            type_slowly(qemu, "tetris\n")
            time.sleep(0.6)
            play_tetris(qemu, 0.06, 0.4)
            mouse.click(1230, 776)  # the calendar
            time.sleep(1.2)
            mouse.click(200, 300)
            mouse.click(24, 776)
            time.sleep(1.2)


def capture_screenshots():
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()
        qemu.run("clear")
        for command in ("sysinfo", "ls", "cat readme.txt | sort | wc", "calc (1 + 2) * 0x10", "lspci",
                        "dmesg | tail -3", "fault kernel"):
            qemu.run(command)
        time.sleep(6)  # until there isn't any notification
        take_screenshot(qemu, "terminal")

        qemu.press("alt", "2")
        qemu.press("meta_l")
        time.sleep(0.5)
        take_screenshot(qemu, "start")
        qemu.type("no")
        time.sleep(0.5)
        take_screenshot(qemu, "search")
        qemu.press("esc")

        # some windows, one over the other
        qemu.click_taskbar("files")
        time.sleep(0.3)
        qemu.click(710, 360, "right")
        qemu.move_mouse_by(50, 120)
        take_screenshot(qemu, "files")
        qemu.press("esc")
        qemu.press("esc")  # nothing is selected
        mouse = Mouse(qemu)
        mouse.drag(500, 146, 330, 90)
        qemu.click_taskbar("calculator")
        time.sleep(0.5)
        qemu.type("12*(3+4)\n")
        mouse = Mouse(qemu)
        mouse.drag(560, 218, 700, 270)
        qemu.click(1230, 776)
        qemu.move_mouse(1000, 170)
        take_screenshot(qemu, "desktop")
        qemu.press("esc")
        qemu.press("alt", "q")  # the calculator
        time.sleep(0.5)  # it is a program, which closes its own window
        qemu.press("alt", "q")  # Files, to open it in the next workspace

        # all the space for four windows
        qemu.press("alt", "3")
        for name in ("files", "monitor", "notes"):
            qemu.click_taskbar(name)
            time.sleep(0.5)
        qemu.type("Ideas for Hilt OS\n\n- write a network driver\n- use more than one processor\n"
                  "- beat my Tetris record")
        qemu.press("ctrl", "s")
        qemu.click_taskbar("pictures")
        time.sleep(1.5)
        qemu.move_mouse(900, 720)
        qemu.press("alt", "t")
        time.sleep(3)
        take_screenshot(qemu, "tiling")

        qemu.press("alt", "4")
        qemu.open_app("theme: light")
        time.sleep(1.5)
        qemu.click_taskbar("paint")
        time.sleep(0.5)
        draw_picture(Mouse(qemu))
        qemu.press("ctrl", "s")
        time.sleep(1.5)
        take_screenshot(qemu, "light")

        qemu.press("alt", "1")
        qemu.open_app("theme: black")
        time.sleep(1.5)
        qemu.run("clear")
        qemu.type("crash\n")
        qemu.wait_for("The system has been halted")
        take_screenshot(qemu, "panic")


def capture_programs():
    """Several programs at the same time."""
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()
        qemu.press("alt", "2")
        qemu.open_app("tetris")
        time.sleep(0.6)
        play_tetris(qemu, 0.03, 0.1)
        mouse = Mouse(qemu)
        mouse.drag(560, 116, 250, 90)
        qemu.open_app("mines")
        time.sleep(0.6)
        mouse = Mouse(qemu)
        mouse.drag(560, 164, 670, 130)
        qemu.click(770, 420)
        time.sleep(0.5)
        qemu.move_mouse(1100, 640)
        take_screenshot(qemu, "programs")


def capture_text_mode():
    with Qemu("floppy", ["-vga", "cirrus"]) as qemu:
        qemu.wait_for_prompt()
        qemu.run("sysinfo")
        take_screenshot(qemu, "text-mode")


def capture_gradient():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        qemu.type("gradient\n")
        time.sleep(1)
        with Recorder(qemu, "gradient", fps=10, width=384, colors=128):
            time.sleep(3)


def capture_basic():
    with Qemu("disk") as qemu:
        qemu.wait_for_prompt()
        qemu.run("clear")
        with Recorder(qemu, "basic", width=860, crop=TERMINAL_CROP):
            time.sleep(0.5)
            type_slowly(qemu, "basic\n")
            for line in ("10 FOR I = 1 TO 5", "20 PRINT I; \" squared is \"; I * I", "30 NEXT I", "RUN"):
                time.sleep(0.3)
                type_slowly(qemu, line + "\n")
            time.sleep(1.2)
            type_slowly(qemu, "SAVE squares.bas\nEXIT\n")
            time.sleep(0.5)
            type_slowly(qemu, "basic squares.bas | grep 16\n")
            time.sleep(2)


def find_tile(image, color):
    """Position, in snake tiles, of the first tile with a color; None if there isn't any."""
    header, data = image.split(b"\n255\n", 1)
    width = int(header.split()[1])
    for y in range(BOARD_ROWS):
        for x in range(BOARD_COLUMNS):
            pixel = 3 * ((BOARD_Y + y * TILE_HEIGHT + TILE_HEIGHT // 2) * width + BOARD_X + x * 16 + 8)
            if data[pixel:pixel + 3] == color:
                return x, y
    return None


# where src/kernel/apps/snake.c draws the board in the terminal of a 1280x800 screen, in pixels
BOARD_COLUMNS, BOARD_ROWS = 36, 20
BOARD_X, BOARD_Y = 352, 216
TILE_HEIGHT = 18
HEAD_COLOR = bytes((0xF2, 0xF2, 0xF5))  # COLOR_ACCENT
FOOD_COLOR = bytes((0xF0, 0x71, 0x6A))  # COLOR_ERROR
OPPOSITE = {"up": "down", "down": "up", "left": "right", "right": "left"}


def play_snake(qemu, duration):
    """Looks at the screen and goes straight to the food."""
    direction = "right"
    deadline = time.monotonic() + duration

    with tempfile.TemporaryDirectory() as directory:
        screen = Path(directory) / "screen.ppm"
        while time.monotonic() < deadline:
            qemu.screenshot(screen)
            image = screen.read_bytes()
            head, food = find_tile(image, HEAD_COLOR), find_tile(image, FOOD_COLOR)
            if head is None or food is None:
                continue  # it was being drawn

            wanted = []
            if food[0] != head[0]:
                wanted.append("right" if food[0] > head[0] else "left")
            if food[1] != head[1]:
                wanted.append("down" if food[1] > head[1] else "up")
            if direction in wanted or not wanted:
                continue

            if wanted[0] == OPPOSITE[direction]:
                # turn around in two steps, away from the border
                if direction in ("left", "right"):
                    wanted = ["down" if head[1] < BOARD_ROWS / 2 else "up"]
                else:
                    wanted = ["right" if head[0] < BOARD_COLUMNS / 2 else "left"]
            direction = wanted[0]
            qemu.press(direction)
            time.sleep(0.13)  # one step of the game


def capture_snake():
    with Qemu() as qemu:
        qemu.wait_for_prompt()
        with Recorder(qemu, "snake", fps=12, width=860, crop=TERMINAL_CROP):
            type_slowly(qemu, "snake\n")
            play_snake(qemu, 15)


CAPTURES = {
    "desktop": capture_desktop,
    "screenshots": capture_screenshots,
    "programs": capture_programs,
    "text_mode": capture_text_mode,
    "gradient": capture_gradient,
    "snake": capture_snake,
    "basic": capture_basic,
}


def main():
    captures = [CAPTURES[name] for name in sys.argv[1:]] or list(CAPTURES.values())
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    with ThreadPoolExecutor(max_workers=len(captures)) as executor:
        for future in [executor.submit(capture) for capture in captures]:
            future.result()


if __name__ == "__main__":
    main()

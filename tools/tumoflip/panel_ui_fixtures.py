"""Isolated 128x64 visual templates. Imports no application, service or radio code."""
from contextlib import AbstractContextManager
from dataclasses import dataclass
import functools
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "assets/icons/StatusBar"
FONT_NAMES = ("u8g2_font_helvB08_tr", "u8g2_font_haxrcorp4089_tr",
              "u8g2_font_5x7_tr", "u8g2_font_haxrcorp4089_t_cyrillic",
              "u8g2_font_5x8_t_cyrillic", "u8g2_font_6x13B_t_cyrillic")
GRAPHICS = ("u8g2_setup.c", "u8g2_font.c", "u8g2_buffer.c", "u8g2_hvline.c",
            "u8g2_ll_hvline.c", "u8g2_line.c", "u8g2_box.c", "u8g2_circle.c",
            "u8g2_intersection.c", "u8g2_bitmap.c", "u8x8_8x8.c")


@dataclass(frozen=True)
class Case:
    name: str
    page: str
    values: tuple[str, str, str]
    locale: str = "en"
    charging: bool = False
    low: bool = False
    labels: tuple[str, str, str] | None = None
    title: str | None = None
    counter: str | None = None

    def __post_init__(self):
        if self.page not in ("energy", "sd") or self.locale not in ("en", "ru"):
            raise ValueError("Only the isolated Energy/SD EN/RU fixture is supported")
        if len(self.values) != 3 or (self.labels is not None and len(self.labels) != 3):
            raise ValueError("Exactly three visual fields are required")


class Graphics(AbstractContextManager):
    """Owned host-only graphics process; all C/compiler products are temporary."""

    def __enter__(self):
        self.work = tempfile.TemporaryDirectory(prefix="panel-ui-only-")
        self.process = None
        try:
            directory = Path(self.work.name)
            fonts = (ROOT / "lib/u8g2/u8g2_fonts.c").read_text(encoding="latin1")
            declarations = []
            for name in FONT_NAMES:
                begin = fonts.index("const uint8_t " + name + "[")
                declaration = fonts[begin:fonts.index(";\n", begin) + 1]
                if not declaration.isascii():
                    raise ValueError("Do not recode non-ASCII font data")
                declarations.append(declaration)
            from PIL import Image
            icons = []
            for name, filename in (("sd_mounted", "SDcardMounted_11x8.png"),
                                   ("sd_failed", "SDcardFail_11x8.png")):
                with Image.open(ASSETS / filename) as raw:
                    bitmap = raw.convert("1")
                    data = [sum(1 << bit for bit in range(8)
                                if x * 8 + bit < 11 and bitmap.getpixel((x * 8 + bit, y)) == 0)
                            for y in range(8) for x in range(2)]
                icons.append("static const uint8_t " + name + "[]={" + ",".join(map(str, data)) + "};")
            source = (ROOT / "tools/tumoflip/fixtures/panel_ui/native_graphics.c").read_text()
            source = source.replace("/* FONT_DATA */", "\n".join(declarations))
            source = source.replace("/* ICON_DATA */", "\n".join(icons))
            path, executable = directory / "fixture.c", directory / "fixture"
            path.write_text(source)
            gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
            result = subprocess.run(
                ["cc", "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                 "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                 "-ffunction-sections", "-fdata-sections", gc, "-I", str(ROOT / "lib/u8g2"),
                 str(path), *(str(ROOT / "lib/u8g2" / p) for p in GRAPHICS),
                 "-o", str(executable)],
                capture_output=True, text=True,
            )
            if result.returncode:
                raise AssertionError(result.stderr)
            self.process = subprocess.Popen(
                [str(executable)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                stderr=subprocess.PIPE, text=True, encoding="utf-8",
                env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0" if sys.platform == "darwin" else "detect_leaks=1"},
            )
            return self
        except BaseException:
            self.__exit__(*sys.exc_info())
            raise

    def __exit__(self, exc_type, exc, tb):
        if self.process is not None:
            try:
                if self.process.poll() is None:
                    self.process.stdin.write("Q\n")
                    self.process.stdin.flush()
                _, error = self.process.communicate(timeout=10)
            except BaseException:
                self.process.kill()
                self.process.communicate()
                raise
            finally:
                self.work.cleanup()
            if self.process.returncode and exc_type is None:
                raise AssertionError(error)
        else:
            self.work.cleanup()
        return False

    def command(self, *items):
        line = "\t".join(map(str, items))
        if "\n" in line or "\r" in line or "\0" in line or len(line.encode("utf-8")) >= 4000:
            raise ValueError("Invalid graphics fixture command")
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        answer = self.process.stdout.readline()
        if not answer:
            raise AssertionError("Isolated graphics process stopped: " + self.process.stderr.read())
        return json.loads(answer)

    @functools.lru_cache(maxsize=4096)
    def measure(self, font, text):
        return self.command("M", font, text)


def labels(case):
    if case.labels is not None:
        return case.labels
    if case.locale == "ru":
        return ("Зарядка" if case.charging else "Заряд", "мА", "Ресурс") if case.page == "energy" else ("Своб.", "Всего", "Статус")
    return ("Chrg" if case.charging else "Charge", "mA", "Health") if case.page == "energy" else ("Free", "Total", "State")


def plain(text):
    return " ".join("".join(c if c.isprintable() else " " for c in text).split())


def visual_text(graphics, text, font, width, *, value=False, after=False):
    """Baseline snapshot of the current visual policy; improved by UI-only tests."""
    text = plain(text)
    if value and graphics.measure(font, text)["width"] > width:
        font = 2
    return text, font


def render_case(graphics, case, path, *, after):
    """Visual template only: immutable synthetic strings, no data sampling."""
    graphics.command("C")
    trace = []

    def text(role, raw, font, budget, x, y, box, *, value=False):
        displayed, selected = visual_text(graphics, raw, font, budget, value=value, after=after)
        metrics = graphics.measure(selected, displayed)
        actual_x = x(metrics["width"]) if callable(x) else x
        ink = graphics.command("T", selected, actual_x, y, displayed)["ink"]
        trace.append(dict(role=role, source=raw, text=displayed, font=selected, x=actual_x,
                          y=y, width=metrics["width"], missing=metrics["missing"], ink=ink, box=box))
        return displayed, selected

    title = case.title or (("Энергия" if case.page == "energy" else "SD-карта")
                           if case.locale == "ru" else ("Energy" if case.page == "energy" else "SD card"))
    counter = case.counter or ("4/5" if case.page == "energy" else "5/5")
    counter_width = graphics.measure(1, counter)["width"]
    text("title", title, 0, 126 - counter_width - 8, 2, 24, (2, 13, 126 - counter_width - 6, 26))
    text("counter", counter, 1, 44, lambda w: 126 - w, 24, (80, 13, 127, 26))
    for index, (label, value) in enumerate(zip(labels(case), case.values)):
        center = 21 + index * 43
        left = center - 21
        graphics.command("B", left, 29, 42, 34)
        text("value" + str(index), value, 0, 36, lambda w, c=center: c - w // 2, 42,
             (left + 3, 30, left + 39, 46), value=True)
        label_font = 1
        label_width = graphics.measure(label_font, label)["width"]
        icon_space = 13 if case.page == "sd" else 0
        label_x = center - (label_width + icon_space) // 2
        if icon_space:
            graphics.command("I", int(case.low and index == 2), label_x, 49)
        text("label" + str(index), label, label_font, 38 - icon_space, label_x + icon_space, 57,
             (left + 2, 47, left + 40, 61))
    graphics.command("W", str(Path(path).resolve()))
    return trace


def violations(trace):
    result = []
    for row in trace:
        left, top, right, bottom = row["box"]
        if row["missing"]:
            result.append((row["role"], "missing-glyph"))
        if row["x"] < left or row["x"] + row["width"] > right:
            result.append((row["role"], "horizontal-overflow"))
        if row["ink"] is not None:
            x0, y0, x1, y1 = row["ink"]
            if x0 < left or x1 > right or y0 < top or y1 > bottom:
                result.append((row["role"], "ink-overflow"))
    return result

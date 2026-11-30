"""Offline UI fixture review only. Never invokes firmware/services/packaging."""
import argparse
from dataclasses import asdict, replace
import hashlib
import io
import json
from pathlib import Path
import sys
import types
import unittest

ROOT = Path(__file__).resolve().parents[2]
TEMPLATE = ROOT / "tools/tumoflip/panel_ui_fixtures.py"
BASELINE_RENDERER_SHA256 = "e92e47883cca3fe86c56d98f21a25eed0a1be3235d7c6f7d9a01826a0fb6a877"


def cases():
    from tools.tumoflip.panel_ui_fixtures import Case
    base = (
        Case("energy-normal", "energy", ("72%", "-34", "93%")),
        Case("energy-charging", "energy", ("72%", "+150", "93%"), charging=True),
        Case("energy-min", "energy", ("0%", "-32767", "100%")),
        Case("energy-max", "energy", ("100%", "+32767", "100%")),
        Case("energy-zero", "energy", ("0%", "+0", "0%")),
        Case("energy-unknown", "energy", ("?", "?", "?")),
        Case("energy-wide", "energy", ("18446744073709551615", "?", "93%")),
        Case("sd-normal", "sd", ("24.0G", "32.0G", "OK")),
        Case("sd-low", "sd", ("320M", "32.0G", "Low"), low=True),
        Case("sd-full", "sd", ("0M", "32.0G", "Low"), low=True),
        Case("sd-mib", "sd", ("500M", "1000M", "OK")),
        Case("sd-max", "sd", ("4095.9T", "4095.9T", "OK")),
        Case("sd-off", "sd", ("?", "?", "Off")),
        Case("sd-unknown", "sd", ("?", "?", "?")),
    )
    result = []
    for locale in ("en", "ru"):
        for case in base:
            values = tuple({"Low": "Мало", "Off": "Нет"}.get(v, v) if locale == "ru" else v
                           for v in case.values)
            result.append(replace(case, name=locale + "-" + case.name, locale=locale, values=values))
    result.extend((
        Case("en-long", "sd", ("24.0G", "32.0G", "OK"), counter="100/100",
             title="Extremely long storage information",
             labels=("Available storage capacity", "Total available capacity", "Filesystem state")),
        Case("ru-long", "sd", ("24.0G", "32.0G", "OK"), locale="ru", counter="100/100",
             title="Подробная информация о карте памяти",
             labels=("Свободное место на карте", "Полная ёмкость карты", "Состояние файловой системы")),
        Case("ru-yo", "sd", ("24.0G", "32.0G", "Всё"), locale="ru", title="Ёмкость SD"),
        Case("en-counter", "energy", ("?", "?", "?"), counter="1234567890123/9876543210987"),
    ))
    return tuple(result)


def executable_lines(code):
    lines = {line for _, _, line in code.co_lines() if line is not None and line > 0}
    for value in code.co_consts:
        if isinstance(value, types.CodeType):
            lines.update(executable_lines(value))
    return lines


def test_review():
    observed = set()
    previous = sys.gettrace()

    def collect(frame, event, arg):
        if frame.f_code.co_filename != str(TEMPLATE):
            return None
        if event == "line":
            observed.add(frame.f_lineno)
        return collect

    stream = io.StringIO()
    try:
        sys.settrace(collect)
        suite = unittest.defaultTestLoader.loadTestsFromName("tools.tumoflip.test_panel_ui_fixtures")
        result = unittest.TextTestRunner(stream=stream, verbosity=2).run(suite)
    finally:
        sys.settrace(previous)
    executable = executable_lines(compile(TEMPLATE.read_text(), str(TEMPLATE), "exec"))
    covered = observed & executable
    return result, stream.getvalue(), {
        "scope": "CPython executable-line tracing of the isolated Python visual template only",
        "covered": len(covered), "executable": len(executable),
        "percent": round(100 * len(covered) / len(executable), 2),
        "missed_lines": sorted(executable - covered),
    }


def board(directory, filename, rows):
    from PIL import Image, ImageDraw
    width = max(len(row) for row in rows) * 536
    picture = Image.new("RGB", (width, len(rows) * 294), "#e8e8e8")
    captions = ImageDraw.Draw(picture)
    for row, entries in enumerate(rows):
        for col, (name, caption) in enumerate(entries):
            x, y = col * 536 + 12, row * 294 + 26
            with Image.open(directory / (name + ".pgm")) as frame:
                picture.paste(frame.convert("RGB").resize((512, 256), Image.Resampling.NEAREST), (x, y))
            captions.text((x, y - 18), caption, fill="black")
    picture.save(directory / filename)


def review(output):
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    result, log, coverage = test_review()
    (output / "tests.log").write_text(log)
    (output / "coverage.json").write_text(json.dumps(coverage, indent=2) + "\n")
    if not result.wasSuccessful() or coverage["percent"] < 80:
        print(log)
        print(json.dumps(coverage))
        return 1
    from tools.tumoflip.panel_ui_fixtures import Case, FONT_NAMES, GRAPHICS, Graphics, render_case, violations
    from PIL import Image
    frames, errors = [], []
    with Graphics() as graphics:
        for case in cases():
            for after in (False, True):
                name = case.name + ("-after" if after else "-before")
                path = output / (name + ".pgm")
                trace = render_case(graphics, case, path, after=after)
                problems = violations(trace)
                if after and problems:
                    errors.append({"frame": name, "violations": problems})
                with Image.open(path) as raw:
                    if set(raw.getdata()) - {0, 255}:
                        errors.append({"frame": name, "error": "not monochrome"})
                    raw.resize((512, 256), Image.Resampling.NEAREST).save(path.with_suffix(".png"))
                frames.append({"name": name, "case": asdict(case), "after": after,
                               "trace": trace, "violations": problems,
                               "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        # Additional literal translation negative control, not a released RU screen.
        ru = Case("ru-naive-energy", "energy", ("72%", "-34", "93%"), locale="ru",
                  labels=("Заряд", "мА", "Здоровье"))
        render_case(graphics, ru, output / "ru-naive-energy.pgm", after=False)
        ru_sd = Case("ru-naive-sd", "sd", ("320M", "32.0G", "Мало"), locale="ru",
                     labels=("Свободно", "Ёмкость", "Статус"), low=True)
        render_case(graphics, ru_sd, output / "ru-naive-sd.pgm", after=False)
    board(output, "localization-comparison.png", (
        (("en-energy-normal-before", "EN / original"),
         ("ru-naive-energy", "RU + stock fonts / negative control"),
         ("ru-energy-normal-after", "RU / fixture-only proposal")),
        (("en-sd-low-before", "EN / original"),
         ("ru-naive-sd", "RU + stock fonts / negative control"),
         ("ru-sd-low-after", "RU / fixture-only proposal")),
    ))
    board(output, "overflow-comparison.png", (
        (("en-long-before", "Long captions / baseline stress"),
         ("en-long-after", "Long captions / fixture correction")),
        (("en-energy-wide-before", "Oversized value / baseline stress"),
         ("en-energy-wide-after", "Oversized value / explicit unknown")),
        (("en-energy-unknown-after", "Unknown / kept visible"),
         ("en-energy-zero-after", "Real zero / not confused with unknown")),
    ))
    actual = ROOT / "applications/services/desktop/views/desktop_view_panel.c"
    renderer_sha256 = hashlib.sha256(actual.read_bytes()).hexdigest()
    report = {
        "scope": "isolated synthetic UI fixtures; no services, firmware build, packaging or device",
        "tests": result.testsRun, "tests_ok": result.wasSuccessful(), "template_coverage": coverage,
        "case_count": len(cases()), "frame_count": len(frames) + 2,
        "corrected_frames_ok": not errors, "errors": errors,
        "fonts": FONT_NAMES, "graphics_library_units": GRAPHICS,
        "production_renderer_sha256": renderer_sha256,
        "baseline_renderer_sha256": BASELINE_RENDERER_SHA256,
        "current_renderer_matches_baseline": renderer_sha256 == BASELINE_RENDERER_SHA256,
        "production_renderer_modified": False,
        "ru_fonts_fixture_only": True, "firmware_and_candidate_updated": False,
        "frames": frames,
    }
    (output / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    print(json.dumps({key: report[key] for key in (
        "tests", "tests_ok", "case_count", "frame_count", "corrected_frames_ok", "template_coverage")}))
    return 0 if not errors else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    raise SystemExit(review(parser.parse_args().output))

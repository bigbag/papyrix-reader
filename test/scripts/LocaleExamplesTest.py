#!/usr/bin/env python3
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
KEY_MAP = ROOT / "lib/I18n/src/I18n.cpp"
LOCALE_DIR = ROOT / "docs/examples/locale"
BUFFER_SIZE = 4864
UI_FONT = ROOT / "lib/EpdFont/src/builtinFonts/ui_12.h"


def ui_advances(name: str = "ui_12") -> dict[str, int]:
    font = UI_FONT.with_name(name + ".h").read_text(encoding="utf-8")
    glyphs = font.split(name + "Glyphs[] = {", 1)[1].split("};", 1)[0]
    intervals = font.split(name + "Intervals[] = {", 1)[1].split("};", 1)[0]
    widths = [int(width) for width in re.findall(r"\{\s*\d+,\s*\d+,\s*(\d+),", glyphs)]
    advances = {}
    for interval in re.findall(r"\{([^}]+)\}", intervals):
        first, last, offset = (int(value, 16) for value in interval.split(","))
        for code in range(first, last + 1):
            advances[chr(code)] = widths[offset + code - first]
    return advances


def i18n_keys() -> set[str]:
    return set(re.findall(r'\{"([A-Z0-9_]+)", StrId::STR_', KEY_MAP.read_text(encoding="utf-8")))


def locale_data(path: Path) -> tuple[set[str], int, dict[str, str]]:
    keys = set()
    values = {}
    used = 0
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith(("#", ";")) or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip(" \t\r\n\v\f")
        value = value.strip(" \t\r\n\v\f")
        if not key.startswith("_"):
            keys.add(key)
            values[key] = value
            used += len(value.encode("utf-8")) + 1
    return keys, used, values


def main() -> int:
    expected = i18n_keys()
    failed = False
    advances = ui_advances()
    bold = ui_advances("ui_bold_12")
    for locale in sorted(LOCALE_DIR.glob("*.txt")):
        actual, used, values = locale_data(locale)
        missing = sorted(
            key for key in expected - actual
            if locale.name == "en.txt" or not (
                key.startswith(("GO_", "LIGHTS_OUT", "SOKOBAN"))
                or key in {"GAME_MOVES", "HOLD_CONFIRM_MENU", "SAVE_EXIT", "UNDO", "NEXT"}
            )
        )
        unexpected = sorted(actual - expected)
        capacity_exceeded = used > BUFFER_SIZE
        orientation_ambiguous = (
            "LANDSCAPE_CW" in values
            and "LANDSCAPE_CCW" in values
            and values["LANDSCAPE_CW"] == values["LANDSCAPE_CCW"]
        )
        visibility_too_wide = any(
            any(char not in advances for char in values.get(key, ""))
            or sum(advances.get(char, 0) for char in values.get(key, "")) + 12 > 88
            for key in ("SHOW_PASSWORD", "HIDE_PASSWORD")
        )
        notices = ("BOOKMARK_ADDED", "BOOKMARK_EXISTS", "BOOKMARKS_FULL", "BOOKMARKS_UNAVAILABLE", "BOOKMARKS_UNSAVED")
        too_wide = [key for key in notices if any(
            sum(font.get(char, 480) for char in values.get(key, "")) + 40 > 480 for font in (advances, bold)
        )]
        if sum(advances.get(char, 480) for char in values.get("FOLDER_READ_ERROR", "")) + 40 > 480:
            too_wide.append("FOLDER_READ_ERROR")
        title = values.get("PARTIAL_LIST", "") + " (8888888/8888888)"
        if len(title.encode("utf-8")) >= 48 or sum(bold.get(char, 480) for char in title) + 32 > 480:
            too_wide.append("PARTIAL_LIST")
        if missing or unexpected or capacity_exceeded or orientation_ambiguous or visibility_too_wide or too_wide:
            failed = True
            print(f"FAIL: {locale.relative_to(ROOT)}")
            if missing:
                print(f"  missing: {', '.join(missing)}")
            if unexpected:
                print(f"  unexpected: {', '.join(unexpected)}")
            if capacity_exceeded:
                print(f"  override bytes: {used}/{BUFFER_SIZE}")
            if orientation_ambiguous:
                print("  LANDSCAPE_CW and LANDSCAPE_CCW must have distinct labels")
            if visibility_too_wide:
                print("  password visibility label does not fit the 480px keyboard")
            if too_wide:
                print(f"  message does not fit the 480px screen: {', '.join(too_wide)}")
        else:
            print(f"PASS: {locale.relative_to(ROOT)} ({len(actual)} keys, {used}/{BUFFER_SIZE} bytes)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

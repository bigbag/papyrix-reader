#!/usr/bin/env python3
"""Build firmware UI scenes and export the documentation screenshots."""

import argparse
import csv
import html
import os
import re
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "tools/screens"
BUILD = SOURCE / "build"
PROFILES = {"x4": (480, 800), "x3": (528, 792), "touch": (480, 800)}


def decode_pgm(data):
    """Read the binary grayscale format produced by the capture tool."""
    try:
        magic, size, maximum, pixels = data.split(b"\n", 3)
        width, height = map(int, size.split())
    except (ValueError, TypeError) as error:
        raise ValueError("Invalid PGM header") from error
    if magic != b"P5" or maximum != b"255" or width <= 0 or height <= 0:
        raise ValueError("Invalid PGM format or dimensions")
    if len(pixels) != width * height:
        raise ValueError("Incomplete PGM pixels or trailing data")
    return width, height, pixels


def encode_png(width, height, pixels):
    """Encode grayscale pixels without timestamps or optional metadata."""
    if width <= 0 or height <= 0 or len(pixels) != width * height:
        raise ValueError("Invalid PNG dimensions or pixel count")

    def chunk(kind, payload):
        body = kind + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body))

    rows = b"".join(b"\0" + pixels[start:start + width] for start in range(0, len(pixels), width))
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9))
            + chunk(b"IEND", b""))


def read_catalog(path):
    """Read scene names and reject duplicate or unsafe output paths."""
    with path.open(newline="", encoding="utf-8") as source:
        scenes = list(csv.reader(source, delimiter="\t"))
    seen = set()
    for row in scenes:
        if len(row) != 4 or not all(row) or not re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", row[0]):
            raise ValueError(f"Invalid scene in {path}: {row}")
        if row[0] in seen:
            raise ValueError(f"Duplicate scene in {path}: {row[0]}")
        seen.add(row[0])
    if not scenes:
        raise ValueError(f"No scenes in {path}")
    return scenes


def select_screens(images):
    """Keep the main screen and touch variants with different pixels."""
    selected = {}
    for (profile, identifier), content in images.items():
        if profile == "x3":
            continue
        if profile == "touch" and content == images[("x4", identifier)]:
            continue
        selected[(profile, identifier)] = content
    return selected


def gallery(scenes, touch_variants):
    sections = ["""# UI Screens

These screenshots use the firmware View code, GfxRenderer, built-in fonts, and English text.
They use fixed sample data. They are not device photographs.

[User guide](user_guide.md) · [Project overview](../README.md)

## Generate the screens

```sh
make screens
python3 tools/screens/generate.py --check
python3 tools/screens/test_screens.py
```

The generator needs Linux, CMake, a C++17 compiler, and Python 3.8 or later.
It does not need a device or PlatformIO packages.
If QRCode is not installed in the firmware dependencies, the first configuration downloads its pinned release.
That download requires network access.
The first command builds the host capture tool and updates this page and its PNG files.
The second command renders them again and fails if the saved output differs.

Scene data lives in `tools/screens/ReaderScenes.cpp` and `tools/screens/SettingsScenes.cpp`.
Add a scene there when a View gains a new visible state, then run `make screens`.
Commit the scene change and its pictures together.
Both commands reject unexpected PNG files. Remove obsolete pictures after you remove or rename a scene.

The View components section also shows views that the current reader does not call.
The main book-page screenshot uses the current reader status bar and viewport margins.

## Layout profiles

The gallery shows each screen once. A touch example appears beside it only when the rendered pixels differ.
The main examples use the 480 by 800 button layout. Touch examples include their actual controls and reader edge markers.

The generator also checks the native 528 by 792 X3 layout. It does not save another copy of each screen for X3.
Redundant copies of registered scenes are removed when the gallery is generated.
Unknown files are not removed.

The captures do not test e-ink refresh, ghosting, physical buttons, or network services.
"""]
    groups = {}
    for scene in scenes:
        groups.setdefault(scene[2], []).append(scene)
    for group, entries in groups.items():
        sections.append(f"\n## {group}\n")
        for identifier, title, _, view in entries:
            sections.append(f'\n### {title}\n\n'
                            f'<img src="images/screens/x4/{identifier}.png" '
                            f'alt="{html.escape(title, quote=True)}" width="240">\n')
            if identifier in touch_variants:
                sections.append(f'\nTouch:\n\n<img src="images/screens/touch/{identifier}.png" '
                                f'alt="{html.escape(title, quote=True)} with touch controls" width="240">\n')
            sections.append(f'\n`{view}`\n')
    return "".join(sections)


def check_image_links(page):
    """Check local image references on a documentation page."""
    text = page.read_text(encoding="utf-8")
    paths = re.findall(r'<img\b[^>]*\bsrc="([^"]+)"', text)
    paths += re.findall(r"!?\[[^\]]*\]\(([^)]+\.png)\)", text)
    for path in paths:
        if "://" not in path and not (page.parent / path).is_file():
            raise ValueError(f"Missing image in {page}: {path}")


def check_extra_images(directory, expected):
    """Report obsolete images without deleting files supplied by the user."""
    extra = sorted(set(directory.glob("*/*.png")) - expected.keys())
    if extra:
        raise ValueError("Unexpected screenshots; remove obsolete files:\n"
                         + "\n".join(str(path) for path in extra))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Compare new captures with the saved PNGs and gallery")
    args = parser.parse_args()
    subprocess.run(["cmake", "-S", str(SOURCE), "-B", str(BUILD),
                    "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"], check=True)
    subprocess.run(["cmake", "--build", str(BUILD), "--parallel", str(min(6, os.cpu_count() or 1))], check=True)
    images = {}
    scenes = None
    with tempfile.TemporaryDirectory(prefix="papyrix-screens-") as folder:
        temporary = Path(folder)
        for profile, dimensions in PROFILES.items():
            output = temporary / profile
            output.mkdir()
            subprocess.run([str(BUILD / "papyrix-screens"), str(output), profile], check=True)
            catalog = read_catalog(output / "catalog.tsv")
            if scenes is not None and catalog != scenes:
                raise ValueError(f"Scene catalog differs for {profile}")
            scenes = catalog
            for identifier, _, _, _ in scenes:
                width, height, pixels = decode_pgm((output / f"{identifier}.pgm").read_bytes())
                if (width, height) != dimensions:
                    raise ValueError(f"Wrong native size for {profile}/{identifier}: {width}x{height}")
                if min(pixels) == max(pixels):
                    raise ValueError(f"Blank screenshot: {profile}/{identifier}")
                images[(profile, identifier)] = encode_png(width, height, pixels)

    selected = select_screens(images)
    image_root = ROOT / "docs/images/screens"
    managed = {image_root / profile / f"{identifier}.png": content
               for (profile, identifier), content in images.items()}
    expected = {image_root / profile / f"{identifier}.png": content
                for (profile, identifier), content in selected.items()}
    touch_variants = {identifier for profile, identifier in selected if profile == "touch"}
    expected[ROOT / "docs/screens.md"] = gallery(scenes, touch_variants).encode("utf-8")

    check_extra_images(image_root, managed)
    redundant = [path for path in managed if path not in expected and path.is_file()]
    changed = [path for path, content in expected.items() if not path.is_file() or path.read_bytes() != content]
    if args.check and (changed or redundant):
        raise ValueError("Stale screenshots or gallery:\n"
                         + "\n".join(str(path.relative_to(ROOT)) for path in changed + redundant))
    if not args.check:
        for path in changed:
            path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as target:
                temporary_path = Path(target.name)
                try:
                    target.write(expected[path])
                    target.close()
                    temporary_path.replace(path)
                finally:
                    temporary_path.unlink(missing_ok=True)
        for path in redundant:
            path.unlink()
    for page in (ROOT / "README.md", ROOT / "docs/screens.md", ROOT / "docs/user_guide.md"):
        check_image_links(page)
    action = "Verified" if args.check else "Generated"
    print(f"{action} {len(scenes)} scenes, {len(selected)} distinct screenshots; "
          f"{len(PROFILES)} native profiles checked, {len(changed)} files changed, {len(redundant)} redundant files.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error

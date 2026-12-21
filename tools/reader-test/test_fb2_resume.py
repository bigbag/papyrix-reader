#!/usr/bin/env python3
"""Compare FB2 page text after a batch boundary with an uninterrupted parse."""

import re
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

READER = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parent / "build/reader-test"


def pages(cache):
    result = subprocess.run([READER, "--cache-dump", cache], check=True, capture_output=True, text=True)
    parts = re.split(r"^    --- Page (\d+) ---\n", result.stdout, flags=re.M)
    return [(int(parts[i]), parts[i + 1]) for i in range(1, len(parts), 2)]


def main():
    with tempfile.TemporaryDirectory(prefix="fb2-resume-") as temporary:
        root = Path(temporary)
        book = root / "sections.fb2"
        paragraphs = "".join(
            f"<p>Section {i}. " + "A fresh scratch allocation must not erase the previous page. " * 6 + "</p>"
            for i in range(20)
        )
        book.write_text(
            '<?xml version="1.0" encoding="UTF-8"?><FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0">'
            "<description><title-info><genre>sf</genre><author><first-name>Test</first-name>"
            "<last-name>Writer</last-name></author><book-title>Resume</book-title><lang>en</lang>"
            "</title-info></description><body><section><title><p>Scratch</p></title>"
            + paragraphs
            + "</section><section><title><p>Next Chapter</p></title><p>Last paragraph.</p></section>"
            "</body></FictionBook>"
        )
        archive = root / "sections.FB2.ZIP"
        with ZipFile(archive, "w", compression=ZIP_DEFLATED) as zipped:
            zipped.write(book, "nested/sections.Fb2")
        for name, batch in (("batched", "5"), ("single", "0")):
            subprocess.run([READER, "--batch", batch, book, root / name], check=True, capture_output=True)
        batched, single = pages(root / "batched"), pages(root / "single")
        assert batched == single, "FB2 pages differ after resume"
        text = "".join(page for _, page in batched)
        assert "Section 0." in text and "Section 19." in text and "Last paragraph." in text
        for _ in range(2):
            result = subprocess.run([READER, "--batch", "5", archive, root / "zipped"], check=True,
                                    capture_output=True, text=True)
            assert 'FB2: "Resume" by Test Writer (2 sections, 2 TOC entries)' in result.stdout
            assert pages(root / "zipped") == single, "Archived FB2 differs after resume or reopening"
        damaged = root / "truncated.fb2.zip"
        incomplete = bytearray(archive.read_bytes())
        directory = incomplete.rindex(b"PK\x01\x02")
        incomplete[directory + 20 : directory + 24] = (1).to_bytes(4, "little")
        damaged.write_bytes(incomplete)
        result = subprocess.run([READER, damaged, root / "failed"], capture_output=True)
        assert result.returncode != 0 and not any((root / "failed").rglob("*.fb2*")), "Keep no truncated FB2 copy"
        print(f"FB2 batch resume: {len(batched)} pages match")


if __name__ == "__main__":
    main()

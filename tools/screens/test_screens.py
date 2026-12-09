#!/usr/bin/env python3
"""Test screenshot pixels, output validation, and documentation links."""

import binascii
import struct
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

import generate


class ScreenExportTest(unittest.TestCase):
    def test_pgm_preserves_whitespace_pixel_values(self):
        pixels = bytes((10, 32, 0, 255, 85, 170))
        self.assertEqual((3, 2, pixels), generate.decode_pgm(b"P5\n3 2\n255\n" + pixels))

    def test_pgm_rejects_invalid_or_incomplete_images(self):
        for data in (b"", b"P2\n1 1\n255\n\0", b"P5\n0 1\n255\n", b"P5\n1 1\n15\n\0",
                     b"P5\n2 1\n255\n\0", b"P5\n1 1\n255\n\0\0"):
            with self.subTest(data=data), self.assertRaises(ValueError):
                generate.decode_pgm(data)

    def test_png_preserves_asymmetric_grayscale_pixels(self):
        pixels = bytes((0, 85, 255, 170, 255, 0))
        encoded = generate.encode_png(3, 2, pixels)
        self.assertEqual(b"\x89PNG\r\n\x1a\n", encoded[:8])
        offset = 8
        image_data = bytearray()
        chunks = []
        while offset < len(encoded):
            length = struct.unpack_from(">I", encoded, offset)[0]
            kind = encoded[offset + 4:offset + 8]
            payload = encoded[offset + 8:offset + 8 + length]
            crc = struct.unpack_from(">I", encoded, offset + 8 + length)[0]
            self.assertEqual(binascii.crc32(kind + payload), crc)
            chunks.append(kind)
            if kind == b"IHDR":
                self.assertEqual((3, 2, 8, 0, 0, 0, 0), struct.unpack(">IIBBBBB", payload))
            elif kind == b"IDAT":
                image_data.extend(payload)
            offset += length + 12
        self.assertEqual([b"IHDR", b"IDAT", b"IEND"], chunks)
        self.assertEqual(b"\0" + pixels[:3] + b"\0" + pixels[3:], zlib.decompress(image_data))
        self.assertEqual(encoded, generate.encode_png(3, 2, pixels))

    def test_equal_touch_screens_share_the_main_image(self):
        pixels = generate.encode_png(2, 1, b"\0\xff")
        images = {("x4", "home"): pixels, ("touch", "home"): pixels,
                  ("x3", "home"): generate.encode_png(3, 1, b"\0\xff\xff")}
        self.assertEqual({("x4", "home"): pixels}, generate.select_screens(images))

    def test_touch_markers_keep_a_separate_reading_image(self):
        main = generate.encode_png(2, 2, b"\xff\xff\xff\xff")
        touch = generate.encode_png(2, 2, b"\0\xff\xff\0")
        images = {("x4", "reader"): main, ("touch", "reader"): touch}
        self.assertEqual(images, generate.select_screens(images))

    def test_catalog_rejects_duplicate_and_unsafe_output_names(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "catalog.tsv"
            for data in ("home\tHome\tHome\tHomeView\nhome\tOther\tHome\tHomeView\n",
                         "../escape\tHome\tHome\tHomeView\n", "home\tHome\n", ""):
                path.write_text(data)
                with self.subTest(data=data), self.assertRaises(ValueError):
                    generate.read_catalog(path)

    def test_missing_screenshot_fails_gallery_validation(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "docs").mkdir()
            page = root / "docs/screens.md"
            page.write_text('<img src="images/screens/x4/home.png" alt="Home">\n')
            with self.assertRaisesRegex(ValueError, "home.png"):
                generate.check_image_links(page)
            image = root / "docs/images/screens/x4/home.png"
            image.parent.mkdir(parents=True)
            image.write_bytes(generate.encode_png(1, 1, b"\0"))
            generate.check_image_links(page)

    def test_obsolete_screenshots_are_reported_without_deleting_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "x4").mkdir()
            current = root / "x4/home.png"
            obsolete = root / "x4/removed-scene.png"
            current.write_bytes(b"current")
            obsolete.write_bytes(b"keep until explicitly removed")
            with self.assertRaisesRegex(ValueError, "removed-scene.png"):
                generate.check_extra_images(root, {current: b"current"})
            self.assertEqual(b"keep until explicitly removed", obsolete.read_bytes())
            generate.check_extra_images(root, {current: b"current", obsolete: obsolete.read_bytes()})


class ScreenCaptureTest(unittest.TestCase):
    def test_native_orientation_and_real_glyph_grayscale(self):
        subprocess.run([str(generate.BUILD / "papyrix-screens"), "--self-test"], check=True)

    def test_invalid_profile_and_output_failure_return_errors(self):
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "blocked"
            output.write_text("Keep this file.")
            for profile, destination in (("invalid", Path(folder) / "unused"), ("x4", output)):
                with self.subTest(profile=profile):
                    result = subprocess.run(
                        [str(generate.BUILD / "papyrix-screens"), str(destination), profile],
                        capture_output=True, text=True)
                    self.assertNotEqual(0, result.returncode)
                    self.assertTrue(result.stderr.strip())
            self.assertEqual("Keep this file.", output.read_text())


if __name__ == "__main__":
    unittest.main()

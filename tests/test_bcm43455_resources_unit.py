#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from prepare_bcm43455_resources import convert_nvram, prepare, validate_layout


NVRAM = b"boardtype=0x6e4\ndevid=0x43ab\nsromrev=11\n"


class ResourcesTests(unittest.TestCase):
    def test_comments_crlf_and_padding(self):
        result = convert_nvram(b"# notice\r\n" + NVRAM.replace(b"\n", b"\r\n") +
                               b" # comment\r\n key = value # suffix\r\n")
        self.assertEqual(len(result) % 64, 0)
        self.assertIn(b"key=value\0", result)
        self.assertNotIn(b"#", result)
        end = result.index(b"\0\0")
        self.assertEqual(result[end:], bytes(len(result) - end))

    def test_invalid_lines_and_duplicates(self):
        for extra in (b"missing-equals\n", b"key=\n", b"=value\n",
                      b"bad key=value\n", b"devid=0x43ab\n", b"x=\xff\n",
                      b"x=\0\n"):
            with self.subTest(extra=extra), self.assertRaises(ValueError):
                convert_nvram(NVRAM + extra)

    def test_wrong_board(self):
        with self.assertRaises(ValueError):
            convert_nvram(NVRAM.replace(b"0x6e4", b"0x6e5"))

    def test_overlap_and_reset_vector(self):
        nvram = convert_nvram(NVRAM)
        with self.assertRaises(ValueError):
            validate_layout(bytes(4), nvram, b"clm")
        with self.assertRaises(ValueError):
            validate_layout(b"\xff" * 4, nvram, b"clm")
        with self.assertRaises(ValueError):
            validate_layout(b"a" * (800 * 1024), nvram, b"clm")
        with self.assertRaises(ValueError):
            validate_layout(b"abcd", nvram, b"")
        validate_layout(b"abcd" + b"x" * 101, nvram, b"clm")

    def test_preserves_inputs_and_manifest(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            fw, nv, clm, license = [root / name for name in
                                     ("fw", "nv", "clm", "license")]
            fw.write_bytes(b"abcd" + bytes(19))
            nv.write_bytes(b"# input notice\n" + NVRAM)
            clm.write_bytes(b"clm")
            license.write_bytes(b"Firmware license notice\n")
            out = root / "output"
            manifest = prepare(fw, nv, clm, license, out)
            self.assertEqual(manifest["firmware"]["size"], 23)
            self.assertEqual((out / "firmware.bin").read_bytes(),
                             fw.read_bytes())
            self.assertEqual((out / "nvram.txt").read_bytes(), nv.read_bytes())
            self.assertEqual((out / "firmware-license.txt").read_bytes(),
                             license.read_bytes())
            self.assertEqual(json.loads((out / "manifest.json").read_text()),
                             manifest)
            self.assertIn("g_raspi4b_wifi_resources",
                          (out / "resources.c").read_text())


if __name__ == "__main__":
    unittest.main()

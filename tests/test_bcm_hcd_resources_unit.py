#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

import hashlib
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location(
    "bcm_resources", ROOT / "scripts/prepare_bcm_hcd_resources.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
LICENSE = (b"BCM firmware version 2.16\n"
           b"The BlueZ project has permission from Broadcom Corporation.\n"
           b"Cypress Wireless Connectivity license applies.\n")


class ResourceTests(unittest.TestCase):
    def files(self, directory: Path, name="BCM4345C0.hcd",
              hcd=b"\x01\xfc\x00\x2e\xfc\x00"):
        source = directory / name
        source.write_bytes(hcd)
        license_path = directory / "license.txt"
        license_path.write_bytes(LICENSE)
        return source, license_path

    def test_valid_c0_and_c5(self):
        for name, constant, subversion in (
                ("BCM4345C0.hcd", "HCI_BCM_MODEL_4345C0", "0x6119"),
                ("BCM4345C5.hcd", "HCI_BCM_MODEL_4345C5", "0x6606")):
            with tempfile.TemporaryDirectory() as temp:
                base = Path(temp)
                hcd, license_path = self.files(base, name)
                output = base / "out"
                manifest = MODULE.prepare(hcd, license_path, output)
                self.assertEqual(manifest["model"], Path(name).stem)
                self.assertEqual(manifest["commands"], 2)
                self.assertEqual(manifest["subversion"], subversion)
                self.assertEqual((output / "hcd.bin").read_bytes(),
                                 hcd.read_bytes())
                self.assertEqual((output / "firmware-license.txt").read_bytes(),
                                 LICENSE)
                source = (output / "resources.c").read_text()
                self.assertIn(constant, source)
                self.assertIn(subversion, source)
                saved = json.loads((output / "manifest.json").read_text())
                self.assertEqual(saved["hcd"]["sha256"],
                                 hashlib.sha256(hcd.read_bytes()).hexdigest())

    def test_bad_name(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            hcd, license_path = self.files(base, "other.hcd")
            with self.assertRaisesRegex(ValueError, "filename"):
                MODULE.prepare(hcd, license_path, base / "out")
            self.assertFalse((base / "out").exists())

    def test_bad_hcd(self):
        for hcd in (b"", b"\x01", b"\x01\xfc\x02\x00",
                    (b"\x01\xfc\x00" * 4097)):
            with tempfile.TemporaryDirectory() as temp:
                base = Path(temp)
                source, license_path = self.files(base, hcd=hcd)
                with self.assertRaises(ValueError):
                    MODULE.prepare(source, license_path, base / "out")
                self.assertFalse((base / "out").exists())

    def test_license_required_notice(self):
        for text in (b"", b"Broadcom only", b"\xff"):
            with tempfile.TemporaryDirectory() as temp:
                base = Path(temp)
                hcd, _ = self.files(base)
                license_path = base / "bad-license"
                license_path.write_bytes(text)
                with self.assertRaises(ValueError):
                    MODULE.prepare(hcd, license_path, base / "out")
                self.assertFalse((base / "out").exists())


if __name__ == "__main__":
    unittest.main()

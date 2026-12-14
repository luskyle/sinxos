import os
from pathlib import Path
import stat
import struct
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "scripts/create_rpi4b_sd_image.py"
MIB = 1024 * 1024


class ImageCliTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.boot = self.root / "boot"
        self.boot.mkdir()
        (self.boot / "config.txt").write_bytes(b"arm_64bit=1\n")
        (self.boot / ".hidden").write_bytes(b"hidden content\n")
        (self.boot / "overlays").mkdir()
        (self.boot / "overlays" / "test file.dtbo").write_bytes(b"fixture\x00")
        (self.boot / "empty").mkdir()
        self.image = self.root / "card.img"

    def create(self, *args):
        return subprocess.run(
            [sys.executable, str(CLI), "--boot-dir", str(self.boot),
             "--output", str(self.image), "--size", "128MiB", *args],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    def inspect_image(self, boot_mib):
        with self.image.open("rb") as stream:
            mbr = stream.read(512)
            self.assertEqual(mbr[510:], b"\x55\xaa")
            self.assertEqual((mbr[446], mbr[450], mbr[466]), (0x80, 0x0C, 0x0C))
            first = struct.unpack_from("<II", mbr, 454)
            second = struct.unpack_from("<II", mbr, 470)
            self.assertEqual(first, (2048, boot_mib * 2048))
            self.assertEqual(second, (2048 + first[1], 128 * 2048 - 2048 - first[1]))
            for start, count, label in ((first[0], first[1], b"SINXOS     "),
                                        (second[0], second[1], b"SINXOSDATA ")):
                stream.seek(start * 512)
                bpb = stream.read(512)
                self.assertEqual(struct.unpack_from("<I", bpb, 28)[0], start)
                self.assertEqual(bpb[71:82], label)
                self.assertEqual(bpb[82:90], b"FAT32   ")
                partition = self.root / ("part-%d" % start)
                stream.seek(start * 512)
                with partition.open("wb") as target:
                    remaining = count * 512
                    while remaining:
                        chunk = stream.read(min(1024 * 1024, remaining))
                        self.assertTrue(chunk)
                        target.write(chunk)
                        remaining -= len(chunk)
                subprocess.run(["fsck.fat", "-n", str(partition)], check=True,
                               stdout=subprocess.DEVNULL)
            return first

    def test_auto_layout_and_boot_contents(self):
        result = self.create()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(stat.S_IMODE(self.image.stat().st_mode), 0o600)
        first = self.inspect_image(48)
        volume = str(self.image) + "@@" + str(first[0] * 512)
        for name, expected in (("config.txt", b"arm_64bit=1\n"),
                               (".hidden", b"hidden content\n"),
                               ("overlays/test file.dtbo", b"fixture\x00")):
            content = subprocess.check_output(["mtype", "-i", volume, "::/" + name])
            self.assertEqual(content, expected)
        subprocess.run(["mdir", "-i", volume, "::/empty"], check=True,
                       stdout=subprocess.DEVNULL)

    def test_explicit_boot_size(self):
        result = self.create("--boot-size", "50MB", "--size", "160MiB")
        self.assertEqual(result.returncode, 0, result.stderr)
        with self.image.open("rb") as stream:
            mbr = stream.read(512)
        self.assertEqual(struct.unpack_from("<II", mbr, 454), (2048, 48 * 2048))
        self.assertEqual(struct.unpack_from("<II", mbr, 470),
                         (49 * 2048, 111 * 2048))

    def test_auto_layout_grows_with_boot_files(self):
        with (self.boot / "kernel.img").open("wb") as stream:
            stream.truncate(20 * MIB)
        result = self.create("--size", "160MiB")
        self.assertEqual(result.returncode, 0, result.stderr)
        with self.image.open("rb") as stream:
            mbr = stream.read(512)
        self.assertEqual(struct.unpack_from("<I", mbr, 458)[0], 53 * 2048)

    def test_device_size_need_only_be_sector_aligned(self):
        size = 128 * MIB + 512
        result = self.create("--size", str(size) + "B")
        self.assertEqual(result.returncode, 0, result.stderr)
        with self.image.open("rb") as stream:
            mbr = stream.read(512)
            start, count = struct.unpack_from("<II", mbr, 470)
            stream.seek(start * 512)
            bpb = stream.read(512)
        self.assertEqual(self.image.stat().st_size, size)
        self.assertEqual(start + count, size // 512)
        self.assertLessEqual(struct.unpack_from("<I", bpb, 32)[0], count)

    def test_refuses_existing_destination_and_invalid_layout(self):
        self.image.write_bytes(b"do not replace")
        result = self.create()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.image.read_bytes(), b"do not replace")
        self.image.unlink()
        result = self.create("--boot-size", "80MiB")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.image.exists())
        self.assertIn("at least 64 MiB", result.stderr)

    def test_too_small_boot_partition_does_not_publish_image(self):
        with (self.boot / "large.img").open("wb") as stream:
            stream.truncate(50 * MIB)
        result = self.create("--boot-size", "48MiB")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("mcopy failed", result.stderr)
        self.assertFalse(self.image.exists())
        self.assertFalse(list(self.root.glob(".sinxos-image-*")))

    def test_refuses_fat_name_collision_and_symlink(self):
        (self.boot / "CONFIG.TXT").write_text("different")
        result = self.create()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("collision", result.stderr)
        (self.boot / "CONFIG.TXT").unlink()
        os.symlink(self.boot / "config.txt", self.boot / "link")
        result = self.create()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("symbolic links", result.stderr)
        self.assertFalse(self.image.exists())

    def test_rejects_output_within_boot_tree(self):
        self.image = self.boot / "card.img"
        result = self.create()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("outside the boot directory", result.stderr)
        self.assertFalse(self.image.exists())


if __name__ == "__main__":
    unittest.main()

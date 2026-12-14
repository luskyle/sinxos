#!/usr/bin/env python3
"""Create a Raspberry Pi 4B SD image with an isolated FAT32 data partition."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import tempfile


SECTOR_SIZE = 512
ALIGNMENT = 1024 * 1024
MIN_BOOT_SIZE = 48 * ALIGNMENT
MIN_DATA_SIZE = 64 * ALIGNMENT
MAX_DATA_SECTORS = 2 ** 31 - 1
FAT32_MIN_CLUSTERS = 65525
FAT32_MAX_CLUSTERS = 0x0FFFFFF5
FORBIDDEN_NAME = re.compile(r'[<>:"/\\|?*\[\]\x00-\x1f]')


def parse_size(text):
    match = re.fullmatch(r"([0-9]+)(B|KB|MB|GB|KiB|MiB|GiB)", text, re.IGNORECASE)
    if not match:
        raise argparse.ArgumentTypeError("size must use B, KB, MB, GB, KiB, MiB, or GiB")
    units = {"b": 1, "kb": 1000, "mb": 1000 ** 2, "gb": 1000 ** 3,
             "kib": 1024, "mib": 1024 ** 2, "gib": 1024 ** 3}
    return int(match.group(1)) * units[match.group(2).lower()]


def align_up(value):
    return (value + ALIGNMENT - 1) // ALIGNMENT * ALIGNMENT


def inspect_boot_tree(root):
    entries = []
    allocated = 0
    def fail_walk(error):
        raise error

    for current, directories, files in os.walk(root, followlinks=False, onerror=fail_walk):
        names = directories + files
        seen = set()
        for name in names:
            path = Path(current) / name
            if (FORBIDDEN_NAME.search(name) or name.endswith((" ", ".")) or
                    len(name.encode("utf-16-le")) // 2 > 255):
                raise ValueError(f"name is not supported on FAT: {path}")
            folded = name.casefold()
            if folded in seen:
                raise ValueError(f"case-insensitive FAT name collision: {path}")
            seen.add(folded)
            if path.is_symlink():
                raise ValueError(f"symbolic links are not supported: {path}")
            if path.is_dir():
                entries.append((path, True))
            elif path.is_file():
                size = path.stat().st_size
                if size >= 2 ** 32:
                    raise ValueError(f"file is too large for FAT32: {path}")
                allocated += (size + SECTOR_SIZE - 1) // SECTOR_SIZE * SECTOR_SIZE
                entries.append((path, False))
            else:
                raise ValueError(f"only regular files and directories are supported: {path}")
    if not entries:
        raise ValueError("boot directory is empty")
    return entries, allocated


def run(*args, cwd=None):
    result = subprocess.run(args, cwd=cwd, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if result.returncode:
        detail = (result.stderr or result.stdout).strip()
        raise RuntimeError(f"{args[0]} failed: {detail or result.returncode}")


def hash_stream(stream):
    digest = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        digest.update(chunk)
    return digest.digest()


def copy_boot_files(root, entries, workdir):
    for path, is_directory in entries:
        destination = "::/" + path.relative_to(root).as_posix()
        if is_directory:
            run("mmd", "-i", "boot.fat", destination, cwd=workdir)
        else:
            run("mcopy", "-m", "-i", "boot.fat", str(path), destination, cwd=workdir)

    for path, is_directory in entries:
        if is_directory:
            continue
        source = "::/" + path.relative_to(root).as_posix()
        with tempfile.TemporaryFile() as output:
            result = subprocess.run(["mtype", "-i", "boot.fat", source],
                                    cwd=workdir, stdin=subprocess.DEVNULL,
                                    stdout=output, stderr=subprocess.PIPE)
            if result.returncode:
                raise RuntimeError(f"mtype failed for {path}: "
                                   f"{result.stderr.decode(errors='replace').strip()}")
            output.seek(0)
            with path.open("rb") as original:
                if hash_stream(output) != hash_stream(original):
                    raise RuntimeError(f"boot file verification failed: {path}")


def write_mbr(image, boot_sectors, data_sectors):
    first = ALIGNMENT // SECTOR_SIZE
    second = first + boot_sectors
    mbr = bytearray(SECTOR_SIZE)
    struct.pack_into("<I", mbr, 440, secrets.randbits(32))
    for index, (active, start, count) in enumerate(
            ((0x80, first, boot_sectors), (0, second, data_sectors))):
        offset = 446 + index * 16
        mbr[offset:offset + 8] = bytes((active, 0xFE, 0xFF, 0xFF, 0x0C, 0xFE, 0xFF, 0xFF))
        struct.pack_into("<II", mbr, offset + 8, start, count)
    mbr[510:512] = b"\x55\xaa"
    image.seek(0)
    image.write(mbr)
    return bytes(mbr)


def verify_fat(image, offset, sectors, expected_start, label):
    image.seek(offset)
    bpb = image.read(SECTOR_SIZE)
    if len(bpb) != SECTOR_SIZE:
        raise RuntimeError("short FAT boot sector")
    bytes_per_sector = struct.unpack_from("<H", bpb, 11)[0]
    reserved = struct.unpack_from("<H", bpb, 14)[0]
    total = struct.unpack_from("<I", bpb, 32)[0]
    fat_size = struct.unpack_from("<I", bpb, 36)[0]
    cluster_size = bpb[13]
    data_sectors = total - reserved - bpb[16] * fat_size
    if (bpb[510:512] != b"\x55\xaa" or bytes_per_sector != SECTOR_SIZE or
            not cluster_size or cluster_size & (cluster_size - 1) or
            not 0 < total <= sectors or not reserved or bpb[16] != 2 or not fat_size or
            data_sectors <= 0 or
            not FAT32_MIN_CLUSTERS <= data_sectors // cluster_size < FAT32_MAX_CLUSTERS or
            struct.unpack_from("<I", bpb, 28)[0] != expected_start or
            bpb[71:82] != label or bpb[82:90] != b"FAT32   "):
        raise RuntimeError("formatted FAT32 volume failed verification")


def create_image(args):
    root = args.boot_dir.resolve(strict=True)
    if not root.is_dir():
        raise ValueError("boot directory is not a directory")
    output = args.output.absolute()
    parent = output.parent.resolve(strict=True)
    if not parent.is_dir():
        raise ValueError("output parent is not a directory")
    if root == parent or root in parent.parents:
        raise ValueError("output must be outside the boot directory")
    if os.path.lexists(output):
        raise ValueError(f"output already exists: {output}")
    for tool in ("mkfs.fat", "fsck.fat", "mcopy", "mmd", "mtype"):
        if not shutil.which(tool):
            raise RuntimeError(f"missing required tool: {tool}")

    entries, allocated = inspect_boot_tree(root)
    boot_size = args.boot_size
    if boot_size is None:
        reserve = max(32 * ALIGNMENT, allocated // 4)
        boot_size = max(MIN_BOOT_SIZE, align_up(allocated + reserve + len(entries) * 1024))
    else:
        boot_size = align_up(boot_size)
    if boot_size < MIN_BOOT_SIZE:
        raise ValueError("boot size must be at least 48 MiB after alignment")
    if args.size % SECTOR_SIZE:
        raise ValueError("image size must be aligned to 512 bytes")
    data_size = args.size - ALIGNMENT - boot_size
    if data_size < MIN_DATA_SIZE:
        raise ValueError("image needs at least 64 MiB for the data partition")
    boot_sectors = boot_size // SECTOR_SIZE
    data_sectors = data_size // SECTOR_SIZE
    data_start = ALIGNMENT // SECTOR_SIZE + boot_sectors
    if (boot_sectors >= FAT32_MAX_CLUSTERS or data_sectors > MAX_DATA_SECTORS or
            data_start > MAX_DATA_SECTORS):
        raise ValueError("partition exceeds supported FAT32 or SinxOS sector limits")

    with tempfile.TemporaryDirectory(prefix=".sinxos-image-", dir=parent) as workdir:
        boot = Path(workdir) / "boot.fat"
        image_path = Path(workdir) / "card.img"
        with boot.open("xb") as stream:
            stream.truncate(boot_size)
        run("mkfs.fat", "-F", "32", "-s", "1", "-n", "SINXOS", "-h",
            str(ALIGNMENT // SECTOR_SIZE), str(boot))
        copy_boot_files(root, entries, workdir)
        run("fsck.fat", "-n", str(boot))
        with boot.open("rb") as stream:
            verify_fat(stream, 0, boot_sectors, ALIGNMENT // SECTOR_SIZE, b"SINXOS     ")

        image_fd = os.open(image_path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        with os.fdopen(image_fd, "wb") as image:
            image.truncate(args.size)
            mbr = write_mbr(image, boot_sectors, data_sectors)
            image.seek(ALIGNMENT)
            with boot.open("rb") as stream:
                shutil.copyfileobj(stream, image, length=4 * 1024 * 1024)
            image.flush()
        run("mkfs.fat", "-F", "32", "-n", "SINXOSDATA", "-h", str(data_start),
            "--offset", str(data_start), str(image_path), str(data_size // 1024))
        with image_path.open("rb") as image:
            if image_path.stat().st_size != args.size or image.read(SECTOR_SIZE) != mbr:
                raise RuntimeError("data formatting changed the image layout")
            image.seek(ALIGNMENT)
            digest = hashlib.sha256()
            remaining = boot_size
            while remaining:
                data = image.read(min(4 * 1024 * 1024, remaining))
                if not data:
                    raise RuntimeError("short system partition read")
                digest.update(data)
                remaining -= len(data)
            with boot.open("rb") as stream:
                if digest.digest() != hash_stream(stream):
                    raise RuntimeError("system partition copy failed verification")
            verify_fat(image, data_start * SECTOR_SIZE, data_sectors, data_start,
                       b"SINXOSDATA ")
            os.fsync(image.fileno())
        os.link(image_path, output)
        directory = os.open(parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)

    print(f"Created {output}")
    print(f"System: start {ALIGNMENT // SECTOR_SIZE}, {boot_sectors} sectors")
    print(f"Data:   start {data_start}, {data_sectors} sectors (SINXOSDATA)")
    print("Writing this disk image to a device will overwrite its existing data.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot-dir", required=True, type=Path,
                        help="directory containing the complete Pi boot files and kernel")
    parser.add_argument("--output", required=True, type=Path, help="new raw disk image path")
    parser.add_argument("--size", required=True, type=parse_size,
                        help="total image size, e.g. 256MiB or 4GB")
    parser.add_argument("--boot-size", type=parse_size,
                        help="system partition size, rounded up to 1MiB (default: automatic)")
    args = parser.parse_args()
    try:
        create_image(args)
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"error: {error}\n")


if __name__ == "__main__":
    main()

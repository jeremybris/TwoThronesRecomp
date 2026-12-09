#!/usr/bin/env python3
"""Minimal XDVDFS (Xbox ISO) lister/extractor.

usage: xiso_extract.py <image.iso> list
       xiso_extract.py <image.iso> extract <outdir> [name-filter-substring]
"""
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
# Possible offsets of the game partition inside the image
# (0 = plain xiso, others = redump full-disc layouts).
PARTITION_OFFSETS = (0, 0x18300000, 0x0FD90000, 0x02080000)


def find_partition(f):
    for base in PARTITION_OFFSETS:
        f.seek(base + 32 * SECTOR)
        if f.read(20) == MAGIC:
            return base
    raise SystemExit("not an XDVDFS image (magic not found)")


def walk(f, base, dir_sector, dir_size, prefix=""):
    """Yield (path, is_dir, sector, size) for every entry below a directory."""
    if dir_size == 0:
        return
    f.seek(base + dir_sector * SECTOR)
    table = f.read(dir_size)
    stack = [0]
    seen = set()
    while stack:
        off = stack.pop()
        if off in seen or off + 14 > len(table):
            continue
        seen.add(off)
        left, right, sector, size, attr, nlen = struct.unpack_from("<HHIIBB", table, off)
        if left == 0xFFFF:  # padding
            continue
        name = table[off + 14:off + 14 + nlen].decode("latin-1")
        if left:
            stack.append(left * 4)
        if right:
            stack.append(right * 4)
        path = prefix + name
        is_dir = bool(attr & 0x10)
        yield path, is_dir, sector, size
        if is_dir:
            yield from walk(f, base, sector, size, path + "/")


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    image, cmd = sys.argv[1], sys.argv[2]
    with open(image, "rb") as f:
        base = find_partition(f)
        f.seek(base + 32 * SECTOR + 20)
        root_sector, root_size = struct.unpack("<II", f.read(8))
        entries = sorted(walk(f, base, root_sector, root_size))
        if cmd == "list":
            total = 0
            for path, is_dir, sector, size in entries:
                if is_dir:
                    print(f"{'<DIR>':>12}  {path}/")
                else:
                    total += size
                    print(f"{size:>12}  {path}")
            print(f"-- {len(entries)} entries, {total} bytes in files, partition base 0x{base:X}")
        elif cmd == "extract":
            out = sys.argv[3]
            flt = sys.argv[4].lower() if len(sys.argv) > 4 else None
            n = 0
            for path, is_dir, sector, size in entries:
                dest = os.path.join(out, *path.split("/"))
                if is_dir:
                    if flt is None:
                        os.makedirs(dest, exist_ok=True)
                    continue
                if flt and flt not in path.lower():
                    continue
                os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
                f.seek(base + sector * SECTOR)
                remaining = size
                with open(dest, "wb") as o:
                    while remaining:
                        chunk = f.read(min(remaining, 1 << 22))
                        if not chunk:
                            raise SystemExit(f"short read in {path}")
                        o.write(chunk)
                        remaining -= len(chunk)
                n += 1
            print(f"extracted {n} files to {out}")
        else:
            raise SystemExit(__doc__)


if __name__ == "__main__":
    main()

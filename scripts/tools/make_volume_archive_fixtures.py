#!/usr/bin/env python3
# ==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   November 2026
#
# Autodoc:   yes
# ==============================================================================
"""Writes the small tar-slice and gzip-flat volume fixtures under testdata/volumes/archives/.

The output is deterministic (fixed mtimes, no gzip file name), so re-running the script must not
change any committed file. Voxel values encode their position so tests can check order and byte
order: value(x, y, z) = 100 * z + 4 * y + x for a 4x4xN grid.

Usage: python3 scripts/tools/make_volume_archive_fixtures.py
"""

import gzip
import io
import os
import struct
import tarfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT_DIR = os.path.join(ROOT, "testdata", "volumes", "archives")
W = H = 4


def slice_u16_be(z):
    return b"".join(struct.pack(">H", 100 * z + 4 * y + x) for y in range(H) for x in range(W))


def make_tar(members):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for name, data in members:
            info = tarfile.TarInfo(name)
            info.size = len(data)
            info.mtime = 0
            info.mode = 0o644
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            tar.addfile(info, io.BytesIO(data))
    return buf.getvalue()


def gz(data):
    # mtime=0 and no file name keep the output byte-identical between runs.
    return gzip.compress(data, compresslevel=9, mtime=0)


def write(name, data):
    with open(os.path.join(OUT_DIR, name), "wb") as f:
        f.write(data)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    # 4x4x4 uint16 big-endian slices named slices/s1 .. slices/s4.
    tar_from1 = make_tar([("slices/s%d" % (z + 1), slice_u16_be(z)) for z in range(4)])
    write("slices_4x4x4_u16be.tar", tar_from1)
    write("slices_4x4x4_u16be.tar.gz", gz(tar_from1))
    # Same grid numbered from 3 (s3 .. s6): the loader must detect the first slice number.
    write("slices_from3_4x4x4_u16be.tar", make_tar([("s%d" % (z + 3), slice_u16_be(z)) for z in range(4)]))
    # 4x4x4 uint8 dense grid, value = index.
    write("flat_4x4x4_uint8.bin-gz", gz(bytes(range(64))))
    # Declares 4x4x4 uint8 (64 bytes) but inflates to 1 MiB: must be refused, not allocated.
    write("bomb_4x4x4_uint8.bin-gz", gz(bytes(1024 * 1024)))


if __name__ == "__main__":
    main()

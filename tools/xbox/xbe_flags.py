#!/usr/bin/env python3
"""Clears the "limit to 64 MB" init flag in an XBE that nxdk's cxbe wrote.

cxbe always sets bLimit64MB (XBE header offset 0x124, bit 2). With it set,
the kernel keeps the game inside 64 MB even on a console with a 128 MB
upgrade (and in xemu set to 128 MB). With it clear, a 64 MB console still
runs the game exactly as before: the kernel just has nothing more to give.

  tools/xbox/xbe_flags.py <default.xbe>
"""
import struct
import sys

INIT_FLAGS = 0x124
LIMIT_64MB = 1 << 2

path = sys.argv[1]
with open(path, "r+b") as f:
    head = f.read(INIT_FLAGS + 4)
    if head[:4] != b"XBEH":
        sys.exit(f"[xbox] {path}: not an XBE")
    flags = struct.unpack_from("<I", head, INIT_FLAGS)[0]
    if flags & LIMIT_64MB:
        f.seek(INIT_FLAGS)
        f.write(struct.pack("<I", flags & ~LIMIT_64MB))

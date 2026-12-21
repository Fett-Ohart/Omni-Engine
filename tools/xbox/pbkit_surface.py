#!/usr/bin/env python3
"""Append pb_target_surface / pb_target_back_surface (tools/xbox/pbkit_surface.c)
to nxdk's pbkit.c and declare them in pbkit.h. Run by setup.sh. A second run
replaces the block it added, so an edited pbkit_surface.c takes effect."""
import os
import sys

MARK = "/* TYRAX_PBKIT_SURFACE"
nxdk = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(nxdk, "lib", "pbkit", "pbkit.c")
hdr = os.path.join(nxdk, "lib", "pbkit", "pbkit.h")

code = open(src).read()
if MARK in code:
    code = code[:code.index(MARK)].rstrip("\n") + "\n"
snippet = open(os.path.join(here, "pbkit_surface.c")).read()
if code + "\n" + snippet != open(src).read():
    open(src, "w").write(code + "\n" + snippet)
    print("[xbox] pbkit: added pb_target_surface / pb_target_back_surface")

decls = [
    "void pb_target_surface(DWORD color_addr, DWORD zeta_addr, DWORD width, "
    "DWORD height, DWORD pitch, DWORD zpitch, DWORD stored_height, DWORD aa); "
    "/* TYRAX_PBKIT_SURFACE */",
    "void pb_target_back_surface(void); /* TYRAX_PBKIT_SURFACE */",
]
lines = [l for l in open(hdr).read().split("\n") if "TYRAX_PBKIT_SURFACE" not in l]
at = [i for i, l in enumerate(lines) if "pb_target_back_buffer(void);" in l]
if not at:
    sys.exit("pbkit.h: pb_target_back_buffer not found")
lines[at[0] + 1:at[0] + 1] = decls
open(hdr, "w").write("\n".join(lines))

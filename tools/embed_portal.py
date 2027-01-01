# SPDX-License-Identifier: CC-BY-NC-SA-4.0
# Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
"""
Embeds portal/index.html into src/portal_page.h (gzip-compressed byte array).

Runs automatically before every PlatformIO build (extra_scripts in platformio.ini),
and can also be run by hand: python tools/embed_portal.py
"""
import gzip
import os
import re

try:
    Import("env")  # noqa: F821  (provided by PlatformIO/SCons)
    ROOT = env.subst("$PROJECT_DIR")  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SRC = os.path.join(ROOT, "portal", "index.html")
DST = os.path.join(ROOT, "src", "portal_page.h")

html = open(SRC, encoding="utf-8").read()
html = re.sub(r"<!--.*?-->\n?", "", html, flags=re.S)          # drop HTML comments
html = "\n".join(line.strip() for line in html.splitlines() if line.strip())

# Stored gzip-compressed: about a quarter of the size, and loads faster on the phone.
data = gzip.compress(html.encode("utf-8"), compresslevel=9, mtime=0)
rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 16]) for i in range(0, len(data), 16)]
header = (
    "// Generated from portal/index.html by tools/embed_portal.py – do not edit by hand.\n"
    "#pragma once\n#include <stddef.h>\n#include <stdint.h>\n\n"
    "static const uint8_t PORTAL_PAGE_GZ[] = {\n  " + ",\n  ".join(rows) + "\n};\n"
    f"static const size_t PORTAL_PAGE_GZ_LEN = {len(data)};\n"
)
old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
if old != header:
    with open(DST, "w", encoding="utf-8") as f:
        f.write(header)
    print(f"embed_portal: wrote {os.path.relpath(DST, ROOT)} ({len(html)} bytes, {len(data)} gzipped)")

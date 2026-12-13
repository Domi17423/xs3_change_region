#!/usr/bin/env bash
# Renders the three pages with the production layout code and converts the
# panel-space PBM to an upright PNG. Needs a C++17 compiler and Python 3.

set -euo pipefail

PROJECT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="$PROJECT/vendor/freeink-sdk"
OUT="$PROJECT/build"
mkdir -p "$OUT"

c++ -std=c++17 -O1 -Wall -Wextra \
    -I"$SDK/libs/ui/FreeInkUI/include" \
    "$PROJECT/tools/preview.cpp" \
    "$PROJECT/src/view.cpp" \
    "$SDK/libs/ui/FreeInkUI/src/FreeInkUI.cpp" \
    -o "$OUT/preview"

"$OUT/preview" "$OUT/preview"

python3 - "$OUT" <<'PY'
import sys, zlib, struct
from pathlib import Path

out = Path(sys.argv[1])

def pbm_to_png(pbm: Path, png: Path) -> None:
    data = pbm.read_bytes()
    assert data.startswith(b"P4")
    rest = data[2:].lstrip()
    parts = rest.split(b"\n", 2)
    width, height = (int(v) for v in parts[0].split())
    body = parts[1] + b"\n" + parts[2] if len(parts) == 3 else parts[1]
    body = body[1:] if body.startswith(b"\n") else body
    stride = (width + 7) // 8
    rows = []
    for y in range(height):
        row = body[y * stride:(y + 1) * stride]
        # The panel is mounted rotated: logical portrait is 90 deg CW of the
        # panel buffer, so rotate for a device-upright preview.
        rows.append(row)
    # rotate 90 deg clockwise: new[x][y] = old[h-1-y][x]
    new_w, new_h = height, width
    raw = bytearray()
    new_stride = (new_w + 7) // 8
    for y in range(new_h):
        line = bytearray(new_stride)
        for x in range(new_w):
            src_x = y
            src_y = height - 1 - x
            bit = (rows[src_y][src_x // 8] >> (7 - src_x % 8)) & 1
            if bit:
                line[x // 8] |= 1 << (7 - x % 8)
        raw.append(0)
        raw.extend(line)
    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload
                + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))
    ihdr = struct.pack(">IIBBBBB", new_w, new_h, 1, 0, 0, 0, 0)  # 1-bit greyscale
    png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
                    + chunk(b"PLTE", b"\x00\x00\x00\xff\xff\xff")
                    + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
                    + chunk(b"IEND", b""))

for name in ("menu", "region", "slot"):
    pbm = out / f"preview-{name}.pbm"
    png = out / f"preview-{name}.png"
    if pbm.exists():
        pbm_to_png(pbm, png)
        pbm.unlink()
        print(png)
PY

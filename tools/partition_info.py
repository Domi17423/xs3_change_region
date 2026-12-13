#!/usr/bin/env python3
"""Print the partition table of an ESP32 flash dump and derive what to flash.

Read it first, read-only:

    esptool.py --chip esp32s3 read_flash 0x8000 0x1000 pt.bin
    tools/partition_info.py pt.bin --image dist/x4c_change_region.bin

Reports the layout family (compact vs OEM), the exact app0 offset to write at,
and whether the given image fits the slot.
"""

import argparse
import struct
import sys
from pathlib import Path

MAGIC = 0x50AA
TYPES = {0: "app", 1: "data"}
APP_SUBTYPES = {0: "factory", 0x10: "ota_0", 0x11: "ota_1", 0x20: "test"}
DATA_SUBTYPES = {0: "ota", 1: "phy", 2: "nvs", 4: "coredump", 0x82: "spiffs", 0x83: "fat"}


def parse(dump: bytes):
    rows = []
    next_offset = 0x9000
    for i in range(0, min(len(dump), 0xC00), 32):
        magic, ptype, subtype = struct.unpack("<HBB", dump[i:i + 4])
        if magic != MAGIC:
            break
        offset, size = struct.unpack("<II", dump[i + 4:i + 12])
        label = dump[i + 12:i + 28].split(b"\0")[0].decode("ascii", "replace")
        if offset == 0:
            offset = next_offset
        next_offset = offset + size
        sub = (APP_SUBTYPES if ptype == 0 else DATA_SUBTYPES).get(subtype, hex(subtype))
        rows.append({"label": label, "type": TYPES.get(ptype, ptype), "subtype": sub,
                     "offset": offset, "size": size})
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dump", help="0x1000 bytes read from flash offset 0x8000")
    ap.add_argument("--image", help="app image to check against the slot sizes")
    args = ap.parse_args()

    rows = parse(Path(args.dump).read_bytes())
    if not rows:
        print("no partition table found: read 0x1000 bytes at flash offset 0x8000", file=sys.stderr)
        return 2

    print(f"{'label':12s} {'type':5s} {'subtype':10s} {'offset':>9s} {'size':>9s}")
    for r in rows:
        print(f"{r['label']:12s} {r['type']:5s} {r['subtype']:10s} "
              f"0x{r['offset']:07x} 0x{r['size']:7x}")

    if args.image:
        image = Path(args.image).stat().st_size
        for r in rows:
            if r["type"] == "app":
                fits = "fits" if image <= r["size"] else "TOO BIG"
                print(f"image {image} bytes vs {r['label']} (0x{r['size']:x}): {fits}")

    app = {r["label"]: r for r in rows if r["type"] == "app"}
    if "app1" in app:
        known = {0x650000: "compact (Arduino default_16MB)",
                 0x7F0000: "OEM"}
        kind = known.get(app["app1"]["offset"], "other")
        print(f"\napp1 at 0x{app['app1']['offset']:x}: {kind} layout")
    if "app0" in app:
        print(f"write the image with: esptool.py --chip esp32s3 "
              f"write_flash 0x{app['app0']['offset']:x} dist/<image>.bin")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

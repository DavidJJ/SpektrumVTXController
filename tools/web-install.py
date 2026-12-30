#!/usr/bin/env python3
"""Package a PlatformIO build for the browser installer and the GitHub release.

Run after `pio run` and `pio run -t buildfs`:

    python3 tools/web-install.py --version 2026.12.30-0 --site site --dist dist

It writes:
  site/        the GitHub Pages site: docs/install/ plus the two images (factory =
               bootloader + partitions + app, at 0x0; littlefs = web UI) and a
               manifest.json that ESP Web Tools reads
  dist/        release assets: the two images and one merged full image that
               esptool can flash at 0x0

The filesystem offset comes from the build's partition table, so a changed
partition layout needs no change here.
"""

import argparse
import json
import shutil
import struct
from pathlib import Path

BUILD = Path(".pio/build/esp32-c3-devkitm-1")
PAGE = Path("docs/install")
NAME = "SpektrumVTXController"


def filesystem_offset(partitions_bin: Path) -> int:
    """Return the offset of the data partition LittleFS lives in.

    Arduino keeps LittleFS in the partition of subtype `spiffs` (0x82).
    Each table entry is 32 bytes: magic 0x50AA, type, subtype, offset, size,
    label, flags.
    """
    data = partitions_bin.read_bytes()
    for i in range(0, len(data), 32):
        magic, ptype, subtype, offset, _size = struct.unpack_from("<HBBII", data, i)
        if magic != 0x50AA:
            break
        if ptype == 0x01 and subtype in (0x82, 0x83):  # data: spiffs or littlefs
            return offset
    raise SystemExit(f"no filesystem partition in {partitions_bin}")


def merge(parts: list[tuple[int, Path]], out: Path) -> None:
    """Join images into one, padding the gaps with 0xFF (erased flash)."""
    image = bytearray()
    for offset, path in sorted(parts):
        if len(image) > offset:
            raise SystemExit(f"{path.name} at {offset:#x} overlaps the image before it")
        image += b"\xff" * (offset - len(image))
        image += path.read_bytes()
    out.write_bytes(image)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", required=True, help="release tag, e.g. 2026.12.30-0")
    ap.add_argument("--site", type=Path, default=Path("site"))
    ap.add_argument("--dist", type=Path, default=Path("dist"))
    args = ap.parse_args()

    # firmware.factory.bin is bootloader + partition table + boot_app0 +
    # firmware, merged by the platform to be flashed at 0x0.
    factory = BUILD / "firmware.factory.bin"
    littlefs = BUILD / "littlefs.bin"
    for f in (factory, littlefs):
        if not f.is_file():
            raise SystemExit(f"missing {f}: run `pio run` and `pio run -t buildfs` first")
    fs_offset = filesystem_offset(BUILD / "partitions.bin")

    fw_name = f"{NAME}-{args.version}-factory.bin"
    fs_name = f"{NAME}-{args.version}-littlefs.bin"

    shutil.rmtree(args.site, ignore_errors=True)
    shutil.copytree(PAGE, args.site)
    shutil.rmtree(args.dist, ignore_errors=True)
    args.dist.mkdir(parents=True)
    for out in (args.site, args.dist):
        shutil.copy(factory, out / fw_name)
        shutil.copy(littlefs, out / fs_name)

    manifest = {
        "name": NAME,
        "version": args.version,
        # Settings live in LittleFS and are overwritten anyway; offering the
        # full erase just clears anything an older layout left behind.
        "new_install_prompt_erase": True,
        "builds": [
            {
                "chipFamily": "ESP32-C3",
                "parts": [
                    {"path": fw_name, "offset": 0},
                    {"path": fs_name, "offset": fs_offset},
                ],
            }
        ],
    }
    (args.site / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (args.site / "version.txt").write_text(args.version + "\n")

    full = args.dist / f"{NAME}-{args.version}-full.bin"
    merge([(0, factory), (fs_offset, littlefs)], full)

    print(f"filesystem at {fs_offset:#x}")
    print(f"site: {sorted(p.name for p in args.site.iterdir())}")
    print(f"dist: {sorted(p.name for p in args.dist.iterdir())}")


if __name__ == "__main__":
    main()

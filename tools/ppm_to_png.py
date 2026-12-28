#!/usr/bin/env python3
"""Convert 8-bit grayscale P5 PGM frames to PNG using only Python stdlib."""
import glob
import os
import struct
import sys
import zlib


def write_gray_png(path: str, w: int, h: int, pixels: bytes) -> None:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(pixels[y * w : (y + 1) * w])

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", ihdr)
    png += chunk(b"IDAT", zlib.compress(bytes(raw), level=6))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def convert_pgm(src: str) -> str:
    with open(src, "rb") as f:
        magic = f.readline().strip()
        if magic != b"P5":
            raise ValueError(f"Unsupported format {magic!r} in {src}")
        dims = f.readline().strip()
        while dims.startswith(b"#"):
            dims = f.readline().strip()
        w, h = map(int, dims.split())
        _maxval = int(f.readline().strip())
        pixels = f.read(w * h)
    dst = os.path.splitext(src)[0] + ".png"
    write_gray_png(dst, w, h, pixels)
    return dst


def main() -> int:
    target = sys.argv[1] if len(sys.argv) > 1 else "build/frames"
    for pgm in sorted(glob.glob(os.path.join(target, "*.pgm"))):
        out = convert_pgm(pgm)
        print(f"converted {pgm} -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

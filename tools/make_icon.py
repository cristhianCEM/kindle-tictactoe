#!/usr/bin/env python3
"""Generate a crisp 300x450 grayscale PNG library cover/icon for Kindle 3 en Raya
and embed it into kindle/TicTacToe.sh as `# Icon: data:image/png;base64,...`.
Pure Python stdlib (zero external packages).
"""
import base64
import math
import os
import struct
import zlib

W, H = 300, 450

FONT_5X7 = {
    " ": [0, 0, 0, 0, 0, 0, 0],
    "2": [14, 17, 1, 2, 4, 8, 31],
    "3": [31, 2, 4, 2, 1, 17, 14],
    "A": [14, 17, 17, 31, 17, 17, 17],
    "C": [14, 17, 16, 16, 16, 17, 14],
    "D": [28, 18, 17, 17, 17, 18, 28],
    "E": [31, 16, 16, 30, 16, 16, 31],
    "F": [31, 16, 16, 30, 16, 16, 16],
    "G": [14, 17, 16, 23, 17, 17, 15],
    "I": [14, 4, 4, 4, 4, 4, 14],
    "J": [7, 2, 2, 2, 2, 18, 12],
    "K": [17, 18, 20, 24, 20, 18, 17],
    "L": [16, 16, 16, 16, 16, 16, 31],
    "M": [17, 27, 21, 21, 17, 17, 17],
    "N": [17, 17, 25, 21, 19, 17, 17],
    "O": [14, 17, 17, 17, 17, 17, 14],
    "P": [30, 17, 17, 30, 16, 16, 16],
    "R": [30, 17, 17, 30, 20, 18, 17],
    "S": [15, 16, 16, 14, 1, 1, 30],
    "T": [31, 4, 4, 4, 4, 4, 4],
    "U": [17, 17, 17, 17, 17, 17, 14],
    "X": [17, 17, 10, 4, 10, 17, 17],
    "Y": [17, 17, 10, 4, 4, 4, 4],
    "·": [0, 0, 0, 4, 0, 0, 0],
    "-": [0, 0, 0, 31, 0, 0, 0],
}


def blend_px(buf: bytearray, x: int, y: int, val: int, alpha: float) -> None:
    if x < 0 or y < 0 or x >= W or y >= H or alpha <= 0.0:
        return
    if alpha >= 1.0:
        buf[y * W + x] = val
        return
    idx = y * W + x
    dst = buf[idx]
    buf[idx] = int(round(dst * (1.0 - alpha) + val * alpha))


def rect(buf: bytearray, x: int, y: int, w: int, h: int, val: int) -> None:
    x0, y0 = max(0, x), max(0, y)
    x1, y1 = min(W, x + w), min(H, y + h)
    for yy in range(y0, y1):
        row = yy * W
        for xx in range(x0, x1):
            buf[row + xx] = val


def border(buf: bytearray, x: int, y: int, w: int, h: int, t: int, val: int) -> None:
    rect(buf, x, y, w, t, val)
    rect(buf, x, y + h - t, w, t, val)
    rect(buf, x, y, t, h, val)
    rect(buf, x + w - t, y, t, h, val)


def draw_line_aa(buf: bytearray, x0: float, y0: float, x1: float, y1: float, width: float, val: int) -> None:
    dx, dy = x1 - x0, y1 - y0
    len_sq = dx * dx + dy * dy
    hw = width * 0.5
    min_x = max(0, int(math.floor(min(x0, x1) - hw - 2)))
    max_x = min(W - 1, int(math.ceil(max(x0, x1) + hw + 2)))
    min_y = max(0, int(math.floor(min(y0, y1) - hw - 2)))
    max_y = min(H - 1, int(math.ceil(max(y0, y1) + hw + 2)))
    for y in range(min_y, max_y + 1):
        py = y + 0.5
        for x in range(min_x, max_x + 1):
            px = x + 0.5
            t = 0.0 if len_sq <= 1e-6 else max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / len_sq))
            cx, cy = x0 + t * dx, y0 + t * dy
            d = math.hypot(px - cx, py - cy) - hw
            alpha = max(0.0, min(1.0, 0.5 - d))
            if alpha > 0.0:
                blend_px(buf, x, y, val, alpha)


def draw_x(buf: bytearray, cx: float, cy: float, r: float, stroke: float, val: int) -> None:
    draw_line_aa(buf, cx - r, cy - r, cx + r, cy + r, stroke, val)
    draw_line_aa(buf, cx + r, cy - r, cx - r, cy + r, stroke, val)


def draw_o(buf: bytearray, cx: float, cy: float, r: float, stroke: float, val: int) -> None:
    hw = stroke * 0.5
    min_x = max(0, int(math.floor(cx - r - hw - 2)))
    max_x = min(W - 1, int(math.ceil(cx + r + hw + 2)))
    min_y = max(0, int(math.floor(cy - r - hw - 2)))
    max_y = min(H - 1, int(math.ceil(cy + r + hw + 2)))
    for y in range(min_y, max_y + 1):
        py = y + 0.5
        for x in range(min_x, max_x + 1):
            px = x + 0.5
            d = abs(math.hypot(px - cx, py - cy) - r) - hw
            alpha = max(0.0, min(1.0, 0.5 - d))
            if alpha > 0.0:
                blend_px(buf, x, y, val, alpha)


def draw_text(buf: bytearray, text: str, x: int, y: int, scale: int, val: int) -> None:
    cx = x
    for ch in text.upper():
        g = FONT_5X7.get(ch, FONT_5X7[" "])
        for ry, bits in enumerate(g):
            for rx in range(5):
                if bits & (1 << (4 - rx)):
                    rect(buf, cx + rx * scale, y + ry * scale, scale, scale, val)
        cx += 6 * scale


def text_w(text: str, scale: int) -> int:
    return (len(text) * 6 - 1) * scale if text else 0


def draw_text_center(buf: bytearray, text: str, y: int, scale: int, val: int) -> None:
    draw_text(buf, text, (W - text_w(text, scale)) // 2, y, scale, val)


def encode_gray_png(w: int, h: int, pixels: bytes) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = bytearray()
    for yy in range(h):
        raw.append(0)
        raw.extend(pixels[yy * w : (yy + 1) * w])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )


def build_cover() -> bytes:
    buf = bytearray([0xF8] * (W * H))

    # Crisp double outer frame matching Kindle Sudoku
    border(buf, 12, 12, W - 24, H - 24, 4, 0x18)
    border(buf, 20, 20, W - 40, H - 40, 1, 0x66)

    # Top dark title band
    rect(buf, 21, 21, W - 42, 96, 0x18)
    draw_text_center(buf, "3 EN RAYA", 46, 4, 0xF8)
    draw_text_center(buf, "NORMAL · INFINITO · 2J", 92, 1, 0xCC)

    # Centered 3x3 decorative board
    cell = 70
    board = cell * 3  # 210
    bx = (W - board) // 2
    by = 148

    # Soft highlight on winning diagonal
    for k in range(3):
        rect(buf, bx + k * cell, by + k * cell, cell, cell, 0xEA)

    # Grid lines
    for i in (1, 2):
        rect(buf, bx + i * cell - 2, by, 4, board, 0x18)
        rect(buf, bx, by + i * cell - 2, board, 4, 0x18)
    border(buf, bx, by, board, board, 3, 0x18)

    # Pieces: winning X diagonal, O pieces, and a faded O hint
    for r, c, kind, col in [
        (0, 0, "X", 0x11),
        (1, 1, "X", 0x11),
        (2, 2, "X", 0x11),
        (0, 2, "O", 0x22),
        (2, 0, "O", 0x99),  # fading infinite mark
        (1, 0, "O", 0x22),
    ]:
        cx = bx + c * cell + cell * 0.5
        cy = by + r * cell + cell * 0.5
        if kind == "X":
            draw_x(buf, cx, cy, 19, 8.0, col)
        else:
            draw_o(buf, cx, cy, 19, 7.5, col)

    # Bold winning strike line with white halo
    draw_line_aa(buf, bx + 20, by + 20, bx + board - 20, by + board - 20, 12.0, 0xF8)
    draw_line_aa(buf, bx + 20, by + 20, bx + board - 20, by + board - 20, 6.0, 0x11)

    # Footer bar
    rect(buf, 21, 382, W - 42, 47, 0xE8)
    rect(buf, 21, 382, W - 42, 2, 0x22)
    draw_text_center(buf, "KINDLE E-INK", 394, 2, 0x22)
    draw_text_center(buf, "IA EXTREMO · MULTIJUGADOR", 414, 1, 0x55)

    return encode_gray_png(W, H, bytes(buf))


def update_scriptlet(script_path: str, png_bytes: bytes) -> None:
    if not os.path.isfile(script_path):
        return
    b64 = base64.b64encode(png_bytes).decode("ascii")
    icon_line = f"# Icon: data:image/png;base64,{b64}\n"
    with open(script_path, "r", encoding="utf-8", newline="") as f:
        lines = f.read().replace("\r\n", "\n").splitlines(keepends=True)

    lines = [ln for ln in lines if not ln.startswith("# Icon:")]
    out = []
    inserted = False
    for line in lines:
        out.append(line)
        if not inserted and line.startswith("# Author:"):
            out.append(icon_line)
            inserted = True
    if not inserted:
        out.insert(1, icon_line)

    with open(script_path, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(out)


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    png_bytes = build_cover()
    icon_path = os.path.join(root, "kindle", "icon.png")
    with open(icon_path, "wb") as f:
        f.write(png_bytes)
    print(f"Wrote {icon_path} ({len(png_bytes)} bytes)")
    script_path = os.path.join(root, "kindle", "TicTacToe.sh")
    update_scriptlet(script_path, png_bytes)
    print(f"Embedded base64 icon into {script_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

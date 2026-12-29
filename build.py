#!/usr/bin/env python3
"""Cross-platform builder using portable Zig (`zig cc`) - zero WSL or sudo needed.

Commands:
    python build.py host     -> Build native headless preview binary
    python build.py test     -> Run unit tests + headless visual preview tests + PNG export
    python build.py kindle   -> Cross-compile static ARMv7 hard-float ELF binary for Kindle
    python build.py package  -> Build ready-to-copy dist/ folder (documents/ + games/)
    python build.py release  -> Run full tests + package dist/ + create versioned .zip release
    python build.py icon     -> Regenerate Kindle library cover and embed in kindle/TicTacToe.sh
    python build.py clean    -> Remove build/ and dist/
"""
import os
import shutil
import subprocess
import sys
import zipfile

VERSION = "1.2.0"

ROOT = os.path.dirname(os.path.abspath(__file__))
BUILD_DIR = os.path.join(ROOT, "build")
FRAMES_DIR = os.path.join(BUILD_DIR, "frames")
DIST_DIR = os.path.join(ROOT, "dist")
FBINK_DIR = os.path.join(ROOT, "third_party", "FBInk")
STB_DIR = os.path.join(ROOT, "third_party", "stb")
FONT_TTF = os.path.join(ROOT, "assets", "fonts", "Roboto-Regular.ttf")
EMBED_FONT_C = os.path.join(BUILD_DIR, "sk_font_data.c")

CORE_SRCS = [
    "src/sk_gfx.c",
    "src/sk_quick.c",
    "src/tt_game.c",
    "src/tt_save.c",
    "src/tt_ui.c",
    "src/main.c",
]
HOST_SRCS = CORE_SRCS + ["src/sk_platform_headless.c", "build/sk_font_data.c"]
KINDLE_SRCS = CORE_SRCS + [
    "src/sk_platform_kindle.c",
    "build/sk_font_data.c",
    "third_party/FBInk/fbink.c",
    "third_party/FBInk/cutef8/utf8.c",
    "third_party/FBInk/cutef8/dfa.c",
]
TEST_SRCS = [
    "tests/test_tictactoe.c",
    "src/tt_game.c",
    "src/tt_save.c",
]


def find_zig() -> str:
    found = shutil.which("zig")
    if found:
        return found
    home = os.path.expanduser("~")
    candidates = [
        os.path.join(home, ".local", "toolchains", "zig-windows-x86_64-0.13.0", "zig.exe"),
        os.path.join(home, ".local", "toolchains", "zig-linux-x86_64-0.13.0", "zig"),
    ]
    for c in candidates:
        if os.path.isfile(c):
            return c
    raise FileNotFoundError(
        "zig not found. Place zig 0.13.0 in PATH or ~/.local/toolchains/zig-*-0.13.0/"
    )


def run(cmd: list[str], cwd: str = ROOT) -> None:
    print(">", " ".join(cmd))
    subprocess.check_call(cmd, cwd=cwd)


def ensure_dirs() -> None:
    os.makedirs(FRAMES_DIR, exist_ok=True)
    os.makedirs(DIST_DIR, exist_ok=True)


def generate_embedded_font() -> str:
    """Embed Roboto-Regular.ttf as a const C byte array into build/sk_font_data.c."""
    ensure_dirs()
    need_gen = not os.path.isfile(EMBED_FONT_C) or (
        os.path.getmtime(FONT_TTF) > os.path.getmtime(EMBED_FONT_C)
    )
    if not need_gen:
        return EMBED_FONT_C

    with open(FONT_TTF, "rb") as f:
        data = f.read()

    lines = [
        "/* Auto-generated from assets/fonts/Roboto-Regular.ttf by build.py */",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        "const unsigned char sk_embedded_font[] = {",
    ]
    row_len = 16
    for i in range(0, len(data), row_len):
        chunk = data[i : i + row_len]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.extend([
        "};",
        f"const size_t sk_embedded_font_size = {len(data)}u;",
        "",
    ])
    with open(EMBED_FONT_C, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"Generated embedded font source: {EMBED_FONT_C} ({len(data) // 1024} KB)")
    return EMBED_FONT_C


def exe_name(base: str) -> str:
    return f"{base}.exe" if os.name == "nt" else base


def build_unit_tests() -> str:
    ensure_dirs()
    zig = find_zig()
    out = os.path.join(BUILD_DIR, exe_name("test_tictactoe"))
    cmd = [
        zig, "cc",
        "-std=gnu11", "-O2",
        "-Wall", "-Wextra", "-Wshadow",
        "-Isrc",
        *TEST_SRCS,
        "-o", out,
    ]
    run(cmd)
    return out


def build_host() -> str:
    generate_embedded_font()
    zig = find_zig()
    out = os.path.join(BUILD_DIR, exe_name("kindle_tictactoe_host"))
    cmd = [
        zig, "cc",
        "-std=gnu11", "-O2",
        "-Wall", "-Wextra", "-Wshadow",
        "-Wno-unused-function",
        "-Wno-sign-conversion",
        "-Wno-conversion",
        "-Isrc",
        f'-DAPP_VERSION="{VERSION}"',
        f"-I{STB_DIR}",
        *HOST_SRCS,
        "-lm",
        "-o", out,
    ]
    run(cmd)
    print(f"Built host binary: {out} ({os.path.getsize(out) // 1024} KB)")
    return out


def run_tests() -> None:
    test_exe = build_unit_tests()
    run([test_exe])

    host_exe = build_host()
    scenes = [
        ("1072x1448", "title", "title"),
        ("1072x1448", "title_infinite", "title_infinite"),
        ("1072x1448", "game_normal", "game_normal"),
        ("1072x1448", "game_infinite", "game_infinite"),
        ("1072x1448", "game_2p", "game_2p"),
        ("1072x1448", "game_hint", "game_hint"),
        ("1072x1448", "victory_win", "victory_win"),
        ("1072x1448", "victory_draw", "victory_draw"),
        ("1072x1448", "victory_view", "victory_view"),
        ("1072x1448", "game_menu", "game_menu"),
        ("1072x1448", "options", "options"),
        ("1072x1448", "quick_settings", "quick_settings"),
        ("1072x1448", "dark_mode", "dark_mode"),
        ("1072x1448", "du_mode", "du_mode"),
        ("1236x1648", "pw5_infinite", "game_infinite"),
        ("600x800",   "basic_infinite", "game_infinite"),
        ("1860x2480", "scribe_normal", "game_normal"),
    ]
    for size, dir_name, script in scenes:
        d = os.path.join(FRAMES_DIR, dir_name)
        if os.path.isdir(d):
            shutil.rmtree(d)
        os.makedirs(d, exist_ok=True)
        run([
            host_exe,
            "--headless", size,
            "--script", script,
            "--seed", "20261228",
            "--dump-dir", d,
        ])
        run([sys.executable, "tools/ppm_to_png.py", d])


def build_icon() -> None:
    run([sys.executable, "tools/make_icon.py"])


def build_kindle() -> str:
    generate_embedded_font()
    zig = find_zig()
    out = os.path.join(BUILD_DIR, "kindle_tictactoe")
    fbink_ver = "v1.25.0-minimal"

    cmd = [
        zig, "cc",
        "-target", "arm-linux-musleabihf",
        "-mcpu=generic+v7a+vfp3d16",
        "-std=gnu11",
        "-O3",
        "-DNDEBUG",
        "-DFBINK_FOR_KINDLE",
        "-DFBINK_MINIMAL",
        "-D_REENTRANT=1",
        "-D_GNU_SOURCE",
        f'-DFBINK_VERSION="{fbink_ver}"',
        "-fno-common",
        "-fomit-frame-pointer",
        "-ffunction-sections",
        "-fdata-sections",
        "-Wall", "-Wextra",
        "-Wno-unused-function",
        "-Wno-sign-conversion",
        "-Wno-conversion",
        "-Wno-cast-align",
        "-Wno-implicit-fallthrough",
        "-Isrc",
        f'-DAPP_VERSION="{VERSION}"',
        f"-I{FBINK_DIR}",
        f"-I{STB_DIR}",
        *KINDLE_SRCS,
        "-static",
        "-Wl,--gc-sections",
        "-s",
        "-lm",
        "-o", out,
    ]
    run(cmd)
    size_kb = os.path.getsize(out) / 1024.0
    print(f"Built Kindle static ARMv7hf binary: {out} ({size_kb:.1f} KB)")
    return out


def copy_lf(src: str, dst: str) -> None:
    """Copy shell scripts forcing Unix LF line endings (required by Kindle BusyBox sh)."""
    with open(src, "rb") as f:
        data = f.read().replace(b"\r\n", b"\n")
    with open(dst, "wb") as f:
        f.write(data)


def package_kindle() -> None:
    build_icon()
    bin_path = build_kindle()
    docs_dir = os.path.join(DIST_DIR, "documents")
    game_dir = os.path.join(DIST_DIR, "games", "kindle-tictactoe")
    if os.path.isdir(DIST_DIR):
        shutil.rmtree(DIST_DIR)
    os.makedirs(docs_dir, exist_ok=True)
    os.makedirs(game_dir, exist_ok=True)

    shutil.copy2(bin_path, os.path.join(game_dir, "kindle_tictactoe"))
    copy_lf(os.path.join(ROOT, "kindle", "TicTacToe.sh"), os.path.join(docs_dir, "TicTacToe.sh"))
    copy_lf(os.path.join(ROOT, "kindle", "kterm_run.sh"), os.path.join(game_dir, "kterm_run.sh"))

    icon_src = os.path.join(ROOT, "kindle", "icon.png")
    if os.path.isfile(icon_src):
        shutil.copy2(icon_src, os.path.join(game_dir, "icon.png"))

    print(f"Packaged Kindle bundle ready in: {DIST_DIR}")


def build_release() -> None:
    run_tests()
    package_kindle()
    rel_dir = os.path.join(BUILD_DIR, "releases")
    os.makedirs(rel_dir, exist_ok=True)
    zip_path = os.path.join(rel_dir, f"kindle-tictactoe-v{VERSION}.zip")
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for base, _dirs, files in os.walk(DIST_DIR):
            for name in sorted(files):
                full = os.path.join(base, name)
                arc = os.path.relpath(full, DIST_DIR).replace("\\", "/")
                zf.write(full, arc)
    size_kb = os.path.getsize(zip_path) / 1024.0
    print(f"Created release archive: {zip_path} ({size_kb:.1f} KB)")


def clean() -> None:
    for d in (BUILD_DIR, DIST_DIR):
        if os.path.isdir(d):
            shutil.rmtree(d)
    print("Cleaned build/ and dist/")


def main() -> int:
    action = sys.argv[1] if len(sys.argv) > 1 else "package"
    if action == "host":
        build_host()
    elif action == "test":
        run_tests()
    elif action == "kindle":
        build_kindle()
    elif action == "package":
        package_kindle()
    elif action == "release":
        build_release()
    elif action == "icon":
        build_icon()
    elif action == "clean":
        clean()
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Compile and run the host-side test harness.

This builds the real game sources against small libctru/citro2d stubs so the
simulation, renderer geometry, WAV loader and save code can be exercised on a
desktop without the 3DS SDK.

    python tools/host_test/run.py

Set HOST_CC to choose a compiler (defaults to clang on PATH).
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build" / "host_test"
HOST = ROOT / "tools" / "host_test"


def find_compiler() -> str:
    for candidate in (os.environ.get("HOST_CC"), "clang", "clang.exe", "gcc", "cc"):
        if not candidate:
            continue
        found = shutil.which(candidate)
        if found:
            return found
    default = Path(r"C:\Program Files\LLVM\bin\clang.exe")
    if default.is_file():
        return str(default)
    sys.exit("no C compiler found; set HOST_CC")


def main() -> int:
    compiler = find_compiler()
    BUILD.mkdir(parents=True, exist_ok=True)
    save_dir = str(BUILD / "save_data").replace("\\", "/")
    audio_root = str(ROOT / "romfs" / "audio").replace("\\", "/")

    common = [
        "-std=c11",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-Wno-unused-parameter",
        "-Wno-deprecated-declarations",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-I",
        str(HOST),
        "-I",
        str(ROOT / "source"),
        f'-DAUDIO_ROOT="{audio_root}"',
        f'-DSAVE_DIR="{save_dir}"',
    ]
    if os.name == "nt":
        common.append("-DSAVE_MKDIR(p)=_mkdir(p)")

    app_main = BUILD / "app_main.o"
    subprocess.run(
        [
            compiler,
            *common,
            "-Dmain=app_main",
            "-c",
            str(ROOT / "source" / "main.c"),
            "-o",
            str(app_main),
        ],
        check=True,
    )

    binary = BUILD / ("host_test.exe" if os.name == "nt" else "host_test")
    sources = [
        ROOT / "source" / "sim.c",
        ROOT / "source" / "game.c",
        ROOT / "source" / "render.c",
        ROOT / "source" / "audio.c",
        ROOT / "source" / "save.c",
        HOST / "stub.c",
        HOST / "test_main.c",
    ]
    link_flags = [] if os.name == "nt" else ["-lm"]
    subprocess.run(
        [compiler, *common, *map(str, sources), str(app_main), *link_flags,
         "-o", str(binary)],
        check=True,
    )

    print(f"running {binary.relative_to(ROOT)}")
    return subprocess.run([str(binary)]).returncode


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Prepare the art and audio that the Nintendo 3DS build consumes.

`assets/sprites` holds the original pygame art.  The 3DS draws the game at
0.4x the 1000x600 world, so this script bakes the large scales with Lanczos
into `gfx/`, which is the directory tex3ds packs into the atlas.  Pre-scaling
removes the vertical minification aliasing that point sampling produced for
the background, floor, books and message.

It also derives:

  * solid silhouettes of each bird frame for the score flash,
  * a 48x48 SMDH icon,
  * a mono 22.05 kHz PCM16 copy of the background music (CSND needs raw PCM),
  * copied sound effects under romfs/.

Run it with a Python that has Pillow (and pygame for the Ogg conversion):

    python tools/prepare_assets.py

The generated `gfx/` files are checked in, so building the game does not
require Python.  Pass --skip-music to leave the existing music.wav untouched.
"""

from __future__ import annotations

import argparse
import array
import shutil
import sys
import wave
from pathlib import Path

try:
    from PIL import Image, ImageChops
except ImportError:  # pragma: no cover - developer convenience
    sys.exit("Pillow is required: pip install pillow")

ROOT = Path(__file__).resolve().parents[1]
SPRITES = ROOT / "assets" / "sprites"
GFX = ROOT / "gfx"
AUDIO = ROOT / "assets" / "audio"
ROMFS_AUDIO = ROOT / "romfs" / "audio"

# Final on-screen sizes.  Every atlas input is baked at the size it is drawn,
# so the GPU samples it 1:1.  The bird is rounded from 13.6x10.4 to 14x10.
SCALED_ASSETS = [
    ("background.png", "background.png", (400, 240)),
    ("floor.png", "floor.png", (800, 40)),
    ("books.png", "books.png", (32, 200)),
    ("message.png", "message.png", (74, 107)),
    ("potato_message.png", "potato_message.png", (74, 107)),
    ("bird_upflap.png", "bird_upflap.png", (14, 10)),
    ("bird_midflap.png", "bird_midflap.png", (14, 10)),
    ("bird_downflap.png", "bird_downflap.png", (14, 10)),
    ("potato.png", "potato.png", (14, 10)),
    ("logo.png", "logo.png", (44, 44)),
    ("potato.png", "potato_icon.png", (40, 31)),
]

FLASH_SOURCES = (
    "bird_upflap",
    "bird_midflap",
    "bird_downflap",
    "potato",
)

ATLAS_FILES = [
    "background.png",
    "bird_downflap.png",
    "bird_downflap_flash.png",
    "bird_midflap.png",
    "bird_midflap_flash.png",
    "bird_upflap.png",
    "bird_upflap_flash.png",
    "books.png",
    "floor.png",
    "logo.png",
    "message.png",
    "potato.png",
    "potato_flash.png",
    "potato_icon.png",
    "potato_message.png",
]

RESAMPLE = Image.Resampling.LANCZOS


def resize_rgba(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    """Lanczos resize that does not darken transparent edges.

    Pillow resamples RGBA channels independently, so transparent pixels with
    black RGB bleed into the visible edge.  Premultiplying the color channels
    by alpha before the resize, then unpremultiplying, keeps the edge colors
    correct.
    """
    rgba = image.convert("RGBA")
    alpha = rgba.getchannel("A")
    if alpha.getextrema() == (255, 255):
        return rgba.resize(size, RESAMPLE)

    red, green, blue, alpha = rgba.split()
    red = ImageChops.multiply(red, alpha)
    green = ImageChops.multiply(green, alpha)
    blue = ImageChops.multiply(blue, alpha)
    premultiplied = Image.merge("RGBA", (red, green, blue, alpha)).resize(
        size, RESAMPLE
    )

    pixels = []
    for pr, pg, pb, pa in premultiplied.getdata():
        if pa:
            pixels.append(
                (
                    min(255, pr * 255 // pa),
                    min(255, pg * 255 // pa),
                    min(255, pb * 255 // pa),
                    pa,
                )
            )
        else:
            pixels.append((0, 0, 0, 0))
    result = Image.new("RGBA", size)
    result.putdata(pixels)
    return result


def rename_legacy_sprites() -> None:
    """Normalise the upstream hyphenated names to C-friendly ones."""
    for old, new in (
        ("bird-downflap.png", "bird_downflap.png"),
        ("bird-midflap.png", "bird_midflap.png"),
        ("bird-upflap.png", "bird_upflap.png"),
    ):
        source = SPRITES / old
        target = SPRITES / new
        if source.exists() and not target.exists():
            source.rename(target)


def make_scaled_assets() -> None:
    GFX.mkdir(parents=True, exist_ok=True)
    for source_name, target_name, size in SCALED_ASSETS:
        source = SPRITES / source_name
        target = GFX / target_name
        with Image.open(source) as image:
            resized = resize_rgba(image, size)
            resized.save(target)
        print(f"wrote {target.relative_to(ROOT)} ({size[0]}x{size[1]})")


def make_flash_silhouettes() -> None:
    """Create solid silhouettes from the already scaled bird frames."""
    for frame in FLASH_SOURCES:
        source = GFX / f"{frame}.png"
        target = GFX / f"{frame}_flash.png"
        with Image.open(source) as image:
            rgba = image.convert("RGBA")
            flash = Image.new("RGBA", rgba.size, (255, 255, 0, 255))
            flash.putalpha(rgba.getchannel("A"))
            flash.save(target)
        print(f"wrote {target.relative_to(ROOT)}")


def make_icon() -> None:
    """Build a 48x48 SMDH icon out of the original logo, without stretching."""
    with Image.open(SPRITES / "logo.png") as image:
        rgba = image.convert("RGBA")
        bounds = rgba.getchannel("A").point(lambda v: 255 if v > 127 else 0).getbbox()
        if bounds:
            rgba = rgba.crop(bounds)
        scale = min(48 / rgba.width, 48 / rgba.height)
        size = (max(1, round(rgba.width * scale)), max(1, round(rgba.height * scale)))
        resized = rgba.resize(size, RESAMPLE)
        icon = Image.new("RGBA", (48, 48), (0, 0, 0, 0))
        icon.alpha_composite(resized, ((48 - size[0]) // 2, (48 - size[1]) // 2))
        icon.save(ROOT / "icon.png")
    print("wrote icon.png")


def make_music() -> None:
    """Convert the Ogg Vorbis track to a mono PCM16 WAV for CSND."""
    try:
        import pygame
    except ImportError:
        sys.exit("pygame is required to convert the music (or pass --skip-music)")

    ogg = AUDIO / "the_hero_returns.ogg"
    out = ROMFS_AUDIO / "music.wav"
    rate = 22050
    pygame.mixer.init(frequency=rate, size=-16, channels=1, buffer=1024)
    try:
        sound = pygame.mixer.Sound(str(ogg))
        raw = sound.get_raw()
        actual_rate, _fmt, channels = pygame.mixer.get_init()
    finally:
        pygame.mixer.quit()

    if actual_rate != rate:
        sys.exit(f"SDL opened the mixer at {actual_rate} Hz, expected {rate} Hz")

    # SDL_mixer happily opens a stereo device even when asked for mono.  The
    # 3DS has stereo speakers, but mono halves the RAM needed by CSND.
    if channels == 2:
        samples = array.array("h")
        samples.frombytes(raw)
        mono = array.array("h", [0]) * (len(samples) // 2)
        for index in range(len(mono)):
            mono[index] = (samples[2 * index] + samples[2 * index + 1]) // 2
        raw = mono.tobytes()
        channels = 1
    elif channels != 1:
        sys.exit(f"unsupported mixer channel count: {channels}")

    with wave.open(str(out), "wb") as wav:
        wav.setnchannels(channels)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(raw)
    print(f"wrote {out.relative_to(ROOT)} ({len(raw) / (rate * 2):.1f}s)")


def copy_sfx() -> None:
    for name in ("wing.wav", "hit.wav", "point.wav"):
        shutil.copy2(AUDIO / name, ROMFS_AUDIO / name)
        print(f"wrote romfs/audio/{name}")


def verify_atlas_inputs() -> None:
    missing = [name for name in ATLAS_FILES if not (GFX / name).is_file()]
    if missing:
        sys.exit("missing atlas inputs: " + ", ".join(missing))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skip-music", action="store_true")
    args = parser.parse_args()

    SPRITES.mkdir(parents=True, exist_ok=True)
    ROMFS_AUDIO.mkdir(parents=True, exist_ok=True)

    rename_legacy_sprites()
    make_scaled_assets()
    make_flash_silhouettes()
    make_icon()
    copy_sfx()
    if not args.skip_music:
        make_music()
    verify_atlas_inputs()
    print("assets ready")


if __name__ == "__main__":
    main()

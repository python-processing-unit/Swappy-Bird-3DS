# Swappy Bird 3DS

A C rewrite of [Swappy Bird](https://github.com/python-processing-unit/Swappy-Bird) for the
Nintendo 3DS, built with devkitPro, libctru and citro2d.  The original is a
pygame Flappy Bird variant with a 1000x600 playfield, randomized bookshelf
pipes, a speed ramp, screen-flip curses and keyboard cheat codes.  All of that
is preserved here.

The top screen shows the game scaled to 400x240 (the world keeps its original
1000x600 coordinates) and is rendered for both eyes.  The score overlay is
closest in 3D, the bird, books and floor sit between it and the background,
and the background itself stays at the screen plane.  The bottom screen shows
the score, the controls, the active cheats, and the title art.

## Building

You need devkitPro with the 3DS development packages:

```sh
pacman -S 3ds-dev
```

Then, from this directory:

```sh
make
```

The devkitPro Docker image works too:

```sh
docker run --rm -v "$PWD":/work -w /work devkitpro/devkitarm make
```

This produces `Swappy-Bird.3dsx` and `Swappy-Bird.smdh`.  Copy the `.3dsx` to
`sdmc:/3ds/` and launch it from the Homebrew Launcher.  `make clean` removes
the build directory and the generated sprite atlas.

The build uses the standard devkitPro Makefile layout.  `gfx/*.png`, which are
pre-scaled from `assets/sprites`, are packed into `romfs/gfx/sprites.t3x` by
`tex3ds`, which also writes `build/sprites.h` describing the atlas indices.
No Python or external image tools are needed to build: the generated art and
audio are checked in.

GNU make 4.3 or newer is required (the sprite-atlas rule is a grouped target).
The make shipped with devkitPro qualifies.

## Automated builds

Every push to `master` builds the game in GitHub Actions with the
`devkitpro/devkitarm` container and publishes the result as a release tagged
`build-<run number>`, marked latest.  Each release carries
`Swappy-Bird.3dsx`, `Swappy-Bird.smdh`, a `Swappy-Bird-3ds.zip` holding both,
and `SHA256SUMS.txt` with their checksums.  The workflow lives in
`.github/workflows/build-and-release.yml`; its container tag is pinned, so bump
`devkitpro/devkitarm:20260610` to move to a newer toolchain.

## Controls

| Input | Action |
| --- | --- |
| A, D-pad Up, or tap the bottom screen | Flap / start the round |
| START | Pause and resume |
| SELECT | Quit |
| Y (title screen only) | Open the cheat-code keyboard |

## Cheat codes

The pygame version listened for typed characters on the title screen.  The 3DS
has no hardware keyboard, so press Y and enter one of these codes in the
software keyboard.  Matching is case-insensitive and looks anywhere in the
typed string.

**Warning: spoilers ahead**

| Code | Effect |
| --- | --- |
| `FAST` | Game speed 35 and a 120px pipe gap |
| `MONO` | Grayscale (monochrome) rendering (implemented with citro2d's luma tint) |
| `POTATO` | Potato bird, potato start art, and a potato title |

Cheats are cleared when a round ends, matching the Python version, which
creates a new `Game` object after every game over.

## What is faithful, and what changed

Ported one-to-one:

- 1000x600 world coordinates and all tuning constants: gravity 2.5, initial
  and flap speed 20, game speed 15, 150px gap, 80px pipes, 100..300px random
  sizes.  The flap impulse stays at 20 as the scroll rate ramps up, matching
  the original's separate `game.speed` and `game.game_speed`.
- Two pipe pairs, two ground segments, the title-screen floor recycling quirk,
  and the speed-up every 7 points (capped at 36, gap shrinking by 2).
- Bird animation timing and the 30ms score flash.
- Screen flipping after pipe despawns: horizontal every 7, vertical every 14.
- Score colour logic, high-score persistence, and the post-100 prompt.
- Pixel-perfect collisions with the alpha masks of the bird and the books.

Platform adaptations:

- The game runs on a fixed 60Hz step instead of measuring the desktop refresh
  rate.
- SAPI text-to-speech in the pygame version has no 3DS equivalent.  The
  "You are warned" banner and the hit/wing stinger are still there.
- Cheat codes use the software keyboard (Y) instead of typed keys.
- The game-over screen holds for up to 2.5 seconds (A or tap skips it after
  0.6 seconds) instead of immediately constructing a new game.
- The high-score label is right-aligned on the 400px screen.  The pygame
  layout drew it at x=825 in a 1000px world, which ran off the right edge.
- The window caption and icon became the SMDH title/icon and the bottom-screen
  header.
- Audio uses CSND rather than NDSP.  NDSP requires a dumped DSP firmware
  (`dspfirm.cdc`) and stays silent without it, which is the usual situation in
  emulators and on installs that never ran a DSP dumper.  CSND needs no
  firmware and is supported by 3DS hardware and by Azahar/Citra.  CSND is mono
  per channel, so stereo WAVs are downmixed at load time.  The music is a mono
  22.05 kHz PCM16 WAV because CSND plays raw PCM.
- The big sprites are pre-scaled with Lanczos and drawn 1:1, and every sprite
  position is snapped to a whole screen pixel.  No runtime filtering blurs the
  scene; the antialiasing is baked into the atlas.

The high score is stored at `sdmc:/3ds/Swappy-Bird/SAVE.txt` as a plain
decimal number.  If the SD card is unavailable the game still runs, it just
cannot persist the score.

## Image scaling and filtering

The source art is authored for a 1000x600 world, but the top screen is
400x240.  Scaling those textures down every frame with point sampling was the
main source of jagged edges.  `tools/prepare_assets.py` bakes the large
conversions with Lanczos into `gfx/`, which is what `tex3ds` packs:

| Asset | Source | Atlas input |
| --- | ---: | ---: |
| background | 288x512 | 400x240 |
| floor | 336x112 | 800x40 |
| books | 52x320 | 32x200 |
| message, potato message | 184x267 | 74x107 |
| bird frames and potato | 34x26 | 14x10 (drawn at 14x10) |
| logo | 136x136 | 44x44 |
| potato icon | 34x26 | 40x31 |

Transparent images are resized with premultiplied alpha so their edges do not
darken.  The flash silhouettes are generated from the pre-scaled bird alpha.
The atlas is packed with a 1px transparent border and keeps citro3d's default
nearest sampling.  `render.c` snaps every sprite to a whole screen pixel, so
the 1:1 art is sampled exactly and the Lanczos edges stay sharp.  The score
and other text still use the system font's linear filtering, which is
independent of the atlas.  The collision masks still come from the original
34x26 bird and 52x320 books, because collisions live in world space.

## Stereoscopic 3D

The top screen is rendered twice, once for each eye.  `render_frame()` reads
`osGet3DSliderState()` and applies up to 6 screen pixels of total separation
to the closest layer, split evenly between the two eyes:

| Layer | Contents | Depth | Separation at full slider |
| --- | --- | ---: | ---: |
| Overlay | score, high score, pause and game-over text | 0.8 | 6 px total |
| Foreground | bird, books, floor, start message | 0.5 | 3 px total |
| Background | background image | 0.2 | 0 px |

citro2d's depth test is `GPU_GEQUAL`, so the larger depth values are nearer.
The background therefore stays at the screen plane, the foreground floats in
front of it, and the score overlays float in front of the foreground.  The
parallax is applied after the horizontal flip effect, so the layers keep their
relative depth when the screen flips.  Eye-adjusted positions are snapped to
whole pixels like the rest of the sprite drawing, so the stereo layers stay
crisp.  At slider zero both eyes receive identical images, so 2D mode and
emulators without 3D look exactly like the old flat build.  The bottom screen
is single-pass and has no 3D.

## No sound?

The title screen is intentionally silent.  Music starts when a round begins,
and the wing, point and hit effects play during the round.

The port uses CSND rather than NDSP specifically to avoid the DSP firmware
requirement.  NDSP needs `sdmc:/3ds/dspfirm.cdc`, which is not shipped with
the game; without it, NDSP homebrew is silent in Azahar/Citra and on consoles
that never ran a DSP dumper.  CSND needs no firmware and works in Azahar,
Citra and on hardware.

If there is still no sound, check the emulator's volume.  In Azahar, Ctrl+M
toggles mute.

## Collision masks

`pygame.mask` collision is reproduced with masks baked into
`source/collision_data.h`.  The bird masks are 34x26 and come straight from
each frame's alpha channel.  The books mask is 80x500, sampled from the
52x320 texture with the same nearest-neighbour mapping that
`pygame.transform.scale` uses.  `pygame.mask.from_surface` treats alpha above
127 as solid, so the generator does the same.  The floor is fully opaque in
the source art, so ground collision only needs the lowest solid bird row.

Regenerate the header after changing the art:

```sh
python tools/gen_collision.py
```

## Assets and tools

- `tools/prepare_assets.py` pre-scales the large art into `gfx/`, creates the
  four yellow flash silhouettes, the 48x48 SMDH icon, the copied sound effects
  under `romfs/audio/`, and the mono music WAV.  Requires Pillow and pygame;
  the results are checked in.
- `tools/gen_collision.py` rebuilds `source/collision_data.h` from the original
  `assets/sprites` alpha channels.
- `tools/host_test/` builds the real game sources against stub libctru and
  citro2d headers, then runs checks for physics, scoring, the speed cap, pipe
  recycling, screen flips, cheats, round flow, collision masks, renderer
  geometry, stereo layer separation and depth bands, the WAV loader and the
  save file.
- `assets/` holds the original sprites and audio from the pygame project.
  `gfx/` holds the pre-scaled atlas inputs generated from them.

The host harness is a development aid, not a replacement for testing on
hardware:

```sh
python tools/host_test/run.py
```

It needs a desktop C compiler (`clang` or `gcc`) and the real assets under
`romfs/audio/`.  The 3DS build itself requires devkitPro and has to be run on a
console or emulator.

## Source layout

| File | Purpose |
| --- | --- |
| `source/main.c` | libctru setup, input mapping, software keyboard, main loop |
| `source/sim.c` | Platform-independent simulation: physics, pipes, scoring, collisions |
| `source/game.c` | Round state machine, pause, game over, audio/save triggers |
| `source/render.c` | citro2d drawing for both screens |
| `source/audio.c` | CSND WAV playback, mono downmix, and looping music |
| `source/save.c` | SD-card high score |
| `source/collision_data.h` | Generated pixel masks |

`sim.c` does not include any 3DS headers, which keeps the gameplay testable on
a desktop.

## Credits and licenses

Swappy Bird is released under the Unlicense and is derived from a game under
the MIT license.  The original code is copyright (c) 2019 Leonardo Marques;
see `MIT.license` and `Unlicense.license`.

The C port in this repository is released under the Unlicense as well.

The background music is "The Hero Returns" by Cal McEachern, licensed under
CC-BY 3.0:
<https://opengameart.org/content/the-hero-returns-boss-battle-loop>.
It is redistributed here as a converted PCM copy for the 3DS port. The
conversion is not endorsed by the author.

See `COPYING.txt` for the original project's licensing summary.

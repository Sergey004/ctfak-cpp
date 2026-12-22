# ctfak-cpp

**C**lick**T**eam **F**usion **A**rmy **K**nife — clean-room C++20 reimplementation.

A tool for decompiling and dumping assets of games built with Clickteam Fusion 2.5,
Multimedia Fusion 1.5 and Fusion 3 runtime files (`.exe`, `.ccn`, `.dat`, `.bin`, `.apk`).

This project is an **independent, from-scratch implementation** of the Clickteam Fusion
runtime file format. It was written in C++ following the clean-room approach: the format
was studied from publicly available reverse-engineering references and recorded in
[`docs/FORMAT_NOTES.md`](docs/FORMAT_NOTES.md); the implementation was then written from
that document. No source code was copied from any existing tool. It is functionally
inspired by CTFAK 2.0 (C#) but shares no code with it.

## Features

- **Containers**: Windows EXE (PE section scan + pack data), raw CCN/DAT/BIN, APK (ZIP)
- **Encryption**: standard CF 2.5 state-chunk encryption (key derivation from app
  metadata, RC4-like stream transform)
- **Compression**: zlib (modern `[size][zlib]` and legacy `[optional size] [zlib]`
  framings), LZ4 block decoder for 2.5+ images
- **Formats**: MMF 1.5, CF 2.0/2.5 (normal + 2.5+ object banks), Fusion 3, Android
- **Banks**: images (all graphic modes incl. 15/16/24/32-bit + alpha planes + colour-key),
  sounds (WAV/OGG/MP3/IT/XM/MOD/S3M sniffing), fonts (LOGFONT + TTF), music
- **Objects**: active, backdrops, text, counters, movements (all built-in types),
  animations, alterable values/strings, extensions, shaders
- **Events**: full condition/action parsing with parameter dispatch, expression tokens,
  qualifiers, the `MultipleVariables` de-obfuscation expansion and action/condition
  number fix-ups
- **Tools** (the "plugin" equivalent):
  - *Dump Everything* — runs all three dumpers
  - *Image Dumper* — every image to PNG (RGBA, transparency preserved)
  - *Sound Dumper* — sounds with magic-byte extension sniffing
  - *Packed Data Dumper* — binary files + pack data sorted by type
  - *Sorted Image Dumper* — images organised by frame/object/animation/direction,
    with `[UNSORTED]` mirrors and a `[~Lost and Found~]` folder
  - *Chunk Trace* — every chunk's processed payload written to `CHUNK_TRACE/`
  - *Export Structure as JSON* — application structure (app header, objects with all
    properties, frames with instances/layers/effects) and the **complete event program**
    (conditions, actions, parameters, expressions) as JSON
  - *Frame Layout Renderer* — rebuilds how every frame looks at start: composites
    all sprites at their stored `(x, y)` positions (hotspots applied) into PNGs,
    plus a wireframe PNG (object boxes, cyan hotspot crosshairs, two-line
    `[name] X|Y` + `img: <handle>.png` labels linking every sprite to the file the
    Image Dumper writes, 100 px coordinate grid with rulers — embedded bitmap font,
    no dependencies) and an exact placement table `.txt` per frame (includes a
    "dump file" column)
  - *Frame Runtime Renderer* — a separate **frame-start runtime viewport** into
    `FrameRuntime/`: uses `windowWidth/windowHeight` instead of the full editor
    world, honors layer/object visibility and `DoNotCreateAtStart`, selects the
    initial movement direction, applies hotspots, RGB coefficients, solid or
    gradient Quick Backdrops, and the CTF inverse transparency coefficient
    (`0 = opaque`, `255 = invisible`). No grid, wireframe or debug font is drawn.
    Each PNG has a text report naming unsupported text/TTF and custom HWA cases.
    **Perspective** extensions use their serialized 28-byte EDATA: width,
    height, zoom, effect and direction. Only the proven **PANORAMA/HORIZONTAL**
    mode (`effect=0`, `direction=0`) is applied after its composed layer, using
    the same CPU parabola as the game port (`curve=4`). This covers the exact
    per-game variants (FNAF1 1324x754/300, FNAF2 1024x768/200, FNAF3
    1048x790/150, SL/UCN/World variants). Other effect/direction modes and
    custom HWA shaders remain explicitly reported instead of being guessed.
    The renderer then evaluates **Start of Frame / always event groups** once:
    counters (with serialized initial values), alterables, show/hide, positions,
    animation selection, and event-set alpha coefficients are applied to the
    first-tick state. Group selection is per-instance; unsupported groups fail
    closed and are reported rather than partially modifying state. Input, timer
    and audio-state conditions (key pressed/released, mouse clicks/over,
    "after/every N", player controls, sample playing) are **deterministic at
    the first tick**: FALSE while not negated, TRUE when negated — the faithful
    no-input/no-elapsed-timer answer, which un-skips ~2.7k groups across the
    seven dumped games (unsupported groups 5912 -> 3241). Active condition
    (2,-2) is **"animation N has finished playing"**, NOT "animation == N" —
    the earlier misreading fired mid-game UI chains at tick 0 (FNAF2's office
    showed Mangle because the monitor-flip restore chain set viewing=9). This
    is still **not** a full CTF VM: timer ticks, scroll ticks, audio and other
    custom HWA shaders are reported, and TTF text is not rasterized.
    Active condition **(2,-4) is "collision with another object"** and is now
    evaluated honestly: the serialized first tick has positions, so the
    evaluator computes a real AABB overlap between the owner instances and the
    target instances (instance x/y plus the start image's size/hotspot — the
    same anchor the renderer draws at). FNAF4 builds its whole position system
    on it ("plushtrap" collides with the "in chair"/"hall stage N" zone
    objects; FNAF2's "your view" collides with "paper pals" as the camera
    visibility test). Active condition **(2,-16) is the Y-position compare**
    (the mirror of the X compare -17): FNAF3's "hitbox" tests its Y against
    the player's Y +/- 384, "top jaw" tests Y 0/-710, the blueprint-mode
    "scroll" tests the Y band 540..1620. The expression operand
    **`Object(info=N, list=I, num=80)`** (the object's alterable value I —
    3867 references in the dumps, e.g. FNAF4's AI level
    `Object(info=56, list=0, num=80)`) is evaluated as well. The other object
    slots (81/82/1/11/...) and the remaining unproven Active conditions
    (-32/-23/-7/-22/-8/-3/-1) still fail closed and are reported.
  - *Events Listing* — the complete event program (conditions/actions) of every
    frame as a human readable text listing in the Fusion event-grid style:
    `ON`/`DO` lines with resolved object names, condition/action numbers, raw
    flags, and all parameters described (timers in seconds, virtual key names,
    zones, colours, expressions, samples, positions...) — per frame plus a
    combined `ALL_EVENTS.txt`
- Zero GUI dependencies and **no build-time libraries**: zlib is located and
  loaded at runtime (see below), everything else is self-contained.

## Building

Requirements: a C++20 compiler (GCC 11+/Clang 13+/MSVC 2022) and CMake 3.16+.
**No external libraries are required to build** — mirroring the original
tool's distribution model, zlib is loaded at runtime:

- **Windows**: the executable looks for `zlibwapi.dll` (the official prebuilt
  zlib DLL — the same one the original ships in its `ctfakrequirements.zip`),
  then `zlib1.dll`. Just drop the DLL next to `ctfak-cpp.exe`.
- **Linux / macOS**: `libz.so.1` / `libz.dylib` from the system runtime is
  used (present on virtually every distribution).
- Any platform: set the `CTFAK_ZLIB_DLL` environment variable to a full path
  to override the search.

If you prefer classic compile-time linking (e.g. inside a container that ships
zlib dev headers), configure with `-DCTFAKPP_LINK_ZLIB=ON` instead.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Executables: `build/ctfak-cpp` (the tool) and `build/ctfak-tests` (unit tests).

## Usage

Interactive (like the original tool):

```
$ ./ctfak-cpp
Game path: game.exe
Parameters: -noevnt
...
Select tool:
0. Exit ctfak-cpp
1. Dump Everything
2. Image Dumper
...
```

Command line:

```
ctfak-cpp -path <file> -parameters "<params>" [-tool "<tool name>"] [-closeonfinish] [-dumps <dir>]
ctfak-cpp <file>                       # positional path, no parameters
```

Parameters (mirroring the original semantics where applicable):

| Parameter | Effect |
|---|---|
| `-noimg` | skip the image bank |
| `-nosounds` | skip the sound bank |
| `-noevnt` | skip event parsing |
| `-onlyimages` | read only image-related chunks |
| `-excludeframe(N)` | skip frame index N |
| `-f1.5` / `-android` / `-f3` | force the game type |
| `-sorteddumpstrings` | dump text paragraphs in the Sorted Image Dumper |
| `-verbose` | log every chunk while reading |

All dumps go to `Dumps/<game name>/` (override with `-dumps`).

Game-file-free subcommands (no EXE/CCN involved):

```
ctfak-cpp modpack <mod-folder>                  # build <game>_<label>.pak from manifest.json
ctfak-cpp pakdiff [--json] <base.pak> <mod.pak> # asset-by-asset SHA-256 diff
```

See [`docs/MODPACK.md`](docs/MODPACK.md) for the mod manifest format
and the diff report.

## Tests

```bash
cd build && ctest --output-on-failure
# or directly:
./ctfak-tests
```

The suite covers zlib round-trips, the LZ4 block decoder (incl. overlapping matches and
extended lengths), the CF 2.5 key derivation and stream transform (known-answer vectors
cross-checked against an independent implementation), PNG encoding (structure + pixel
round-trip), JSON output and the binary reader.

An end-to-end check is available: `scripts/gen_test_ccn.py` builds a synthetic CF 2.5
`.ccn` file; loading it and running every tool exercises the whole pipeline.

## Real-game validation

Versions 1.2.0–1.3.0 were validated against the original **Five Nights at Freddy's**
standalone EXE (Clickteam Fusion 2.5, build R284, PAMU/unicode, 231 MB): all eight tools
complete with zero errors and zero warnings, dumping 605 PNG images, 52 sounds and
8 packed files, and parsing all 17 frames with their full event scripts (conditions,
actions, parameters, expressions) into JSON. See `docs/FORMAT_NOTES.md` §8 for the two
real-data defects this uncovered and fixed (EXE entry-point PE offset; event
condition/action size prefixes).

The *Frame Layout Renderer* (new in 1.3.0) rebuilds every FNaF screen from the binary
alone — title menu, office map, paycheck screen — placing all 147 sprites at their
exact stored positions in ~2 seconds. The rendered title screen even reproduces the
original's animated static overlay, because authored instance order is the true
z-order.

## Layout

```
src/core/      binary IO, crypto, zlib/LZ4, settings, logging
src/format/    chunk stream, containers, banks, objects, frames, events
src/io/        PNG / JSON / WAV writers
src/plugins/   FusionTool implementations (the "plugins")
src/util/      APK (ZIP) reader, helpers, sound extension sniffing
tests/         unit tests
docs/          FORMAT_NOTES.md — the clean-room interface document
```

## License

AGPL-3.0 — see [LICENSE](LICENSE).

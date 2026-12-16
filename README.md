# ekrixi

## Requirements

- CMake 3.25+, Ninja, a C++20 compiler, Git
- Windows: run from a Visual Studio developer prompt
- macOS: Xcode command line tools
- Linux (Debian/Ubuntu), system packages for the vcpkg builds:

```sh
sudo apt install build-essential git curl zip unzip tar pkg-config ninja-build \
    autoconf autoconf-archive automake libtool libltdl-dev bison flex python3-venv python3-jinja2 \
    libx11-dev libxcursor-dev libxft-dev libxext-dev libxrandr-dev libxi-dev libxfixes-dev libxrender-dev \
    libxtst-dev libwayland-dev wayland-protocols libxkbcommon-dev libegl1-mesa-dev \
    libgl1-mesa-dev libudev-dev libasound2-dev
```

## Build

```sh
git submodule update --init
./external/vcpkg/bootstrap-vcpkg.sh      # Windows: .\external\vcpkg\bootstrap-vcpkg.bat
cmake --preset debug                     # first run builds all dependencies
cmake --build --preset debug
./build/debug/ekrixi
```

To package a signed build for other Macs, see
[Releasing for macOS](docs/macos-release.md).

### Tests

```sh
ctest --preset debug                     # after building
```

Unit tests use Catch2 and live in `tests/`. They cover code that needs no window
or GPU. `ship` does not build them.

### Presets

`debug` and `release` include the ImGui debug overlay (collapsible window with
renderer, frame, camera and mesh info). `ship` is `release` without it
(`EKRIXI_DEBUG_OVERLAY=OFF`). `relwithdebinfo` is optimized with debug info and
the overlay; use it for profiling and performance testing, since `debug` is
unoptimized. `profile` is `relwithdebinfo` instrumented for Tracy (no tests).

### Profiling with Tracy

[Tracy](https://github.com/wolfpld/tracy) shows each frame as a timeline across
the main and worker threads.

```sh
cmake --preset profile && cmake --build --preset profile
./build/profile/ekrixi
```

Connect with the Tracy viewer, version **0.15.0** (it must match the client).
Windows binaries are on the
[release page](https://github.com/wolfpld/tracy/releases/tag/v0.15.0); on Linux
and macOS, build `profiler/` from the `v0.15.0` tag.

- Data is buffered from launch until a viewer connects, so startup is captured,
  and memory grows while no viewer is connected.
- The client listens on all interfaces and announces itself on the local
  network. Set `TRACY_ONLY_LOCALHOST=1` to accept local connections only.
- Context switch and sampling data need elevated privileges; see system tracing
  in the Tracy manual.

### Sanitizers (Linux, macOS)

Builds with AddressSanitizer and UBSan. Leak detection is off because graphics
drivers and D-Bus report leaks of their own.

```sh
cmake --preset sanitize
cmake --build --preset sanitize
ASAN_OPTIONS=detect_leaks=0 ./build/sanitize/ekrixi
ctest --preset sanitize
```

## Adding blocks

Blocks are data, not code. Drop a 16x16 PNG into `assets/textures/blocks/` and a
`<name>.json` into `assets/blocks/`, then rebuild:

```json
{ "textures": { "top": "grass_top", "bottom": "dirt", "side": "grass_side" } }
```

Face keys, most specific first: `east` (+X), `west` (-X), `top`, `bottom`,
`north` (+Z), `south` (-Z), then `side` (all four horizontal faces), then `all`.
A texture name is the PNG's file name without the extension. Block ids are
assigned at startup in file name order, so they are not stable between runs
that add or remove blocks.

Blocks are opaque and solid unless the file says `"opaque": false` (see-through,
like water) or `"solid": false` (the player walks through it).
`"shape": "hex"` draws a hexagonal prism instead of a cube (the tree trunk):
its sides use the `east`/`side` texture and its ends `top` and `bottom`, and
it never hides the faces of its neighbours. `"hand_breakable": false` makes a
block that holding the left button does nothing to.
`"crown": {"bark": "log_side", "leaves": "leaves"}` grows branches and
leaves (neither is a block) from the top of a column of the block, using those
two textures.

## Controls

W/A/S/D walk, Space jump, mouse to look. Tab releases the mouse (to use the
debug overlay) and captures it again. Hold the left button on a block for a
second to break it: it cracks, flies apart, and leaves a small spinning copy
that goes into your inventory when you walk up to it (it despawns after five
minutes). The inventory starts empty. Right click places the selected hotbar
block on the face you look at, using one up; 1-9 or the mouse wheel select the
hotbar slot (walking only). E opens the inventory (36 slots, stacks of 64; the
bottom row is the hotbar): drag a stack onto another slot to move, merge or
swap. E or Esc closes it. Esc otherwise pauses. The overlay's "Fly camera"
checkbox switches to the free-fly camera: W/S/A/D move, Space/E up, Ctrl/Q down,
Shift fast, hold the right mouse button to look.

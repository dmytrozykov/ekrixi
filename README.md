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
unoptimized.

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

## Controls

W/A/S/D walk, Space jump, mouse to look. Tab releases the mouse (to use the
debug overlay) and captures it again. Left click breaks the block under the
crosshair (hold to repeat), right click places the selected hotbar block on the
face you look at; 1-9 or the mouse wheel select the hotbar slot (walking only).
Esc quits. The overlay's "Fly camera"
checkbox switches to the free-fly camera: W/S/A/D move, Space/E up, Ctrl/Q down,
Shift fast, hold the right mouse button to look.

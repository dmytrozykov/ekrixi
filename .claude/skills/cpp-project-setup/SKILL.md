---
name: cpp-project-setup
description: >
  Build setup and tooling conventions for ekrixi (C++20, CMake presets, vcpkg, clang-format,
  clang-tidy). Use when adding a source file, module, dependency, preset, shader or asset,
  changing CMake or CI, setting up unit tests, or checking a change before commit.
---

<!--
Adapted for ekrixi from cpp-project-setup in https://github.com/MehdiJenab/my-skills
MIT License, Copyright (c) 2026 Mehdi Jenab

Permission is hereby granted, free of charge, to any person obtaining a copy of this software
and associated documentation files (the "Software"), to deal in the Software without
restriction, including without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
-->

# ekrixi build and tooling

The project is already set up. Extend it as it is. Do not re-scaffold, and do not add new
tooling (Makefile, pre-commit, FetchContent, coverage gates) unless asked.

## Fixed choices

- C++20, no compiler extensions. CMake 3.25+ with Ninja.
- Must build on Linux (GCC/Clang), Windows (MSVC) and macOS.
- Dependencies come from vcpkg manifest mode (`external/vcpkg` submodule).
- Warnings: `-Wall -Wextra -Wpedantic`, or `/W4` on MSVC. Not warnings-as-errors for C++
  (shaders are).

## Layout

Layering, lowest first: `core` <- `render` <- `app`. Never depend upward.

| Target | Path | Holds |
|---|---|---|
| `ekrixi_core` | `src/core` | types, window, application loop, input; no rendering |
| `ekrixi_render` | `src/render` | everything that talks to the graphics API |
| `ekrixi_game` | `src/app/src/world`, `src/app/src/gameplay` | blocks, chunks, generation, streaming; inventory, break timing, dropped items (Jolt Physics, private to this library). CPU only, does not link `ekrixi_render` |
| `ekrixi_world_renderer` | `src/app/src/world_renderer` | chunk meshing, mesh jobs, GPU resources and draw submission for the world |
| `ekrixi` | `src/app` | player, UI, debug overlay, entry points |

Each target has `include/` (public headers) and `src/`, and its own `CMakeLists.txt`.

## Common changes

- **Source file:** add it to the target's `add_library` / `add_executable` list by hand.
  Platform-specific files go in the `CMAKE_SYSTEM_NAME` branches.
- **Target:** keep the MSVC / non-MSVC warning block the other targets use, and
  `add_subdirectory` it in layer order.
- **Dependency:** add it to `vcpkg.json`, `find_package(... CONFIG REQUIRED)`, then link it
  `PRIVATE` unless its types appear in public headers. Add Linux system packages to both
  `README.md` and `.github/workflows/ci.yml`. Patched ports live in `ports/`.
- **Shader:** add `shaders/{vs,fs,cs}_<name>.sc`; CMake finds and embeds it. Declare new
  attributes in `shaders/varying.def.sc`.
- **Block or UI asset:** drop it into `assets/`; no CMake edit needed (see `README.md`).

## Presets

`debug`, `release`, `relwithdebinfo` (profiling), `ship` (no debug overlay), `sanitize`
(ASan + UBSan, not on Windows). Each builds into `build/<preset>/`.

Code behind the overlay must still build with `EKRIXI_DEBUG_OVERLAY=OFF` (check with `ship`).

```sh
git submodule update --init
./external/vcpkg/bootstrap-vcpkg.sh
cmake --preset debug && cmake --build --preset debug
```

## Check before commit

CI runs these (formatting and clang-tidy use LLVM 21):

```sh
git ls-files '*.cpp' '*.hpp' | xargs clang-format --dry-run -Werror
cmake --build --preset debug
ctest --preset debug
jq -r '.[].file' build/debug/compile_commands.json | grep -F "$(pwd)/src/" |
  xargs clang-tidy -p build/debug --quiet --warnings-as-errors='*'
```

`git ls-files` skips untracked files, so `git add` new files first.

For memory or lifetime changes, also run the game under sanitizers:

```sh
cmake --preset sanitize && cmake --build --preset sanitize
ASAN_OPTIONS=detect_leaks=0 ./build/sanitize/ekrixi
```

Style is defined by `.clang-format` (Allman, 80 columns, braces always) and `.clang-tidy`
(`CamelCase` types, `camelBack` functions, `m_` private members, `k` constants). Read those
files rather than restating or overriding them.

## Unit tests

Catch2 v3, in `tests/`, run with `ctest --preset debug` (also `sanitize`). `ship` does not
build them. CI runs them on all three platforms.

- Add the test file to `tests/CMakeLists.txt`.
- Tests must not need a window or GPU. `raycast` against loaded chunks, the renderer and UI are
  not covered.
- Code in the `ekrixi` executable cannot be linked by tests. World and gameplay code is in the
  `ekrixi_game` library, meshing in `ekrixi_world_renderer`; move other code into it before testing it.
- Block fixtures are in `tests/fixtures/blocks/`.

Do not claim a change is tested unless a test exercises it.

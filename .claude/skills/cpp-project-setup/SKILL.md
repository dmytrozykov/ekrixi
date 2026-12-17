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

Layering, lowest first; never depend upward. The engine never includes game code.

| Target | Path | Holds |
|---|---|---|
| `engine_core` | `engine/core` | types, window, application loop, input; no rendering |
| `engine_jobs` | `engine/jobs` | the shared worker threads (`JobSystem`) |
| `engine_physics` | `engine/physics` | Jolt Physics (public) and its process-wide setup |
| `engine_render` | `engine/render` | everything that talks to the graphics API |
| `game_content` | `game/content` | block and item definitions, registries loaded from `assets/` |
| `game_world` | `game/world` | chunks, generation, streaming. CPU only |
| `gameplay` | `game/gameplay` | inventory, crafting, break timing, dropped items (links `engine_physics` privately). CPU only |
| `game_world_renderer` | `game/world_renderer` | chunk meshing, mesh jobs, GPU resources and draw submission for the world |
| `game_settings` | `game/settings` | player options and key bindings |
| `game_ui` | `game/ui` | RmlUi menus and HUD; queues commands, never includes the app |
| `ekrixi` | `game/app` | player, debug overlay, entry points |

`game_content`, `game_world` and `gameplay` never link `engine_render`. Each directory has
its own `CMakeLists.txt`, `include/` and `src/`. Libraries put public headers in
`include/<module>/`; `engine/core` groups them by topic (`core/`, `controls/`, `platform/`) and
the `ekrixi` executable keeps its own at the `include/` root.

## Common changes

- **Source file:** add it to the target's `add_library` / `add_executable` list by hand.
  Platform-specific files go in the `CMAKE_SYSTEM_NAME` branches.
- **Target:** keep the MSVC / non-MSVC warning block the other targets use, and
  `add_subdirectory` it in layer order.
- **Dependency:** add it to `vcpkg.json`, `find_package(... CONFIG REQUIRED)`, then link it
  `PRIVATE` unless its types appear in public headers. Add Linux system packages to both
  `README.md` and `.github/workflows/ci.yml`. Patched ports live in `ports/`.
- **Shader:** add `{vs,fs,cs}_<name>.sc` to `shaders/` (game) or `engine/render/shaders/`
  (ImGui, RmlUi); CMake finds and embeds it. Declare new attributes in that directory's
  `varying.def.sc`.
- **Block or UI asset:** drop it into `assets/`; no CMake edit needed (see `README.md`).

## Presets

`debug`, `release`, `relwithdebinfo` (profiling), `profile` (Tracy), `ship` (no debug overlay), `sanitize`
(ASan + UBSan, not on Windows). Each builds into `build/<preset>/`.

Code behind the overlay must still build with `EKRIXI_DEBUG_OVERLAY=OFF` (check with `ship`).

```sh
git submodule update --init
./external/vcpkg/bootstrap-vcpkg.sh
cmake --preset debug && cmake --build --preset debug
```

## Check before commit

CI runs these (formatting and clang-tidy use LLVM 21). While implementing a feature, give
clang-tidy only the changed files (for a changed header, a `.cpp` that includes it); CI checks
the whole tree.

```sh
git ls-files '*.cpp' '*.hpp' | xargs clang-format --dry-run -Werror
cmake --build --preset debug
ctest --preset debug
jq -r '.[].file' build/debug/compile_commands.json | grep -F -e "$(pwd)/engine/" -e "$(pwd)/game/" |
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
- Code in the `ekrixi` executable cannot be linked by tests. Content, world and gameplay code
  is in `game_content`, `game_world` and `gameplay`, meshing in `game_world_renderer`; move other
  code into a library before testing it.
- Block fixtures are in `tests/fixtures/blocks/`.

Do not claim a change is tested unless a test exercises it.

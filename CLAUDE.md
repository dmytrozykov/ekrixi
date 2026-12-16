# ekrixi

C++20 voxel game. SDL3, bgfx, ImGui, RmlUi; dependencies via vcpkg manifest mode.
Load the `cpp-project-setup` skill before changing CMake, CI, dependencies or presets.

## Layering

`core` <- `render` <- `app`. In `app`: the `ekrixi_game` library (CPU only, never includes `render`; world data,
generation and streaming in `src/app/src/world`, inventory, block breaking and drops with Jolt Physics in
`src/app/src/gameplay`), then `ekrixi_world_renderer` (`src/app/src/world_renderer`: meshing and GPU resources),
then the `ekrixi` executable. Never depend upward.
Must build on Linux, Windows (MSVC) and macOS.

## Commands

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset debug
```

Other presets: `ci` (warnings are errors, what CI uses), `sanitize` (ASan+UBSan),
`tsan` (ThreadSanitizer), `release`, `relwithdebinfo`, `ship`.

## Before commit

```sh
git config core.hooksPath .githooks   # once: rejects unformatted staged C++
git ls-files '*.cpp' '*.hpp' | xargs clang-format --dry-run -Werror
cmake --build --preset ci && ctest --preset ci
```

CI also runs clang-tidy 21 with warnings as errors on `src/`. Style comes from
`.clang-format` and `.clang-tidy`. The build is warning-free with `-Wshadow -Wconversion
-Wsign-conversion`; keep it that way. Tests must not need a window or GPU.

## Agent rules

- Never commit (or push) unless the user explicitly tells you to.
- Never run the application (screenshot testing, smoke runs, anything that launches it) unless the user explicitly tells you to. Build and `ctest` are fine.
- Commit messages are a single short line. No body and no `Co-Authored-By` trailer.

#ifndef EKRIXI_RENDER_NATIVE_WINDOW_HPP
#define EKRIXI_RENDER_NATIVE_WINDOW_HPP

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>

namespace ekrixi::render::detail
{

// Fills in the native window handles bgfx needs to render into `window`.
// Returns false if the handle is unavailable.
// Implemented once per platform; CMake picks the matching source file.
bool fillPlatformData(SDL_Window* window, bgfx::PlatformData& data);

} // namespace ekrixi::render::detail

#endif // EKRIXI_RENDER_NATIVE_WINDOW_HPP

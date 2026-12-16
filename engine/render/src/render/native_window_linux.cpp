#include <cstdint>

#include "render/native_window.hpp"

namespace ekrixi::render::detail
{

bool fillPlatformData(SDL_Window* window, bgfx::PlatformData& data)
{
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);

    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0)
    {
        data.ndt = SDL_GetPointerProperty(
            props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
        data.nwh = SDL_GetPointerProperty(
            props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
        data.type = bgfx::NativeWindowHandleType::Wayland;
    }
    else
    {
        data.ndt = SDL_GetPointerProperty(
            props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
        // bgfx takes the X11 window id as a void*.
        // NOLINTNEXTLINE(performance-no-int-to-ptr)
        data.nwh = reinterpret_cast<void*>(
            static_cast<std::uintptr_t>(SDL_GetNumberProperty(
                props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)));
    }

    return data.nwh != nullptr;
}

} // namespace ekrixi::render::detail

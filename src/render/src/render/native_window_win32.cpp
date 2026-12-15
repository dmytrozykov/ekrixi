#include "render/native_window.hpp"

namespace ekrixi::render::detail
{

bool fillPlatformData(SDL_Window* window, bgfx::PlatformData& data)
{
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);

    data.nwh = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                                      nullptr);

    return data.nwh != nullptr;
}

} // namespace ekrixi::render::detail

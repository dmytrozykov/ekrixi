#include "platform/window.hpp"

namespace ekrixi::platform
{

Window::~Window()
{
    destroy();
}

bool Window::create(const char* title, int width, int height)
{
#ifdef __linux__
    // Prefer native Wayland: XWayland can't lock the pointer, so mouse look
    // would stop at the screen edge. The catch is that Wayland Vulkan surfaces
    // lack the IMMEDIATE present mode, so vsync can't be turned off there; run
    // with SDL_VIDEODRIVER=x11 for that. SDL_VIDEODRIVER still wins.
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "wayland,x11",
                            SDL_HINT_DEFAULT);
#endif

    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    m_sdlInitialised = true;

    m_window =
        SDL_CreateWindow(title, width, height,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (m_window == nullptr)
    {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        destroy();
        return false;
    }
    return true;
}

void Window::destroy()
{
    if (m_window != nullptr)
    {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
    if (m_sdlInitialised)
    {
        SDL_Quit();
        m_sdlInitialised = false;
    }
}

} // namespace ekrixi::platform

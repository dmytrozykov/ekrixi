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
    // Prefer X11: presenting to a native Wayland surface on GNOME stalls for
    // several refreshes in vkAcquireNextImageKHR, even with vsync off. The
    // catch is that XWayland may not lock the pointer, stopping mouse look at
    // the screen edge; run with SDL_VIDEODRIVER=wayland if it does.
    // SDL_VIDEODRIVER still wins.
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "x11,wayland",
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

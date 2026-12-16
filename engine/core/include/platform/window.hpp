#ifndef EKRIXI_PLATFORM_WINDOW_HPP
#define EKRIXI_PLATFORM_WINDOW_HPP

#include <SDL3/SDL.h>

namespace ekrixi::platform
{

// Owns SDL's video subsystem and one window. Created and destroyed together.
class Window
{
public:
    Window() = default;
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    // Returns false (after logging) on failure.
    bool create(const char* title, int width, int height);
    void destroy();

    [[nodiscard]] SDL_Window* handle() const { return m_window; }

private:
    SDL_Window* m_window = nullptr;
    bool m_sdlInitialised = false;
};

} // namespace ekrixi::platform

#endif // EKRIXI_PLATFORM_WINDOW_HPP

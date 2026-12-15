#include "controls/mouse_capture.hpp"

namespace ekrixi::controls
{

MouseCapture::MouseCapture(SDL_Window* window) : m_window(window) {}

MouseCapture::~MouseCapture()
{
    set(false);
}

void MouseCapture::set(bool captured)
{
    if (m_captured == captured)
    {
        return;
    }
    m_captured = captured;
    // Relative mode hides the cursor and reports raw motion; the explicit grab
    // additionally confines it to the window, which some backends (XWayland)
    // don't do for relative mode alone.
    if (!SDL_SetWindowMouseGrab(m_window, captured))
    {
        SDL_Log("SDL_SetWindowMouseGrab failed: %s", SDL_GetError());
    }
    if (!SDL_SetWindowRelativeMouseMode(m_window, captured))
    {
        SDL_Log("SDL_SetWindowRelativeMouseMode failed: %s", SDL_GetError());
    }
}

} // namespace ekrixi::controls

#ifndef EKRIXI_CONTROLS_MOUSE_CAPTURE_HPP
#define EKRIXI_CONTROLS_MOUSE_CAPTURE_HPP

#include <SDL3/SDL.h>

namespace ekrixi::controls
{

// Hides the cursor, confines it to the window and reports raw motion, for
// mouse look. Shared by the controllers; releases the capture when destroyed.
class MouseCapture
{
public:
    explicit MouseCapture(SDL_Window* window);
    ~MouseCapture();

    MouseCapture(const MouseCapture&) = delete;
    MouseCapture& operator=(const MouseCapture&) = delete;
    MouseCapture(MouseCapture&&) = delete;
    MouseCapture& operator=(MouseCapture&&) = delete;

    void set(bool captured);

    [[nodiscard]] bool captured() const { return m_captured; }

private:
    SDL_Window* m_window;
    bool m_captured = false;
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_MOUSE_CAPTURE_HPP

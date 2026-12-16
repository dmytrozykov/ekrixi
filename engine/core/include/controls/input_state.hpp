#ifndef EKRIXI_CONTROLS_INPUT_STATE_HPP
#define EKRIXI_CONTROLS_INPUT_STATE_HPP

#include <array>

#include <SDL3/SDL.h>

#include "core/core.hpp"

namespace ekrixi::controls
{

struct MouseDelta
{
    core::F32 x = 0.0F;
    core::F32 y = 0.0F;
};

// Device state built from SDL events. It knows nothing about cameras or game
// actions; controllers read it. Usage per frame: beginFrame(), then
// handleEvent() for every polled event, then query.
class InputState
{
public:
    // Clears the per-frame data (mouse delta, "pressed this frame").
    void beginFrame();

    void handleEvent(const SDL_Event& event);

    // Keys are physical positions (scancodes), so WASD works on any layout.
    [[nodiscard]] bool isKeyDown(SDL_Scancode key) const;
    [[nodiscard]] bool wasKeyPressed(SDL_Scancode key) const;

    // +1 while `positive` is held, -1 while `negative` is, 0 for neither or
    // both.
    [[nodiscard]] core::F32 axis(SDL_Scancode positive,
                                 SDL_Scancode negative) const;

    // `button` is SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, ...
    [[nodiscard]] bool isMouseButtonDown(core::U8 button) const;

    // True only in the frame the button went down.
    [[nodiscard]] bool wasMousePressed(core::U8 button) const;

    // Relative motion in pixels since beginFrame().
    [[nodiscard]] MouseDelta mouseDelta() const;

    // Wheel notches since beginFrame(); positive is away from the user.
    [[nodiscard]] core::F32 mouseWheel() const { return m_wheel; }

private:
    std::array<bool, SDL_SCANCODE_COUNT> m_down{};
    std::array<bool, SDL_SCANCODE_COUNT> m_pressed{};
    core::U32 m_mouseButtons = 0;
    core::U32 m_mousePressed = 0;
    core::F32 m_wheel = 0.0F;
    MouseDelta m_mouseDelta;
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_INPUT_STATE_HPP

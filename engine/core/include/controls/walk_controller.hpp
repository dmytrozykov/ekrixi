#ifndef EKRIXI_CONTROLS_WALK_CONTROLLER_HPP
#define EKRIXI_CONTROLS_WALK_CONTROLLER_HPP

#include <SDL3/SDL.h>

#include "controls/input_state.hpp"
#include "controls/key_bindings.hpp"
#include "controls/mouse_capture.hpp"
#include "core/core.hpp"

namespace ekrixi::controls
{

// What the player wants done this frame. Like FlyMotion, it knows nothing
// about cameras or the world; the caller turns the view and moves the body.
struct WalkMotion
{
    core::F32 yaw = 0.0F;   // radians, positive turns right
    core::F32 pitch = 0.0F; // radians, positive looks up
    // Held-key axes, each -1..1, relative to the way the player faces
    // (horizontally).
    core::F32 forward = 0.0F;
    core::F32 right = 0.0F;
    bool jump = false; // the jump key is held
};

// First-person walking controls:
//   W/S forward/back, A/D strafe, Space jump (these keys are the defaults of
//   KeyBindings), mouse to look.
//   The mouse is captured while walking; Tab releases it (to use the debug
//   overlay) and captures it again.
class WalkController
{
public:
    struct Settings
    {
        core::F32 lookSensitivity = 0.0025F; // radians per pixel
    };

    explicit WalkController(SDL_Window* window);

    Settings& settings();

    // Captures or releases the mouse (see Tab above).
    void setCaptured(bool captured);

    [[nodiscard]] bool captured() const { return m_mouse.captured(); }

    [[nodiscard]] WalkMotion update(const InputState& input,
                                    const KeyBindings& keys);

private:
    MouseCapture m_mouse;
    Settings m_settings;
    // The frame capture starts, the cursor jumps to the window center and that
    // motion isn't the user's.
    bool m_skipDelta = false;
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_WALK_CONTROLLER_HPP

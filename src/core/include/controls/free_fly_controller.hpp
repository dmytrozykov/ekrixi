#ifndef EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP
#define EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP

#include <SDL3/SDL.h>

#include "controls/input_state.hpp"
#include "core/core.hpp"

namespace ekrixi::controls
{

// What the controller wants done this frame. The controller doesn't know about
// cameras (core sits below render); the caller applies this to its own.
struct FlyMotion
{
    core::F32 yaw = 0.0F;   // radians, positive turns right
    core::F32 pitch = 0.0F; // radians, positive looks up
    // Held-key axes, each -1..1: along the view direction, along the
    // camera's right, and world up. The caller combines them into a world
    // vector, normalizes that, and scales it by `distance`.
    core::F32 forward = 0.0F;
    core::F32 right = 0.0F;
    core::F32 up = 0.0F;
    core::F32 distance = 0.0F; // world units to travel this frame
};

// Fly-through controls:
//   W/S forward/back, A/D strafe, Space or E up, Ctrl or Q down, Shift = fast.
//   Hold the right mouse button to look around (the cursor is captured only
//   while it is held).
class FreeFlyController
{
public:
    struct Settings
    {
        core::F32 moveSpeed = 5.0F;          // world units per second
        core::F32 fastMultiplier = 4.0F;     // applied while Shift is held
        core::F32 lookSensitivity = 0.0025F; // radians per pixel
    };

    explicit FreeFlyController(SDL_Window* window);
    ~FreeFlyController();

    FreeFlyController(const FreeFlyController&) = delete;
    FreeFlyController& operator=(const FreeFlyController&) = delete;
    FreeFlyController(FreeFlyController&&) = delete;
    FreeFlyController& operator=(FreeFlyController&&) = delete;

    Settings& settings();

    // `dt` is the frame time in seconds.
    [[nodiscard]] FlyMotion update(const InputState& input, core::F32 dt);

private:
    void setLooking(bool looking);

    SDL_Window* m_window;
    Settings m_settings;
    bool m_looking = false;
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP

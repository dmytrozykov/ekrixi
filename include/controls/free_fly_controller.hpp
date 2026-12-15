#ifndef EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP
#define EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP

#include <SDL3/SDL.h>

#include "controls/input_state.hpp"
#include "core/core.hpp"
#include "render/camera.hpp"

namespace ekrixi::controls
{

// Fly-through controls for a Camera:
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
    void update(const InputState& input, render::Camera& camera, core::F32 dt);

private:
    void setLooking(bool looking);

    SDL_Window* m_window;
    Settings m_settings;
    bool m_looking = false;
};

} // namespace ekrixi::controls

#endif // EKRIXI_CONTROLS_FREE_FLY_CONTROLLER_HPP

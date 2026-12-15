#include "controls/free_fly_controller.hpp"

#include <bx/math.h>

namespace ekrixi::controls
{

namespace
{

using core::F32;

// +1 when `positive` is held, -1 when `negative` is, 0 for neither or both.
F32 axis(const InputState& input, SDL_Scancode positive, SDL_Scancode negative)
{
    return (input.isKeyDown(positive) ? 1.0F : 0.0F) -
           (input.isKeyDown(negative) ? 1.0F : 0.0F);
}

} // namespace

FreeFlyController::FreeFlyController(SDL_Window* window) : m_window(window) {}

FreeFlyController::~FreeFlyController()
{
    setLooking(false);
}

FreeFlyController::Settings& FreeFlyController::settings()
{
    return m_settings;
}

void FreeFlyController::setLooking(bool looking)
{
    if (m_looking == looking)
    {
        return;
    }
    m_looking = looking;
    // Relative mode hides the cursor and reports raw motion; the explicit grab
    // additionally confines it to the window, which some backends (XWayland)
    // don't do for relative mode alone.
    if (!SDL_SetWindowMouseGrab(m_window, looking))
    {
        SDL_Log("SDL_SetWindowMouseGrab failed: %s", SDL_GetError());
    }
    if (!SDL_SetWindowRelativeMouseMode(m_window, looking))
    {
        SDL_Log("SDL_SetWindowRelativeMouseMode failed: %s", SDL_GetError());
    }
}

void FreeFlyController::update(const InputState& input, render::Camera& camera,
                               F32 dt)
{
    const bool wantLook = input.isMouseButtonDown(SDL_BUTTON_RIGHT);
    const bool justStarted = wantLook && !m_looking;
    setLooking(wantLook);

    // Skip the frame capture starts: the cursor jumps to the window center
    // and that motion isn't the user's.
    if (m_looking && !justStarted)
    {
        const MouseDelta delta = input.mouseDelta();
        camera.rotate(delta.x * m_settings.lookSensitivity,
                      -delta.y * m_settings.lookSensitivity);
    }

    const F32 forwardAxis = axis(input, SDL_SCANCODE_W, SDL_SCANCODE_S);
    const F32 rightAxis = axis(input, SDL_SCANCODE_D, SDL_SCANCODE_A);
    const bool up =
        input.isKeyDown(SDL_SCANCODE_SPACE) || input.isKeyDown(SDL_SCANCODE_E);
    const bool down =
        input.isKeyDown(SDL_SCANCODE_LCTRL) || input.isKeyDown(SDL_SCANCODE_Q);
    const F32 upAxis = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);

    const bx::Vec3 forward = camera.forward();
    const bx::Vec3 right = camera.right();
    const bx::Vec3 wish((forward.x * forwardAxis) + (right.x * rightAxis),
                        (forward.y * forwardAxis) + (right.y * rightAxis) +
                            upAxis,
                        (forward.z * forwardAxis) + (right.z * rightAxis));

    if (bx::length(wish) < 1e-4F)
    {
        return;
    }

    const bool fast = input.isKeyDown(SDL_SCANCODE_LSHIFT) ||
                      input.isKeyDown(SDL_SCANCODE_RSHIFT);
    const F32 speed =
        m_settings.moveSpeed * (fast ? m_settings.fastMultiplier : 1.0F);
    camera.translate(bx::mul(bx::normalize(wish), speed * dt));
}

} // namespace ekrixi::controls

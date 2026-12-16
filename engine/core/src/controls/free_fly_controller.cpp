#include "controls/free_fly_controller.hpp"

namespace ekrixi::controls
{

namespace
{

using core::F32;

} // namespace

FreeFlyController::FreeFlyController(SDL_Window* window) : m_mouse(window) {}

FreeFlyController::Settings& FreeFlyController::settings()
{
    return m_settings;
}

void FreeFlyController::release()
{
    m_mouse.set(false);
}

FlyMotion FreeFlyController::update(const InputState& input,
                                    const KeyBindings& keys, F32 dt)
{
    FlyMotion motion;

    const bool wantLook = input.isMouseButtonDown(SDL_BUTTON_RIGHT);
    const bool justStarted = wantLook && !m_mouse.captured();
    m_mouse.set(wantLook);

    // Skip the frame capture starts: the cursor jumps to the window center
    // and that motion isn't the user's.
    if (m_mouse.captured() && !justStarted)
    {
        const MouseDelta delta = input.mouseDelta();
        motion.yaw = delta.x * m_settings.lookSensitivity;
        motion.pitch = -delta.y * m_settings.lookSensitivity;
    }

    const F32 forwardAxis =
        input.axis(keys[KeyAction::Forward], keys[KeyAction::Back]);
    const F32 rightAxis =
        input.axis(keys[KeyAction::Right], keys[KeyAction::Left]);
    const bool up = input.isKeyDown(keys[KeyAction::Jump]) ||
                    input.isKeyDown(SDL_SCANCODE_E);
    const bool down =
        input.isKeyDown(SDL_SCANCODE_LCTRL) || input.isKeyDown(SDL_SCANCODE_Q);
    const F32 upAxis = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);

    motion.forward = forwardAxis;
    motion.right = rightAxis;
    motion.up = upAxis;

    const bool fast = input.isKeyDown(SDL_SCANCODE_LSHIFT) ||
                      input.isKeyDown(SDL_SCANCODE_RSHIFT);
    motion.distance =
        m_settings.moveSpeed * (fast ? m_settings.fastMultiplier : 1.0F) * dt;
    return motion;
}

} // namespace ekrixi::controls

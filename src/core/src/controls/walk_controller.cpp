#include "controls/walk_controller.hpp"

namespace ekrixi::controls
{

WalkController::WalkController(SDL_Window* window) : m_mouse(window) {}

WalkController::Settings& WalkController::settings()
{
    return m_settings;
}

void WalkController::setCaptured(bool captured)
{
    m_skipDelta = m_skipDelta || (captured && !m_mouse.captured());
    m_mouse.set(captured);
}

WalkMotion WalkController::update(const InputState& input)
{
    if (input.wasKeyPressed(SDL_SCANCODE_TAB))
    {
        setCaptured(!m_mouse.captured());
    }

    WalkMotion motion;
    if (!m_mouse.captured())
    {
        // The cursor is for the UI now: no looking, no walking.
        return motion;
    }

    if (m_skipDelta)
    {
        m_skipDelta = false;
    }
    else
    {
        const MouseDelta delta = input.mouseDelta();
        motion.yaw = delta.x * m_settings.lookSensitivity;
        motion.pitch = -delta.y * m_settings.lookSensitivity;
    }

    motion.forward = input.axis(SDL_SCANCODE_W, SDL_SCANCODE_S);
    motion.right = input.axis(SDL_SCANCODE_D, SDL_SCANCODE_A);
    motion.jump = input.isKeyDown(SDL_SCANCODE_SPACE);
    return motion;
}

} // namespace ekrixi::controls

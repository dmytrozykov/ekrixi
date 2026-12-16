#include "controls/input_state.hpp"

#include <cstddef>

namespace ekrixi::controls
{

namespace
{

// SDL can report scancodes outside the table (e.g. unknown keys are 0, but
// be defensive about anything else).
bool inRange(SDL_Scancode key)
{
    return key > SDL_SCANCODE_UNKNOWN &&
           static_cast<std::size_t>(key) < SDL_SCANCODE_COUNT;
}

} // namespace

void InputState::beginFrame()
{
    m_pressed.fill(false);
    m_mouseDelta = {};
    m_mousePressed = 0;
    m_wheel = 0.0F;
}

void InputState::handleEvent(const SDL_Event& event)
{
    switch (event.type)
    {
    case SDL_EVENT_KEY_DOWN:
        if (inRange(event.key.scancode))
        {
            const auto index = static_cast<std::size_t>(event.key.scancode);
            if (!event.key.repeat)
            {
                m_pressed.at(index) = true;
            }
            m_down.at(index) = true;
        }
        break;
    case SDL_EVENT_KEY_UP:
        if (inRange(event.key.scancode))
        {
            m_down.at(static_cast<std::size_t>(event.key.scancode)) = false;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        m_mouseButtons |= SDL_BUTTON_MASK(event.button.button);
        m_mousePressed |= SDL_BUTTON_MASK(event.button.button);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        m_wheel += event.wheel.y;
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        m_mouseButtons &= ~SDL_BUTTON_MASK(event.button.button);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        m_mouseDelta.x += event.motion.xrel;
        m_mouseDelta.y += event.motion.yrel;
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        // The matching key/button-up events go to another window, so release
        // everything here or it would stay stuck down.
        m_down.fill(false);
        m_mouseButtons = 0;
        break;
    default:
        break;
    }
}

bool InputState::isKeyDown(SDL_Scancode key) const
{
    return inRange(key) && m_down.at(static_cast<std::size_t>(key));
}

bool InputState::wasKeyPressed(SDL_Scancode key) const
{
    return inRange(key) && m_pressed.at(static_cast<std::size_t>(key));
}

core::F32 InputState::axis(SDL_Scancode positive, SDL_Scancode negative) const
{
    return (isKeyDown(positive) ? 1.0F : 0.0F) -
           (isKeyDown(negative) ? 1.0F : 0.0F);
}

bool InputState::isMouseButtonDown(core::U8 button) const
{
    return (m_mouseButtons & SDL_BUTTON_MASK(button)) != 0U;
}

bool InputState::wasMousePressed(core::U8 button) const
{
    return (m_mousePressed & SDL_BUTTON_MASK(button)) != 0U;
}

MouseDelta InputState::mouseDelta() const
{
    return m_mouseDelta;
}

} // namespace ekrixi::controls

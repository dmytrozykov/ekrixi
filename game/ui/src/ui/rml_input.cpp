#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Input.h>

#include "core/core.hpp"
#include "ui/rml_system.hpp"

namespace ekrixi::ui
{

namespace
{

using Key = Rml::Input::KeyIdentifier;

Key toRmlKey(SDL_Scancode scancode)
{
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
    {
        return static_cast<Key>(Rml::Input::KI_A + (scancode - SDL_SCANCODE_A));
    }
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9)
    {
        return static_cast<Key>(Rml::Input::KI_1 + (scancode - SDL_SCANCODE_1));
    }
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12)
    {
        return static_cast<Key>(Rml::Input::KI_F1 +
                                (scancode - SDL_SCANCODE_F1));
    }

    switch (scancode)
    {
    case SDL_SCANCODE_0:
        return Rml::Input::KI_0;
    case SDL_SCANCODE_SPACE:
        return Rml::Input::KI_SPACE;
    case SDL_SCANCODE_RETURN:
        return Rml::Input::KI_RETURN;
    case SDL_SCANCODE_KP_ENTER:
        return Rml::Input::KI_NUMPADENTER;
    case SDL_SCANCODE_ESCAPE:
        return Rml::Input::KI_ESCAPE;
    case SDL_SCANCODE_BACKSPACE:
        return Rml::Input::KI_BACK;
    case SDL_SCANCODE_TAB:
        return Rml::Input::KI_TAB;
    case SDL_SCANCODE_DELETE:
        return Rml::Input::KI_DELETE;
    case SDL_SCANCODE_INSERT:
        return Rml::Input::KI_INSERT;
    case SDL_SCANCODE_HOME:
        return Rml::Input::KI_HOME;
    case SDL_SCANCODE_END:
        return Rml::Input::KI_END;
    case SDL_SCANCODE_PAGEUP:
        return Rml::Input::KI_PRIOR;
    case SDL_SCANCODE_PAGEDOWN:
        return Rml::Input::KI_NEXT;
    case SDL_SCANCODE_LEFT:
        return Rml::Input::KI_LEFT;
    case SDL_SCANCODE_RIGHT:
        return Rml::Input::KI_RIGHT;
    case SDL_SCANCODE_UP:
        return Rml::Input::KI_UP;
    case SDL_SCANCODE_DOWN:
        return Rml::Input::KI_DOWN;
    default:
        return Rml::Input::KI_UNKNOWN;
    }
}

int modifiers()
{
    const SDL_Keymod mod = SDL_GetModState();
    int result = 0;
    if ((mod & SDL_KMOD_CTRL) != 0)
    {
        result |= Rml::Input::KM_CTRL;
    }
    if ((mod & SDL_KMOD_SHIFT) != 0)
    {
        result |= Rml::Input::KM_SHIFT;
    }
    if ((mod & SDL_KMOD_ALT) != 0)
    {
        result |= Rml::Input::KM_ALT;
    }
    if ((mod & SDL_KMOD_GUI) != 0)
    {
        result |= Rml::Input::KM_META;
    }
    return result;
}

// RmlUi numbers buttons 0 left, 1 right, 2 middle; -1 for the others.
int toRmlButton(core::U8 button)
{
    switch (button)
    {
    case SDL_BUTTON_LEFT:
        return 0;
    case SDL_BUTTON_RIGHT:
        return 1;
    case SDL_BUTTON_MIDDLE:
        return 2;
    default:
        return -1;
    }
}

} // namespace

bool processRmlEvent(Rml::Context& context, SDL_Window* window,
                     const SDL_Event& event)
{
    // SDL reports positions in window units; the context works in pixels.
    const float density = SDL_GetWindowPixelDensity(window);
    switch (event.type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        return context.ProcessMouseMove(
            static_cast<int>(event.motion.x * density),
            static_cast<int>(event.motion.y * density), modifiers());
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    {
        const int button = toRmlButton(event.button.button);
        if (button < 0)
        {
            return false;
        }
        // Buttons only count where the cursor is, so make sure it is known.
        context.ProcessMouseMove(static_cast<int>(event.button.x * density),
                                 static_cast<int>(event.button.y * density),
                                 modifiers());
        return event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                   ? context.ProcessMouseButtonDown(button, modifiers())
                   : context.ProcessMouseButtonUp(button, modifiers());
    }
    case SDL_EVENT_MOUSE_WHEEL:
        return context.ProcessMouseWheel(-event.wheel.y, modifiers());
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        return context.ProcessMouseLeave();
    case SDL_EVENT_KEY_DOWN:
        return context.ProcessKeyDown(toRmlKey(event.key.scancode),
                                      modifiers());
    case SDL_EVENT_KEY_UP:
        return context.ProcessKeyUp(toRmlKey(event.key.scancode), modifiers());
    case SDL_EVENT_TEXT_INPUT:
        return context.ProcessTextInput(Rml::String(event.text.text));
    default:
        return false;
    }
}

} // namespace ekrixi::ui

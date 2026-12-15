#ifndef EKRIXI_UI_RML_SYSTEM_HPP
#define EKRIXI_UI_RML_SYSTEM_HPP

#include <array>
#include <string>

#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/SystemInterface.h>
#include <SDL3/SDL.h>

namespace Rml
{
class Context;
} // namespace Rml

namespace ekrixi::ui
{

// RmlUi's view of the platform: time, logging, clipboard and the mouse cursor,
// on SDL. Must outlive the Rml library (Rml::Shutdown).
class RmlSystem final : public Rml::SystemInterface
{
public:
    RmlSystem() = default;
    ~RmlSystem() override;

    RmlSystem(const RmlSystem&) = delete;
    RmlSystem& operator=(const RmlSystem&) = delete;
    RmlSystem(RmlSystem&&) = delete;
    RmlSystem& operator=(RmlSystem&&) = delete;

    double GetElapsedTime() override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
    void SetMouseCursor(const Rml::String& cursorName) override;
    void SetClipboardText(const Rml::String& text) override;
    void GetClipboardText(Rml::String& text) override;

private:
    // Created on first use, indexed by SDL_SystemCursor.
    std::array<SDL_Cursor*, SDL_SYSTEM_CURSOR_COUNT> m_cursors{};
};

// Reads documents, style sheets and fonts from files next to the executable,
// like the rest of the game's assets: RmlUi's paths ("assets/ui/...") are
// relative to the executable's directory. Must outlive the Rml library.
class RmlFiles final : public Rml::FileInterface
{
public:
    Rml::FileHandle Open(const Rml::String& path) override;
    void Close(Rml::FileHandle file) override;
    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override;
    bool Seek(Rml::FileHandle file, long offset, int origin) override;
    size_t Tell(Rml::FileHandle file) override;
    size_t Length(Rml::FileHandle file) override;
};

// Feeds an SDL event to `context`: mouse, wheel and key events. Mouse
// positions are scaled to pixels. Returns true if the event was consumed by a
// document (RmlUi: not propagated further).
bool processRmlEvent(Rml::Context& context, SDL_Window* window,
                     const SDL_Event& event);

} // namespace ekrixi::ui

#endif // EKRIXI_UI_RML_SYSTEM_HPP

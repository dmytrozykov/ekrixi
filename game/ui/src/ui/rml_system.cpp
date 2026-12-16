#include "ui/rml_system.hpp"

#include <bit>
#include <cstddef>
#include <cstdio>
#include <string>

namespace ekrixi::ui
{

RmlSystem::~RmlSystem()
{
    SDL_SetCursor(SDL_GetDefaultCursor());
    for (SDL_Cursor* cursor : m_cursors)
    {
        if (cursor != nullptr)
        {
            SDL_DestroyCursor(cursor);
        }
    }
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
double RmlSystem::GetElapsedTime()
{
    return static_cast<double>(SDL_GetTicksNS()) / 1e9;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool RmlSystem::LogMessage(Rml::Log::Type type, const Rml::String& message)
{
    const bool isError = type == Rml::Log::LT_ERROR ||
                         type == Rml::Log::LT_ASSERT ||
                         type == Rml::Log::LT_WARNING;
    if (isError)
    {
        SDL_Log("RmlUi: %s", message.c_str());
    }
    return true;
}

void RmlSystem::SetMouseCursor(const Rml::String& cursorName)
{
    SDL_SystemCursor which = SDL_SYSTEM_CURSOR_DEFAULT;
    if (cursorName == "pointer")
    {
        which = SDL_SYSTEM_CURSOR_POINTER;
    }
    else if (cursorName == "text")
    {
        which = SDL_SYSTEM_CURSOR_TEXT;
    }
    SDL_Cursor*& cursor = m_cursors.at(static_cast<std::size_t>(which));
    if (cursor == nullptr)
    {
        cursor = SDL_CreateSystemCursor(which);
    }
    if (cursor != nullptr)
    {
        SDL_SetCursor(cursor);
    }
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void RmlSystem::SetClipboardText(const Rml::String& text)
{
    SDL_SetClipboardText(text.c_str());
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void RmlSystem::GetClipboardText(Rml::String& text)
{
    char* clipboard = SDL_GetClipboardText();
    if (clipboard != nullptr)
    {
        text = clipboard;
        SDL_free(clipboard);
    }
}

namespace
{

SDL_IOStream* toStream(Rml::FileHandle file)
{
    return std::bit_cast<SDL_IOStream*>(file);
}

} // namespace

Rml::FileHandle RmlFiles::Open(const Rml::String& path)
{
    // Absolute paths (and anything RmlUi resolved to one) are used as given.
    std::string full = path;
    const char* base = SDL_GetBasePath();
    if (base != nullptr && !path.starts_with('/') &&
        (path.size() <= 1 || path[1] != ':'))
    {
        full = std::string(base) + path;
    }
    return reinterpret_cast<Rml::FileHandle>(
        SDL_IOFromFile(full.c_str(), "rb"));
}

void RmlFiles::Close(Rml::FileHandle file)
{
    SDL_CloseIO(toStream(file));
}

size_t RmlFiles::Read(void* buffer, size_t size, Rml::FileHandle file)
{
    return SDL_ReadIO(toStream(file), buffer, size);
}

bool RmlFiles::Seek(Rml::FileHandle file, long offset, int origin)
{
    SDL_IOWhence whence = SDL_IO_SEEK_SET;
    if (origin == SEEK_CUR)
    {
        whence = SDL_IO_SEEK_CUR;
    }
    else if (origin == SEEK_END)
    {
        whence = SDL_IO_SEEK_END;
    }
    return SDL_SeekIO(toStream(file), offset, whence) >= 0;
}

size_t RmlFiles::Tell(Rml::FileHandle file)
{
    return static_cast<size_t>(SDL_TellIO(toStream(file)));
}

size_t RmlFiles::Length(Rml::FileHandle file)
{
    return static_cast<size_t>(SDL_GetIOSize(toStream(file)));
}

} // namespace ekrixi::ui

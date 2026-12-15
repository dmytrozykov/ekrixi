#include "assets/texture_cache.hpp"

#include <cstddef>

#include <SDL3/SDL.h>

#include "core/core.hpp"

namespace ekrixi::assets
{

namespace
{

using core::U32;

bgfx::TextureHandle loadTexture(const std::string& relPath)
{
    const char* base = SDL_GetBasePath();
    const std::string path = std::string(base != nullptr ? base : "") + relPath;

    std::size_t size = 0;
    const void* data = SDL_LoadFile(path.c_str(), &size);
    if (data == nullptr)
    {
        SDL_Log("Failed to load texture %s: %s", path.c_str(), SDL_GetError());
        return BGFX_INVALID_HANDLE;
    }

    // bgfx frees the file data via the callback once it has uploaded it.
    const bgfx::TextureHandle handle = bgfx::createTexture(
        bgfx::makeRef(data, static_cast<U32>(size),
                      [](void* ptr, void* /*user*/) { SDL_free(ptr); }));
    if (!bgfx::isValid(handle))
    {
        SDL_Log("bgfx rejected texture %s", path.c_str());
    }
    return handle;
}

} // namespace

TextureCache::TextureCache(bgfx::TextureHandle fallback) : m_fallback(fallback)
{
}

TextureCache::~TextureCache()
{
    clear();
}

bgfx::TextureHandle TextureCache::get(const std::string& path)
{
    if (const auto it = m_textures.find(path); it != m_textures.end())
    {
        return bgfx::isValid(it->second) ? it->second : m_fallback;
    }

    const bgfx::TextureHandle handle = loadTexture(path);
    m_textures.emplace(path, handle);
    return bgfx::isValid(handle) ? handle : m_fallback;
}

void TextureCache::clear()
{
    for (const auto& [path, handle] : m_textures)
    {
        if (bgfx::isValid(handle))
        {
            bgfx::destroy(handle);
        }
    }
    m_textures.clear();

    if (bgfx::isValid(m_fallback))
    {
        bgfx::destroy(m_fallback);
        m_fallback = BGFX_INVALID_HANDLE;
    }
}

} // namespace ekrixi::assets

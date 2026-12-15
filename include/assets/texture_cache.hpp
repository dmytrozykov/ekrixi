#ifndef EKRIXI_ASSETS_TEXTURE_CACHE_HPP
#define EKRIXI_ASSETS_TEXTURE_CACHE_HPP

#include <string>
#include <unordered_map>

#include <bgfx/bgfx.h>

namespace ekrixi::assets
{

// Loads cooked textures (.ktx, see cmake/Textures.cmake) once and owns every
// handle it hands out. Paths are relative to the executable directory, e.g.
// "assets/textures/crate.ktx". Must be used on the thread that called
// bgfx::init and cleared before bgfx::shutdown.
class TextureCache
{
public:
    // Takes ownership of `fallback`, returned when a file can't be loaded.
    explicit TextureCache(bgfx::TextureHandle fallback);
    ~TextureCache();

    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    TextureCache(TextureCache&&) = delete;
    TextureCache& operator=(TextureCache&&) = delete;

    // Never returns an invalid handle. Failures are cached too, so a missing
    // file is logged once rather than every call.
    bgfx::TextureHandle get(const std::string& path);

    // Destroys all textures including the fallback.
    void clear();

private:
    std::unordered_map<std::string, bgfx::TextureHandle> m_textures;
    bgfx::TextureHandle m_fallback;
};

} // namespace ekrixi::assets

#endif // EKRIXI_ASSETS_TEXTURE_CACHE_HPP

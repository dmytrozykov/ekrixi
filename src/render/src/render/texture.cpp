#include "render/texture.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bimg/bimg.h>

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;
using core::U64;
using core::U8;

static_assert(kInvalidHandle == bgfx::kInvalidHandle);

constexpr U32 kDefaultSize = 16;

struct FileData
{
    std::unique_ptr<void, decltype(&SDL_free)> data{nullptr, &SDL_free};
    std::size_t size = 0;
};

// `path` is relative to the executable directory.
FileData readFile(const std::string& path)
{
    const char* base = SDL_GetBasePath();
    const std::string fullPath =
        std::string(base != nullptr ? base : "") + path;

    FileData file;
    file.data.reset(SDL_LoadFile(fullPath.c_str(), &file.size));
    if (file.data == nullptr)
    {
        SDL_Log("Failed to load texture %s: %s", fullPath.c_str(),
                SDL_GetError());
    }
    return file;
}

U64 samplerFlags(TextureFilter filter)
{
    if (filter == TextureFilter::Point)
    {
        return BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT |
               BGFX_SAMPLER_MIP_POINT;
    }
    return 0;
}

U8 mipCountFor(U32 size)
{
    U8 mips = 1;
    while ((size >> mips) > 0)
    {
        ++mips;
    }
    return mips;
}

// A parsed texture that can be copied into the array, or empty.
struct LoadedTexture
{
    FileData file;
    bimg::ImageContainer image{};
};

// Parses `path`, accepting only square RGBA8 with a full mip chain.
bool loadLayer(const std::string& path, LoadedTexture& out)
{
    out.file = readFile(path);
    if (out.file.data == nullptr)
    {
        return false;
    }

    if (!bimg::imageParse(out.image, out.file.data.get(),
                          static_cast<U32>(out.file.size)))
    {
        SDL_Log("Texture %s is not a valid image", path.c_str());
        return false;
    }
    if (out.image.m_format != bimg::TextureFormat::RGBA8 ||
        out.image.m_width != out.image.m_height || out.image.m_numLayers != 1 ||
        out.image.m_cubeMap ||
        out.image.m_numMips != mipCountFor(out.image.m_width))
    {
        SDL_Log("Texture %s must be square RGBA8 with mips", path.c_str());
        return false;
    }
    return true;
}

// Magenta/dark checker for one mip level; the cell shrinks with the level so
// the pattern looks the same at every size.
void fillChecker(std::vector<U8>& pixels, U32 size, U32 mip)
{
    const U32 level = std::max(size >> mip, 1U);
    const U32 cell = std::max((size / 2U) >> mip, 1U);
    pixels.resize(static_cast<std::size_t>(level) * level * 4);
    for (U32 y = 0; y < level; ++y)
    {
        for (U32 x = 0; x < level; ++x)
        {
            const bool light = (((x / cell) + (y / cell)) % 2U) == 0U;
            const std::size_t i =
                ((static_cast<std::size_t>(y) * level) + x) * 4;
            pixels.at(i + 0) = light ? 240 : 40; // R
            pixels.at(i + 1) = 0;                // G
            pixels.at(i + 2) = light ? 240 : 40; // B
            pixels.at(i + 3) = 255;              // A
        }
    }
}

} // namespace

Texture::~Texture()
{
    destroy();
}

Texture::Texture(Texture&& other) noexcept
    : m_handle(std::exchange(other.m_handle, kInvalidHandle)),
      m_layers(std::exchange(other.m_layers, U16{0}))
{
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this != &other)
    {
        destroy();
        m_handle = std::exchange(other.m_handle, kInvalidHandle);
        m_layers = std::exchange(other.m_layers, U16{0});
    }
    return *this;
}

Texture Texture::load2D(const std::string& path, TextureFilter filter)
{
    const FileData file = readFile(path);
    if (file.data == nullptr)
    {
        return {};
    }

    bgfx::TextureInfo info{};
    const bgfx::TextureHandle handle = bgfx::createTexture(
        bgfx::copy(file.data.get(), static_cast<U32>(file.size)),
        samplerFlags(filter), 0, &info);
    if (!bgfx::isValid(handle))
    {
        SDL_Log("Texture %s is not a valid image", path.c_str());
        return {};
    }

    Texture texture;
    texture.m_handle = handle.idx;
    texture.m_layers = info.numLayers;
    return texture;
}

namespace
{

// The pixels of one mip of a loaded layer, or nullptr if it can't be read.
const bgfx::Memory* layerMipMemory(const LoadedTexture& texture, U8 mip)
{
    bimg::ImageMip imageMip{};
    if (!bimg::imageGetRawData(texture.image, 0, mip, texture.file.data.get(),
                               static_cast<U32>(texture.file.size), imageMip))
    {
        return nullptr;
    }
    return bgfx::copy(imageMip.m_data, imageMip.m_size);
}

} // namespace

Texture Texture::loadArray(std::span<const std::string> paths,
                           TextureFilter filter)
{
    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_2D_ARRAY) == 0U)
    {
        SDL_Log("Texture arrays are not supported by this renderer");
        return {};
    }
    if (paths.empty() ||
        paths.size() > bgfx::getCaps()->limits.maxTextureLayers)
    {
        SDL_Log("A texture array needs between 1 and %u layers, got %zu",
                static_cast<unsigned>(bgfx::getCaps()->limits.maxTextureLayers),
                paths.size());
        return {};
    }

    std::vector<LoadedTexture> textures(paths.size());
    std::vector<bool> usable(paths.size(), false);
    U32 size = 0;
    for (std::size_t i = 0; i < paths.size(); ++i)
    {
        if (paths[i].empty() || !loadLayer(paths[i], textures.at(i)))
        {
            continue;
        }
        const U32 width = textures.at(i).image.m_width;
        if (size == 0)
        {
            size = width;
        }
        if (width != size)
        {
            SDL_Log("Texture %s is %ux%u, expected %ux%u", paths[i].c_str(),
                    width, width, size, size);
            continue;
        }
        usable.at(i) = true;
    }
    if (size == 0)
    {
        size = kDefaultSize;
    }

    const U8 mips = mipCountFor(size);
    const auto layers = static_cast<U16>(paths.size());
    const bgfx::TextureHandle handle = bgfx::createTexture2D(
        static_cast<U16>(size), static_cast<U16>(size), true, layers,
        bgfx::TextureFormat::RGBA8, samplerFlags(filter));
    if (!bgfx::isValid(handle))
    {
        SDL_Log("Failed to create the texture array");
        return {};
    }

    std::vector<U8> checker;
    for (U8 mip = 0; mip < mips; ++mip)
    {
        const U32 level = std::max(size >> mip, 1U);
        fillChecker(checker, size, mip);

        for (U16 layer = 0; layer < layers; ++layer)
        {
            const bgfx::Memory* memory =
                usable.at(layer) ? layerMipMemory(textures.at(layer), mip)
                                 : nullptr;
            if (memory == nullptr)
            {
                memory = bgfx::copy(checker.data(),
                                    static_cast<U32>(checker.size()));
            }
            bgfx::updateTexture2D(handle, layer, mip, 0, 0,
                                  static_cast<U16>(level),
                                  static_cast<U16>(level), memory);
        }
    }

    Texture texture;
    texture.m_handle = handle.idx;
    texture.m_layers = layers;
    return texture;
}

void Texture::destroy()
{
    if (m_handle != kInvalidHandle)
    {
        bgfx::destroy(bgfx::TextureHandle{m_handle});
        m_handle = kInvalidHandle;
    }
    m_layers = 0;
}

} // namespace ekrixi::render

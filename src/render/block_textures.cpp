#include "render/block_textures.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>

#include <SDL3/SDL.h>
#include <bimg/bimg.h>

#include "core/core.hpp"

namespace ekrixi::render
{

namespace
{

using core::U16;
using core::U32;
using core::U8;

constexpr U32 kDefaultSize = 16;

struct FileData
{
    std::unique_ptr<void, decltype(&SDL_free)> data{nullptr, &SDL_free};
    std::size_t size = 0;
};

FileData readTexture(const std::string& name)
{
    const char* base = SDL_GetBasePath();
    const std::string path = std::string(base != nullptr ? base : "") +
                             "assets/textures/blocks/" + name + ".ktx";

    FileData file;
    file.data.reset(SDL_LoadFile(path.c_str(), &file.size));
    if (file.data == nullptr)
    {
        SDL_Log("Failed to load block texture %s: %s", path.c_str(),
                SDL_GetError());
    }
    return file;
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

// Parses `name`, accepting only RGBA8 with a full mip chain.
bool loadTexture(const std::string& name, LoadedTexture& out)
{
    out.file = readTexture(name);
    if (out.file.data == nullptr)
    {
        return false;
    }

    if (!bimg::imageParse(out.image, out.file.data.get(),
                          static_cast<U32>(out.file.size)))
    {
        SDL_Log("Block texture %s is not a valid image", name.c_str());
        return false;
    }
    if (out.image.m_format != bimg::TextureFormat::RGBA8 ||
        out.image.m_width != out.image.m_height || out.image.m_numLayers != 1 ||
        out.image.m_cubeMap ||
        out.image.m_numMips != mipCountFor(out.image.m_width))
    {
        SDL_Log("Block texture %s must be square RGBA8 with mips",
                name.c_str());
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

BlockTextureArray::~BlockTextureArray()
{
    destroy();
}

bool BlockTextureArray::load(const std::vector<std::string>& names)
{
    destroy();

    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_2D_ARRAY) == 0U)
    {
        SDL_Log("Texture arrays are not supported by this renderer");
        return false;
    }

    // Layer 0 is the checker, the rest follow `names`.
    std::vector<LoadedTexture> textures(names.size());
    std::vector<bool> usable(names.size(), false);
    U32 size = 0;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (!loadTexture(names.at(i), textures.at(i)))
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
            SDL_Log("Block texture %s is %ux%u, expected %ux%u",
                    names.at(i).c_str(), width, width, size, size);
            continue;
        }
        usable.at(i) = true;
    }
    if (size == 0)
    {
        size = kDefaultSize;
    }

    const U8 mips = mipCountFor(size);
    const auto layers = static_cast<U16>(names.size() + 1);
    m_handle =
        bgfx::createTexture2D(static_cast<U16>(size), static_cast<U16>(size),
                              true, layers, bgfx::TextureFormat::RGBA8,
                              BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT |
                                  BGFX_SAMPLER_MIP_POINT);
    if (!bgfx::isValid(m_handle))
    {
        SDL_Log("Failed to create the block texture array");
        return false;
    }

    std::vector<U8> checker;
    for (U8 mip = 0; mip < mips; ++mip)
    {
        const U32 level = std::max(size >> mip, 1U);
        fillChecker(checker, size, mip);

        for (U16 layer = 0; layer < layers; ++layer)
        {
            const bgfx::Memory* memory = nullptr;
            if (layer > 0 && usable.at(static_cast<std::size_t>(layer) - 1))
            {
                const LoadedTexture& texture =
                    textures.at(static_cast<std::size_t>(layer) - 1);
                bimg::ImageMip imageMip{};
                if (bimg::imageGetRawData(
                        texture.image, 0, mip, texture.file.data.get(),
                        static_cast<U32>(texture.file.size), imageMip))
                {
                    memory = bgfx::copy(imageMip.m_data, imageMip.m_size);
                }
            }
            if (memory == nullptr)
            {
                memory = bgfx::copy(checker.data(),
                                    static_cast<U32>(checker.size()));
            }
            bgfx::updateTexture2D(m_handle, layer, mip, 0, 0,
                                  static_cast<U16>(level),
                                  static_cast<U16>(level), memory);
        }
    }
    return true;
}

void BlockTextureArray::destroy()
{
    if (bgfx::isValid(m_handle))
    {
        bgfx::destroy(m_handle);
        m_handle = BGFX_INVALID_HANDLE;
    }
}

} // namespace ekrixi::render

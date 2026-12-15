#ifndef EKRIXI_RENDER_BLOCK_TEXTURES_HPP
#define EKRIXI_RENDER_BLOCK_TEXTURES_HPP

#include <string>
#include <vector>

#include <bgfx/bgfx.h>

namespace ekrixi::render
{

// Every block texture stacked into one 2D texture array, so a chunk can be
// drawn in a single call and a quad can tile its texture across many blocks.
// Layer 0 is the "missing texture" checker; layer i + 1 is names[i]. Textures
// are the RGBA8 .ktx files built from assets/textures/blocks (see
// cmake/Textures.cmake), sampled without filtering so pixel art stays
// crisp. Must be used on the thread that called bgfx::init and destroyed
// before bgfx::shutdown.
class BlockTextureArray
{
public:
    BlockTextureArray() = default;
    ~BlockTextureArray();

    BlockTextureArray(const BlockTextureArray&) = delete;
    BlockTextureArray& operator=(const BlockTextureArray&) = delete;
    BlockTextureArray(BlockTextureArray&&) = delete;
    BlockTextureArray& operator=(BlockTextureArray&&) = delete;

    // `names` are file names without extension, looked up as
    // assets/textures/blocks/<name>.ktx next to the executable. A texture that
    // can't be loaded, or doesn't match the size of the first one that did,
    // shows the checker instead. Returns false if texture arrays are
    // unsupported.
    bool load(const std::vector<std::string>& names);

    void destroy();

    [[nodiscard]] bgfx::TextureHandle handle() const { return m_handle; }

private:
    bgfx::TextureHandle m_handle = BGFX_INVALID_HANDLE;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_BLOCK_TEXTURES_HPP

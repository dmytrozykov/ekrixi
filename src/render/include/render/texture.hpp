#ifndef EKRIXI_RENDER_TEXTURE_HPP
#define EKRIXI_RENDER_TEXTURE_HPP

#include <span>
#include <string>

#include "core/core.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

enum class TextureFilter : core::U8
{
    Point, // crisp pixel art
    Linear,
};

// A texture on the GPU, either a single 2D image or an array of equally sized
// layers. Files are the .ktx textures built from assets/textures (see
// cmake/Textures.cmake), looked up relative to the executable directory. Like
// every render resource it must be used on the thread that created the
// Renderer and destroyed before the Renderer.
class Texture
{
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    // Any .ktx the backend can read, mips included. Empty on failure.
    [[nodiscard]] static Texture load2D(const std::string& path,
                                        TextureFilter filter);

    // Stacks the files into one 2D texture array, layer i being paths[i]. The
    // size comes from the first file that loads. Files must be square RGBA8
    // with a full mip chain; an empty path, a file that can't be loaded or one
    // whose size differs shows a magenta checker in its layer instead. Empty
    // if texture arrays are unsupported.
    [[nodiscard]] static Texture loadArray(std::span<const std::string> paths,
                                           TextureFilter filter);

    void destroy();

    [[nodiscard]] bool valid() const { return m_handle != kInvalidHandle; }

    [[nodiscard]] core::U16 layers() const { return m_layers; }

    // The id that ImGui::Image() takes to draw this (single-layer) texture.
    // Valid while the texture is.
    [[nodiscard]] core::U64 imguiId() const
    {
        return static_cast<core::U64>(m_handle) + 1;
    }

private:
    friend class Renderer;

    core::U16 m_handle = kInvalidHandle;
    core::U16 m_layers = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_TEXTURE_HPP

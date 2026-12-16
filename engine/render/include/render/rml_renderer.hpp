#ifndef EKRIXI_RENDER_RML_RENDERER_HPP
#define EKRIXI_RENDER_RML_RENDERER_HPP

#include <unordered_map>

#include <RmlUi/Core/RenderInterface.h>
// Defines Rml::Texture, which RmlUi otherwise only forward-declares and
// clang-tidy then confuses with render::Texture.
#include <RmlUi/Core/Texture.h>

#include "core/core.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"

namespace ekrixi::render
{

// Draws RmlUi's geometry with bgfx, on a view of its own above the world and
// below ImGui. Owned by Renderer, which hands it out through
// Renderer::beginUi(); it must be destroyed before bgfx shuts down, and the
// Rml context that uses it must be gone by then.
//
// Only the basic interface is implemented: no layers, filters, shaders or clip
// masks. The only images are the game's .ktx textures (LoadTexture) and the
// ones the font engine generates.
class RmlRenderer final : public Rml::RenderInterface
{
public:
    RmlRenderer() = default;
    ~RmlRenderer() override;

    RmlRenderer(const RmlRenderer&) = delete;
    RmlRenderer& operator=(const RmlRenderer&) = delete;
    RmlRenderer(RmlRenderer&&) = delete;
    RmlRenderer& operator=(RmlRenderer&&) = delete;

    // Needs a live bgfx.
    bool init();

    // Sets up the view for a frame of `width` x `height` pixels. Call before
    // the context's Render().
    void beginFrame(int width, int height);

    Rml::CompiledGeometryHandle
    CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                    Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry,
                        Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& textureDimensions,
                                   const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source,
                                       Rml::Vector2i sourceDimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

    void SetTransform(const Rml::Matrix4f* transform) override;

private:
    Shader m_shader;
    // Textures from LoadTexture, by handle.
    std::unordered_map<Rml::TextureHandle, Texture> m_loaded;
    core::U16 m_sampler = kInvalidHandle;
    // Bound for geometry without a texture.
    core::U16 m_white = kInvalidHandle;

    bool m_scissorEnabled = false;
    core::U16 m_scissorX = 0;
    core::U16 m_scissorY = 0;
    core::U16 m_scissorWidth = 0;
    core::U16 m_scissorHeight = 0;

    bool m_hasTransform = false;
    // Column-major like bgfx's, so its data() can be used as is.
    Rml::Matrix4f m_transform = Rml::Matrix4f::Identity();
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_RML_RENDERER_HPP

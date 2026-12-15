#ifndef EKRIXI_RENDER_MATERIAL_HPP
#define EKRIXI_RENDER_MATERIAL_HPP

#include <string>
#include <string_view>
#include <vector>

#include "render/render_state.hpp"
#include "render/shader.hpp"
#include "render/texture.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

// How a mesh is shaded: a Shader, the values of its uniforms and the
// fixed-function RenderState. Several meshes can share one Material.
//
// A Material does not own its Shader or Textures; they must outlive it, and
// must not move while it refers to them. Like every render resource it must
// be used on the thread that created the Renderer and destroyed before the
// Renderer.
class Material
{
public:
    Material() = default;

    explicit Material(const Shader& shader) : m_shader(&shader) {}

    ~Material();

    Material(const Material&) = delete;
    Material& operator=(const Material&) = delete;
    Material(Material&& other) noexcept;
    Material& operator=(Material&& other) noexcept;

    // `name` is the sampler uniform in the shader (e.g. "s_texColor"). Each
    // new name takes the next texture stage, in call order.
    void setTexture(std::string_view name, const Texture& texture);

    // `name` is a vec4 uniform in the shader.
    void setVector(std::string_view name, const Vec4& value);

    void setState(const RenderState& state);

    [[nodiscard]] const RenderState& state() const { return m_state; }

private:
    friend class Renderer;

    struct TextureSlot
    {
        std::string name;
        core::U16 uniform;
        const Texture* texture;
    };

    struct VectorParam
    {
        std::string name;
        core::U16 uniform;
        Vec4 value;
    };

    void release();

    const Shader* m_shader = nullptr;
    RenderState m_state;
    // Renewed by every change, from a counter shared by all materials, so the
    // Renderer can tell whether what it bound for an earlier draw still holds.
    core::U32 m_revision = 0;
    std::vector<TextureSlot> m_textures;
    std::vector<VectorParam> m_vectors;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_MATERIAL_HPP

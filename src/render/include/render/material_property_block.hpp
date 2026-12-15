#ifndef EKRIXI_RENDER_MATERIAL_PROPERTY_BLOCK_HPP
#define EKRIXI_RENDER_MATERIAL_PROPERTY_BLOCK_HPP

#include <string>
#include <string_view>
#include <vector>

#include "render/texture.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

// Per-draw overrides of a Material's values, so many objects can share one
// Material and still differ (tint, texture, ...). Only names the Material
// already sets are overridden; the others are ignored. Like Material it does
// not own the Textures it refers to.
class MaterialPropertyBlock
{
public:
    void setTexture(std::string_view name, const Texture& texture);
    void setVector(std::string_view name, const Vec4& value);

    void clear();

private:
    friend class Renderer;

    struct TextureOverride
    {
        std::string name;
        const Texture* texture;
    };

    struct VectorOverride
    {
        std::string name;
        Vec4 value;
    };

    std::vector<TextureOverride> m_textures;
    std::vector<VectorOverride> m_vectors;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_MATERIAL_PROPERTY_BLOCK_HPP

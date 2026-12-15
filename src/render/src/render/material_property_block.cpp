#include "render/material_property_block.hpp"

#include <algorithm>
#include <utility>

namespace ekrixi::render
{

void MaterialPropertyBlock::setTexture(std::string_view name,
                                       const Texture& texture)
{
    const auto existing =
        std::ranges::find(m_textures, name, &TextureOverride::name);
    if (existing != m_textures.end())
    {
        existing->texture = &texture;
        return;
    }
    m_textures.push_back({std::string(name), &texture});
}

void MaterialPropertyBlock::setVector(std::string_view name, const Vec4& value)
{
    const auto existing =
        std::ranges::find(m_vectors, name, &VectorOverride::name);
    if (existing != m_vectors.end())
    {
        existing->value = value;
        return;
    }
    m_vectors.push_back({std::string(name), value});
}

void MaterialPropertyBlock::clear()
{
    m_textures.clear();
    m_vectors.clear();
}

} // namespace ekrixi::render

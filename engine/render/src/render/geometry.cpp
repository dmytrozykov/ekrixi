#include "render/geometry.hpp"

#include <algorithm>

namespace ekrixi::render::detail
{

namespace
{

using core::U16;
using core::U32;

bgfx::Attrib::Enum toBgfx(VertexAttribute attribute)
{
    switch (attribute)
    {
    case VertexAttribute::Position:
        return bgfx::Attrib::Position;
    case VertexAttribute::Normal:
        return bgfx::Attrib::Normal;
    case VertexAttribute::Color0:
        return bgfx::Attrib::Color0;
    case VertexAttribute::Color1:
        return bgfx::Attrib::Color1;
    case VertexAttribute::TexCoord0:
        return bgfx::Attrib::TexCoord0;
    case VertexAttribute::TexCoord1:
        return bgfx::Attrib::TexCoord1;
    case VertexAttribute::TexCoord2:
        return bgfx::Attrib::TexCoord2;
    case VertexAttribute::TexCoord3:
        return bgfx::Attrib::TexCoord3;
    }
    return bgfx::Attrib::Position;
}

bgfx::AttribType::Enum toBgfx(AttributeType type)
{
    switch (type)
    {
    case AttributeType::U8:
        return bgfx::AttribType::Uint8;
    case AttributeType::I16:
        return bgfx::AttribType::Int16;
    case AttributeType::F32:
        return bgfx::AttribType::Float;
    }
    return bgfx::AttribType::Float;
}

} // namespace

bgfx::VertexLayout toBgfx(const VertexLayout& layout)
{
    bgfx::VertexLayout built;
    built.begin();
    for (const VertexLayout::Element& element : layout.elements())
    {
        built.add(toBgfx(element.attribute), element.count,
                  toBgfx(element.type), element.normalized);
    }
    built.end();
    return built;
}

std::vector<U32> toLineIndices(std::span<const U32> triangles)
{
    std::vector<U32> lines;
    lines.reserve(triangles.size() * 2);
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3)
    {
        for (std::size_t edge = 0; edge < 3; ++edge)
        {
            lines.push_back(triangles[i + edge]);
            lines.push_back(triangles[i + ((edge + 1) % 3)]);
        }
    }
    return lines;
}

std::vector<U16> narrowIndices(std::span<const U32> indices)
{
    std::vector<U16> narrow(indices.size());
    std::ranges::transform(indices, narrow.begin(),
                           [](U32 index) { return static_cast<U16>(index); });
    return narrow;
}

} // namespace ekrixi::render::detail

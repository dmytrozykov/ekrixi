#ifndef EKRIXI_RENDER_VERTEX_LAYOUT_HPP
#define EKRIXI_RENDER_VERTEX_LAYOUT_HPP

#include <vector>

#include "core/core.hpp"

namespace ekrixi::render
{

// Which shader input an attribute feeds (a_position, a_texcoord0, ...).
enum class VertexAttribute : core::U8
{
    Position,
    Normal,
    Color0,
    Color1,
    TexCoord0,
    TexCoord1,
    TexCoord2,
    TexCoord3,
};

enum class AttributeType : core::U8
{
    U8,
    I16,
    F32,
};

// How one vertex is laid out in memory: attributes in order, tightly packed.
// Must match both the C++ vertex struct and the shader's input list.
class VertexLayout
{
public:
    struct Element
    {
        VertexAttribute attribute;
        core::U8 count; // components, 1..4
        AttributeType type;
        bool normalized; // integers map to 0..1 (or -1..1) in the shader
        core::U16 offset;
    };

    VertexLayout& add(VertexAttribute attribute, core::U8 count,
                      AttributeType type, bool normalized = false)
    {
        m_elements.push_back({attribute, count, type, normalized, m_stride});
        m_stride = static_cast<core::U16>(m_stride + (count * sizeOf(type)));
        return *this;
    }

    // Bytes per vertex.
    [[nodiscard]] core::U16 stride() const { return m_stride; }

    [[nodiscard]] const std::vector<Element>& elements() const
    {
        return m_elements;
    }

    [[nodiscard]] static constexpr core::U8 sizeOf(AttributeType type)
    {
        switch (type)
        {
        case AttributeType::U8:
            return 1;
        case AttributeType::I16:
            return 2;
        case AttributeType::F32:
            return 4;
        }
        return 0;
    }

private:
    std::vector<Element> m_elements;
    core::U16 m_stride = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_VERTEX_LAYOUT_HPP

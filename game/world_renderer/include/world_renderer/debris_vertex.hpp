#ifndef EKRIXI_WORLD_RENDERER_DEBRIS_VERTEX_HPP
#define EKRIXI_WORLD_RENDERER_DEBRIS_VERTEX_HPP

#include <array>

#include "core/core.hpp"
#include "render/vertex_layout.hpp"

namespace ekrixi::world_renderer
{

// The vertices of the debris shader: debris pieces and extruded sprites.
struct DebrisVertex
{
    std::array<core::F32, 3> position;
    std::array<core::F32, 3> texCoord; // u, v, layer
    std::array<core::U8, 4> color;
};

inline render::VertexLayout debrisLayout()
{
    render::VertexLayout layout;
    layout.add(render::VertexAttribute::Position, 3, render::AttributeType::F32)
        .add(render::VertexAttribute::TexCoord0, 3, render::AttributeType::F32)
        .add(render::VertexAttribute::Color0, 4, render::AttributeType::U8,
             true);
    return layout;
}

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_DEBRIS_VERTEX_HPP

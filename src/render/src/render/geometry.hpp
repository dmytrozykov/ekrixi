#ifndef EKRIXI_RENDER_GEOMETRY_HPP
#define EKRIXI_RENDER_GEOMETRY_HPP

#include <span>
#include <vector>

#include <bgfx/bgfx.h>

#include "core/core.hpp"
#include "render/vertex_layout.hpp"

// Helpers shared by Mesh and MeshPool for turning geometry into bgfx buffers.
namespace ekrixi::render::detail
{

// Vertices up to this count can be indexed with 16 bits.
constexpr std::size_t kMaxVerticesFor16BitIndices = 65536;

bgfx::VertexLayout toBgfx(const VertexLayout& layout);

// The three edges of every triangle, as line pairs, for wireframe drawing.
std::vector<core::U32> toLineIndices(std::span<const core::U32> triangles);

// Each index cut to 16 bits; they must all fit.
std::vector<core::U16> narrowIndices(std::span<const core::U32> indices);

} // namespace ekrixi::render::detail

#endif // EKRIXI_RENDER_GEOMETRY_HPP

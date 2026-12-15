#ifndef EKRIXI_RENDER_MESH_HPP
#define EKRIXI_RENDER_MESH_HPP

#include <cstddef>
#include <span>

#include "core/core.hpp"
#include "render/types.hpp"
#include "render/vertex_layout.hpp"

namespace ekrixi::render
{

// Triangle geometry on the GPU. The buffers are static: to change the
// geometry, upload again. Like every render resource it must be used on the
// thread that created the Renderer and destroyed before the Renderer.
class Mesh
{
public:
    Mesh() = default;
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    // Replaces the geometry. `Vertex` is whatever struct `layout` describes;
    // a size mismatch is refused. Empty `indices` just frees the buffers.
    // Returns false (leaving the mesh empty) on failure.
    template <typename Vertex>
    bool upload(std::span<const Vertex> vertices, const VertexLayout& layout,
                std::span<const core::U32> indices)
    {
        if (sizeof(Vertex) != layout.stride())
        {
            destroy();
            return false;
        }
        return uploadBytes(std::as_bytes(vertices), layout, indices);
    }

    void destroy();

    [[nodiscard]] bool empty() const { return m_indexCount == 0; }

    [[nodiscard]] core::U32 indexCount() const { return m_indexCount; }

private:
    friend class Renderer;

    bool uploadBytes(std::span<const std::byte> vertices,
                     const VertexLayout& layout,
                     std::span<const core::U32> indices);

    core::U16 m_vertexBuffer = kInvalidHandle;
    core::U16 m_indexBuffer = kInvalidHandle;
    // The same triangles as edges, for wireframe.
    core::U16 m_lineIndexBuffer = kInvalidHandle;
    core::U32 m_indexCount = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_MESH_HPP

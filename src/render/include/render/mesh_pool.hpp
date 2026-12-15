#ifndef EKRIXI_RENDER_MESH_POOL_HPP
#define EKRIXI_RENDER_MESH_POOL_HPP

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "core/core.hpp"
#include "render/types.hpp"
#include "render/vertex_layout.hpp"

namespace ekrixi::render
{

class MeshPool;

// Triangle geometry stored in a MeshPool: a range of the pool's shared
// buffers rather than buffers of its own. Meshes of one pool page draw one
// after another without switching buffers. Give the range back by destroying
// the mesh, or by uploading empty geometry into it.
class PooledMesh
{
public:
    PooledMesh() = default;
    ~PooledMesh();

    PooledMesh(const PooledMesh&) = delete;
    PooledMesh& operator=(const PooledMesh&) = delete;
    PooledMesh(PooledMesh&& other) noexcept;
    PooledMesh& operator=(PooledMesh&& other) noexcept;

    [[nodiscard]] bool empty() const { return m_indexCount == 0; }

    [[nodiscard]] core::U32 indexCount() const { return m_indexCount; }

private:
    friend class MeshPool;
    friend class Renderer;

    void release();

    MeshPool* m_pool = nullptr;
    std::size_t m_page = 0;
    // The page's buffers, copied here so drawing needs no lookup.
    core::U16 m_vertexBuffer = kInvalidHandle;
    core::U16 m_indexBuffer = kInvalidHandle;
    core::U32 m_firstVertex = 0;
    core::U32 m_vertexCount = 0;
    // The triangles, then the same triangles as edges (2 * m_indexCount
    // indices) for wireframe.
    core::U32 m_firstIndex = 0;
    core::U32 m_indexCount = 0;
};

// Keeps the geometry of many meshes with one vertex layout in a few large
// GPU buffers ("pages"), so drawing them doesn't switch buffers per mesh.
// Pages are created as meshes need room and kept until the pool is destroyed.
//
// Like every render resource it must be used on the thread that created the
// Renderer and destroyed before it, and it must outlive its meshes. It can't
// move, as its meshes point to it.
class MeshPool
{
public:
    // A page fits `verticesPerPage` vertices; a mesh bigger than that gets a
    // page of its own.
    explicit MeshPool(VertexLayout layout,
                      core::U32 verticesPerPage = kDefaultVerticesPerPage);
    ~MeshPool();

    MeshPool(const MeshPool&) = delete;
    MeshPool& operator=(const MeshPool&) = delete;
    MeshPool(MeshPool&&) = delete;
    MeshPool& operator=(MeshPool&&) = delete;

    // Replaces the geometry of `mesh`, which may belong to another pool or
    // none. Indices count from the mesh's first vertex. `Vertex` is the struct
    // the pool's layout describes; a size mismatch is refused. Empty
    // `indices` just frees the mesh's range. Returns false (leaving the mesh
    // empty) on failure.
    template <typename Vertex>
    bool upload(PooledMesh& mesh, std::span<const Vertex> vertices,
                std::span<const core::U32> indices)
    {
        if (sizeof(Vertex) != m_layout.stride())
        {
            mesh.release();
            return false;
        }
        return uploadBytes(mesh, std::as_bytes(vertices), indices);
    }

    [[nodiscard]] std::size_t pageCount() const { return m_pages.size(); }

    static constexpr core::U32 kDefaultVerticesPerPage = 1U << 19U;

private:
    friend class PooledMesh;

    struct Page;

    bool uploadBytes(PooledMesh& mesh, std::span<const std::byte> vertices,
                     std::span<const core::U32> indices);

    // A page with room for the counts, created if none has it; nullptr when
    // a new page can't be created.
    Page* place(PooledMesh& mesh, core::U32 vertexCount, core::U32 indexCount,
                bool wideIndices);

    void free(const PooledMesh& mesh);

    VertexLayout m_layout;
    core::U32 m_verticesPerPage;
    std::vector<std::unique_ptr<Page>> m_pages;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_MESH_POOL_HPP

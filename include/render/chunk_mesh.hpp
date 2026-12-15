#ifndef EKRIXI_RENDER_CHUNK_MESH_HPP
#define EKRIXI_RENDER_CHUNK_MESH_HPP

#include <bgfx/bgfx.h>

#include "core/core.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"

namespace ekrixi::render
{

// The GPU copy of one chunk's mesh. Buffers are static: to change a chunk,
// remesh it and upload again. Must be used on the thread that called
// bgfx::init and destroyed before bgfx::shutdown.
class ChunkMesh
{
public:
    ChunkMesh() = default;
    ~ChunkMesh();

    ChunkMesh(const ChunkMesh&) = delete;
    ChunkMesh& operator=(const ChunkMesh&) = delete;
    ChunkMesh(ChunkMesh&&) = delete;
    ChunkMesh& operator=(ChunkMesh&&) = delete;

    // Replaces the current buffers. An empty mesh just frees them.
    void upload(const world::ChunkMeshData& data);

    // Draws the mesh at the chunk's world position with the given program,
    // state and block texture array. Does nothing for an empty mesh.
    void submit(bgfx::ViewId view, bgfx::ProgramHandle program,
                bgfx::UniformHandle sampler, bgfx::TextureHandle texture,
                core::U64 state, const world::ChunkPos& position) const;

    void destroy();

    [[nodiscard]] bool empty() const { return m_indexCount == 0; }

private:
    bgfx::VertexBufferHandle m_vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle m_indices = BGFX_INVALID_HANDLE;
    core::U32 m_indexCount = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_CHUNK_MESH_HPP

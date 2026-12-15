#ifndef EKRIXI_WORLD_CHUNK_RENDERER_HPP
#define EKRIXI_WORLD_CHUNK_RENDERER_HPP

#include <unordered_map>

#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"

namespace ekrixi::world
{

// Draws chunks: keeps one GPU mesh per chunk, all in one shared MeshPool,
// plus the shader, block texture array and material they all share. It is the
// world's side of the render module and the only place that knows how a chunk
// vertex is laid out.
//
// Must be created after the render::Renderer and destroyed before it.
class ChunkRenderer
{
public:
    ChunkRenderer();
    ~ChunkRenderer() = default;

    ChunkRenderer(const ChunkRenderer&) = delete;
    ChunkRenderer& operator=(const ChunkRenderer&) = delete;
    ChunkRenderer(ChunkRenderer&&) = delete;
    ChunkRenderer& operator=(ChunkRenderer&&) = delete;

    // Builds the chunk shader and the block texture array (layer 0 is the
    // "missing texture" checker, layer i + 1 is registry.textureNames()[i]).
    // Returns false, and logs why, if either can't be created.
    bool init(const BlockRegistry& registry);

    // Replaces the GPU mesh of the chunk at `position`. An empty mesh removes
    // it.
    void upload(const ChunkPos& position, const ChunkMeshData& data);

    void remove(const ChunkPos& position);

    // Drops every chunk mesh.
    void clear();

    // Submits the chunk meshes inside `frustum` to the renderer's current
    // frame. Returns how many were submitted.
    std::size_t draw(render::Renderer& renderer,
                     const render::Frustum& frustum) const;

    [[nodiscard]] std::size_t meshCount() const { return m_meshes.size(); }

private:
    // Declared so that, destroyed in reverse order, the material goes before
    // the shader and texture it refers to, and the meshes before their pool.
    render::Shader m_shader;
    render::Texture m_textures;
    render::Material m_material;
    render::MeshPool m_pool;
    std::unordered_map<ChunkPos, render::PooledMesh, ChunkPosHash> m_meshes;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_RENDERER_HPP

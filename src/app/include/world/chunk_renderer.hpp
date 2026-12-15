#ifndef EKRIXI_WORLD_CHUNK_RENDERER_HPP
#define EKRIXI_WORLD_CHUNK_RENDERER_HPP

#include <unordered_map>

#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"

namespace ekrixi::world
{

// Draws chunks: keeps one range of packed quads per chunk, all in one shared
// BufferPool, plus the shader, block texture array and material they all
// share. The chunk shader pulls the corners of every quad from that buffer, so
// chunks have no vertex or index buffers. It is the world's side of the render
// module and the only place that knows how a chunk is drawn.
//
// Must be created after the render::Renderer and destroyed before it.
class ChunkRenderer
{
public:
    ChunkRenderer() = default;
    ~ChunkRenderer() = default;

    ChunkRenderer(const ChunkRenderer&) = delete;
    ChunkRenderer& operator=(const ChunkRenderer&) = delete;
    ChunkRenderer(ChunkRenderer&&) = delete;
    ChunkRenderer& operator=(ChunkRenderer&&) = delete;

    // Builds the chunk shader and the block texture array (layer 0 is the
    // "missing texture" checker, layer i + 1 is registry.textureNames()[i]).
    // Returns false, and logs why, if either can't be created or `renderer`
    // can't run pulled draws.
    bool init(const render::Renderer& renderer, const BlockRegistry& registry);

    // Replaces the GPU quads of the chunk at `position`. An empty mesh
    // removes them.
    void upload(const ChunkPos& position, const ChunkMeshData& data);

    void remove(const ChunkPos& position);

    // Drops every chunk's quads.
    void clear();

    // Submits the chunk meshes inside `frustum` to the renderer's current
    // frame. Returns how many were submitted.
    std::size_t draw(render::Renderer& renderer,
                     const render::Frustum& frustum) const;

    [[nodiscard]] std::size_t meshCount() const { return m_meshes.size(); }

private:
    // Declared so that, destroyed in reverse order, the material goes before
    // the shader and texture it refers to, and the quads before their pool.
    render::Shader m_shader;
    render::Texture m_textures;
    render::Material m_material;
    render::BufferPool m_pool;
    std::unordered_map<ChunkPos, render::PooledBuffer, ChunkPosHash> m_meshes;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_RENDERER_HPP

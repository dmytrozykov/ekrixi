#include "world/chunk_renderer.hpp"

#include <string>
#include <vector>

#include <SDL3/SDL.h>

namespace ekrixi::world
{

namespace
{

using core::F32;

// Must match ChunkVertex and the chunk shaders.
const render::VertexLayout& chunkLayout()
{
    static const render::VertexLayout kLayout = []
    {
        render::VertexLayout built;
        built
            .add(render::VertexAttribute::Position, 3,
                 render::AttributeType::F32)
            .add(render::VertexAttribute::TexCoord0, 3,
                 render::AttributeType::F32)
            .add(render::VertexAttribute::Color0, 4, render::AttributeType::U8,
                 true);
        return built;
    }();
    return kLayout;
}

static_assert(sizeof(ChunkVertex) == 28,
              "ChunkVertex must be tightly packed to match the vertex layout");

} // namespace

ChunkRenderer::ChunkRenderer() : m_pool(chunkLayout()) {}

bool ChunkRenderer::init(const BlockRegistry& registry)
{
    m_shader = render::Shader::load("chunk");
    if (!m_shader.valid())
    {
        return false;
    }

    // Layer 0 has no file: it is the "missing texture" checker.
    std::vector<std::string> paths{""};
    for (const std::string& name : registry.textureNames())
    {
        paths.push_back("assets/textures/blocks/" + name + ".ktx");
    }
    m_textures =
        render::Texture::loadArray(paths, render::TextureFilter::Point);
    if (!m_textures.valid())
    {
        return false;
    }

    m_material = render::Material(m_shader);
    m_material.setTexture("s_texColor", m_textures);
    m_material.setState({.cull = render::CullMode::Back});
    return true;
}

void ChunkRenderer::upload(const ChunkPos& position, const ChunkMeshData& data)
{
    if (data.indices.empty())
    {
        remove(position);
        return;
    }

    render::PooledMesh& mesh = m_meshes[position];
    if (!m_pool.upload<ChunkVertex>(mesh, data.vertices, data.indices))
    {
        SDL_Log("Failed to upload the mesh of chunk (%d, %d, %d)",
                static_cast<int>(position.x), static_cast<int>(position.y),
                static_cast<int>(position.z));
        remove(position);
    }
}

void ChunkRenderer::remove(const ChunkPos& position)
{
    m_meshes.erase(position);
}

void ChunkRenderer::clear()
{
    m_meshes.clear();
}

std::size_t ChunkRenderer::draw(render::Renderer& renderer,
                                const render::Frustum& frustum) const
{
    std::size_t drawn = 0;
    for (const auto& [position, mesh] : m_meshes)
    {
        const bx::Vec3 min{static_cast<F32>(position.x * kChunkSize),
                           static_cast<F32>(position.y * kChunkSize),
                           static_cast<F32>(position.z * kChunkSize)};
        const bx::Vec3 max{min.x + kChunkSize, min.y + kChunkSize,
                           min.z + kChunkSize};
        if (!frustum.intersectsBox(min, max))
        {
            continue;
        }
        ++drawn;
        const render::Mat4 model = render::Mat4::translation(
            static_cast<F32>(position.x * kChunkSize),
            static_cast<F32>(position.y * kChunkSize),
            static_cast<F32>(position.z * kChunkSize));
        renderer.drawMesh(mesh, m_material, model);
    }
    return drawn;
}

} // namespace ekrixi::world

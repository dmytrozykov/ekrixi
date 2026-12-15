#include "world/chunk_renderer.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

namespace ekrixi::world
{

namespace
{

using core::F32;

// Must match the chunk shader: a quad record is kQuadWords words, and the
// shader makes 6 vertices out of it (12 edge ends in the wireframe view).
constexpr render::PullLayout kQuadLayout = {
    .wordsPerItem = kQuadWords, .triangleVertices = 6, .lineVertices = 12};

} // namespace

bool ChunkRenderer::init(const BlockRegistry& registry)
{
    if (!render::Renderer::supportsPulling())
    {
        SDL_Log("Chunk rendering needs vertex pulling (storage buffers and "
                "gl_VertexID in vertex shaders), which this device lacks");
        return false;
    }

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
    m_waterShader = render::Shader::load("water");
    if (!m_waterShader.valid())
    {
        return false;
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

    // Water is seen from both sides, and doesn't hide what is behind it from
    // the depth test.
    m_waterMaterial = render::Material(m_waterShader);
    m_waterMaterial.setTexture("s_texColor", m_textures);
    m_waterMaterial.setState({.cull = render::CullMode::None,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    setWater({});
    return true;
}

void ChunkRenderer::setWater(const WaterView& water)
{
    const render::Vec4 value{.x = water.level,
                             .y = water.camera.x,
                             .z = water.camera.y,
                             .w = water.camera.z};
    m_material.setVector("u_water", value);
    m_waterMaterial.setVector("u_water", value);
}

void ChunkRenderer::upload(const ChunkPos& position, const ChunkMeshData& data)
{
    if (data.quadData.empty() && data.translucentQuadData.empty())
    {
        remove(position);
        return;
    }

    ChunkMesh& mesh = m_meshes[position];
    if (!m_pool.upload(mesh.opaque, data.quadData) ||
        !m_pool.upload(mesh.translucent, data.translucentQuadData))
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
                                const render::Frustum& frustum,
                                const bx::Vec3& viewer) const
{
    struct Visible
    {
        const ChunkMesh* mesh;
        render::Mat4 model;
        F32 distance; // squared, from the viewer to the chunk's centre
    };

    std::vector<Visible> visible;
    visible.reserve(m_meshes.size());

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
        const F32 half = kChunkSize * 0.5F;
        const F32 dx = min.x + half - viewer.x;
        const F32 dy = min.y + half - viewer.y;
        const F32 dz = min.z + half - viewer.z;
        visible.push_back({&mesh,
                           render::Mat4::translation(min.x, min.y, min.z),
                           (dx * dx) + (dy * dy) + (dz * dz)});
    }

    for (const Visible& chunk : visible)
    {
        renderer.drawPulled(chunk.mesh->opaque, kQuadLayout, m_material,
                            chunk.model);
    }

    std::ranges::sort(visible, [](const Visible& a, const Visible& b)
                      { return a.distance > b.distance; });
    for (const Visible& chunk : visible)
    {
        renderer.drawPulled(chunk.mesh->translucent, kQuadLayout,
                            m_waterMaterial, chunk.model);
    }
    return visible.size();
}

} // namespace ekrixi::world

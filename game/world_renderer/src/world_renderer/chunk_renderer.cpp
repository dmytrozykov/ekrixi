#include "world_renderer/chunk_renderer.hpp"

#include <algorithm>
#include <ranges>

#include <SDL3/SDL.h>
#include <tracy/Tracy.hpp>

#include "world_renderer/world_shaders.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::F32;
using core::U32;
using core::U8;

// Must match shaders/vs_prop.sc: 12 triangles per prop, whatever its kind, or
// their 36 edges in the wireframe view.
constexpr render::PullLayout kPropLayout = {
    .wordsPerItem = kPropWords, .triangleVertices = 36, .lineVertices = 72};

} // namespace

bool ChunkRenderer::init()
{
    m_waterShader = render::Shader::load(worldShaders(), "water");
    m_propShader = render::Shader::load(worldShaders(), "prop");
    if (!m_waterShader.valid() || !m_propShader.valid())
    {
        return false;
    }

    const render::Texture& textures = m_resources->textures();
    m_material = render::Material(m_resources->chunkShader());
    m_material.setTexture("s_texColor", textures);
    m_material.setState({.cull = render::CullMode::Back});

    // The prisms are closed, so like the cubes they are seen from outside.
    m_hexMaterial = render::Material(m_resources->hexShader());
    m_hexMaterial.setTexture("s_texColor", textures);
    m_hexMaterial.setState({.cull = render::CullMode::Back});

    // Props are thin and seen from both sides.
    m_propMaterial = render::Material(m_propShader);
    m_propMaterial.setTexture("s_texColor", textures);
    m_propMaterial.setState({.cull = render::CullMode::None});

    // Water is seen from both sides, and doesn't hide what is behind it from
    // the depth test.
    m_waterMaterial = render::Material(m_waterShader);
    m_waterMaterial.setTexture("s_texColor", textures);
    m_waterMaterial.setState({.cull = render::CullMode::None,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    return true;
}

void ChunkRenderer::setWater(const WaterView& water)
{
    const render::Vec4 value = waterUniform(water);
    m_material.setVector("u_water", value);
    m_waterMaterial.setVector("u_water", value);
    m_hexMaterial.setVector("u_water", value);
    m_propMaterial.setVector("u_water", value);
}

void ChunkRenderer::reset(const TreeCrownParams& crown)
{
    m_queue.reset(crown);
    m_meshes.clear();
    m_leafSpots.clear();
    m_stats = {};
    m_streamBudgetMs = kDefaultStreamBudgetMs;
}

void ChunkRenderer::setStreamBudgetMs(core::F64 ms)
{
    m_streamBudgetMs = std::max(ms, 0.0);
}

void ChunkRenderer::schedule(World& world, const bx::Vec3& viewer,
                             const ColumnPriority& priority)
{
    ZoneScopedN("ChunkRenderer::schedule");
    const auto unloaded = [&world](const auto& entry)
    {
        return !world.columnLoaded(entry.first.x, entry.first.z);
    };
    std::erase_if(m_meshes, unloaded);
    std::erase_if(m_leafSpots, unloaded);
    m_queue.dropUnloaded(world);
    m_queue.start(world, viewer, priority);
}

void ChunkRenderer::uploadFinished(const World& world)
{
    ZoneScopedN("ChunkRenderer::uploadFinished");
    const core::U64 start = SDL_GetPerformanceCounter();
    // Taking in columns comes out of the same budget.
    const core::F64 left =
        std::max(m_streamBudgetMs - world.stats().generateMs, 0.0);
    const core::U64 deadline =
        start +
        static_cast<core::U64>(
            left * static_cast<core::F64>(SDL_GetPerformanceFrequency()) /
            1000.0);

    int uploaded = 0;
    m_queue.collect(
        deadline,
        [this, &uploaded](const ChunkPos& position, const ChunkMeshData& data)
        {
            upload(position, data);
            if (data.blobData.empty())
            {
                m_leafSpots.erase(position);
            }
            else
            {
                m_leafSpots[position] = leafSpots(data, position);
            }
            ++uploaded;
        });
    m_stats.meshMs = core::msSince(start);
    m_stats.meshedChunks = uploaded;
    m_stats.meshes = m_meshes.size();
    m_stats.workers = m_jobs->workers();
    m_stats.pendingMeshes = m_queue.pending();
    m_stats.meshesInFlight = static_cast<int>(m_queue.inFlight());
    m_stats.failedMeshes = m_queue.failed();
}

void ChunkRenderer::upload(const ChunkPos& position, const ChunkMeshData& data)
{
    if (data.quadData.empty() && data.translucentQuadData.empty() &&
        data.hexData.empty() && data.propData.empty() &&
        data.branchData.empty() && data.blobData.empty())
    {
        m_meshes.erase(position);
        return;
    }

    if (!uploadMesh(m_meshes[position], data))
    {
        SDL_Log("Failed to upload the mesh of chunk (%d, %d, %d)",
                static_cast<int>(position.x), static_cast<int>(position.y),
                static_cast<int>(position.z));
        m_meshes.erase(position);
    }
}

bool ChunkRenderer::uploadMesh(ChunkMesh& mesh, const ChunkMeshData& data)
{
    mesh.faceQuads = data.faceQuads;
    render::BufferPool& pool = m_resources->pool();
    return pool.upload(mesh.opaque, data.quadData) &&
           pool.upload(mesh.translucent, data.translucentQuadData) &&
           pool.upload(mesh.hex, data.hexData) &&
           pool.upload(mesh.props, data.propData) &&
           pool.upload(mesh.branches, data.branchData) &&
           pool.upload(mesh.blobs, data.blobData);
}

std::size_t ChunkRenderer::draw(render::Renderer& renderer,
                                const render::Frustum& frustum,
                                const bx::Vec3& viewer)
{
    ZoneScopedN("ChunkRenderer::draw");

    struct Visible
    {
        const ChunkMesh* mesh;
        render::Mat4 model;
        F32 distance; // squared, from the viewer to the chunk's centre
        U8 seen;      // faces of the chunk the viewer can see, see Face
    };

    std::vector<Visible> visible;
    visible.reserve(m_meshes.size());

    for (const auto& [position, mesh] : m_meshes)
    {
        const bx::Vec3 min{static_cast<F32>(position.x * kChunkSize),
                           static_cast<F32>(position.y * kChunkSize),
                           static_cast<F32>(position.z * kChunkSize)};
        bx::Vec3 max{min.x + kChunkSize, min.y + kChunkSize,
                     min.z + kChunkSize};
        bx::Vec3 low = min;
        if (!mesh.branches.empty() || !mesh.blobs.empty())
        {
            // A crown reaches out of the chunk of the top of its trunk.
            low = {min.x - kCrownReachSide, min.y - kCrownReachSide,
                   min.z - kCrownReachSide};
            max = {max.x + kCrownReachSide, max.y + kCrownReachUp,
                   max.z + kCrownReachSide};
        }
        if (!frustum.intersectsBox(low, max))
        {
            continue;
        }
        const F32 half = kChunkSize * 0.5F;
        const F32 dx = min.x + half - viewer.x;
        const F32 dy = min.y + half - viewer.y;
        const F32 dz = min.z + half - viewer.z;
        visible.push_back(
            {&mesh, render::Mat4::translation(min.x, min.y, min.z),
             (dx * dx) + (dy * dy) + (dz * dz),
             facesSeenFrom(position, viewer.x, viewer.y, viewer.z)});
    }

    // Nearest first, so the depth test rejects what is behind. Drawing one
    // material at a time lets the renderer keep its bindings between chunks.
    std::ranges::sort(visible, [](const Visible& a, const Visible& b)
                      { return a.distance < b.distance; });

    const auto drawAll = [&](render::PooledBuffer ChunkMesh::* stream,
                             const render::PullLayout& layout,
                             const render::Material& material)
    {
        for (const Visible& chunk : visible)
        {
            renderer.drawPulled(chunk.mesh->*stream, layout, material,
                                chunk.model);
        }
    };

    for (const Visible& chunk : visible)
    {
        if (!m_faceCulling)
        {
            renderer.drawPulled(chunk.mesh->opaque, kQuadLayout, m_material,
                                chunk.model);
            continue;
        }
        const QuadRuns runs = faceRuns(chunk.mesh->faceQuads, chunk.seen);
        for (U32 i = 0; i < runs.size; ++i)
        {
            renderer.drawPulled(chunk.mesh->opaque, kQuadLayout, m_material,
                                chunk.model, runs.runs.at(i).first,
                                runs.runs.at(i).count);
        }
    }
    drawAll(&ChunkMesh::hex, kHexLayout, m_hexMaterial);
    drawAll(&ChunkMesh::props, kPropLayout, m_propMaterial);
    m_crownDraws.clear();
    for (const Visible& chunk : visible)
    {
        m_crownDraws.push_back({.branches = &chunk.mesh->branches,
                                .blobs = &chunk.mesh->blobs,
                                .model = chunk.model});
    }
    m_vegetation->drawCrowns(renderer, m_crownDraws);

    // Water blends over what is behind it, so farthest first.
    for (const Visible& chunk : std::views::reverse(visible))
    {
        renderer.drawPulled(chunk.mesh->translucent, kQuadLayout,
                            m_waterMaterial, chunk.model);
    }
    m_stats.drawnMeshes = visible.size();
    return visible.size();
}

} // namespace ekrixi::world_renderer

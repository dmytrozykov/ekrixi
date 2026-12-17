#include "world_renderer/chunk_renderer.hpp"

#include <algorithm>
#include <cmath>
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

// Every face of a chunk, for drawing without face culling.
constexpr U8 kAllSeen = 0b111111U;

// Must match shaders/vs_prop.sc: 12 triangles per prop, whatever its kind, or
// their 36 edges in the wireframe view. vs_prop_low.sc has 4 and 12.
constexpr render::PullLayout kPropLayout = {
    .wordsPerItem = kPropWords, .triangleVertices = 36, .lineVertices = 72};
constexpr render::PullLayout kPropLowLayout = {
    .wordsPerItem = kPropWords, .triangleVertices = 12, .lineVertices = 24};

} // namespace

bool ChunkRenderer::init()
{
    m_propShader = render::Shader::load(worldShaders(), "prop");
    m_propLowShader = render::Shader::load(worldShaders(), "prop_low");
    if (!m_propShader.valid() || !m_propLowShader.valid())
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
    const auto propMaterial = [&textures](const render::Shader& shader)
    {
        render::Material material(shader);
        material.setTexture("s_texColor", textures);
        material.setState({.cull = render::CullMode::None});
        return material;
    };
    m_propMaterial = propMaterial(m_propShader);
    m_propLowMaterial = propMaterial(m_propLowShader);
    m_grassMaterial = propMaterial(m_propShader);
    m_grassLowMaterial = propMaterial(m_propLowShader);
    setLod(m_lod, m_vegetationLod);

    // Water is seen from both sides, and doesn't hide what is behind it from
    // the depth test.
    m_waterMaterial = render::Material(m_resources->waterShader());
    m_waterMaterial.setTexture("s_texColor", textures);
    m_waterMaterial.setState({.cull = render::CullMode::None,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    return true;
}

void ChunkRenderer::setWater(const WaterView& water)
{
    setWaterUniforms(m_material, water);
    setWaterUniforms(m_waterMaterial, water);
    setWaterUniforms(m_hexMaterial, water);
    setWaterUniforms(m_propMaterial, water);
    setWaterUniforms(m_propLowMaterial, water);
    setWaterUniforms(m_grassMaterial, water);
    setWaterUniforms(m_grassLowMaterial, water);
}

void ChunkRenderer::setLod(const LodSettings& lod,
                           const VegetationLodSettings& vegetation)
{
    m_lod = lod;
    m_vegetationLod = vegetation;
    const render::Vec4 items = {.x = lod.itemFadeStart,
                                .y = lod.itemFadeEnd,
                                .z = lod.itemLowDistance,
                                .w = 0.0F};
    const render::Vec4 grass = {.x = vegetation.fadeStart,
                                .y = vegetation.fadeEnd,
                                .z = vegetation.lowDistance,
                                .w = 0.0F};
    m_propMaterial.setVector("u_fade", items);
    m_propLowMaterial.setVector("u_fade", items);
    m_grassMaterial.setVector("u_fade", grass);
    m_grassLowMaterial.setVector("u_fade", grass);
}

void ChunkRenderer::reset(const TreeCrownParams& crown)
{
    m_queue.reset(crown);
    m_meshes.clear();
    m_visible.clear();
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
        data.grassData.empty() && data.trunkHexData.empty() &&
        data.skirtQuadData.empty() && data.branchData.empty() &&
        data.blobData.empty())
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
    mesh.skirtFaceQuads = data.skirtFaceQuads;
    render::BufferPool& pool = m_resources->pool();
    return pool.upload(mesh.opaque, data.quadData) &&
           pool.upload(mesh.skirts, data.skirtQuadData) &&
           pool.upload(mesh.translucent, data.translucentQuadData) &&
           pool.upload(mesh.hex, data.hexData) &&
           pool.upload(mesh.trunks, data.trunkHexData) &&
           pool.upload(mesh.trees, data.treeData) &&
           pool.upload(mesh.props, data.propData) &&
           pool.upload(mesh.grass, data.grassData) &&
           pool.upload(mesh.branches, data.branchData) &&
           pool.upload(mesh.blobs, data.blobData);
}

bool ChunkRenderer::columnReady(const World& world, core::I32 x,
                                core::I32 z) const
{
    if (!world.columnLoaded(x, z))
    {
        return false;
    }
    for (core::I32 y = world.config().minChunkY; y < world.config().maxChunkY;
         ++y)
    {
        const ChunkPos position{.x = x, .y = y, .z = z};
        const Chunk* chunk = world.chunk(position);
        if (chunk != nullptr && (chunk->isDirty() || m_queue.meshing(position)))
        {
            return false;
        }
    }
    return true;
}

std::size_t ChunkRenderer::drawOpaque(render::Renderer& renderer,
                                      const render::Frustum& frustum,
                                      const render::DepthPyramid& occlusion,
                                      const bx::Vec3& viewer,
                                      const LodCover& cover)
{
    ZoneScopedN("ChunkRenderer::drawOpaque");
    collectVisible(frustum, occlusion, viewer, cover);
    drawQuads(renderer);
    drawHexes(renderer);
    drawProps(renderer, &ChunkMesh::props, m_lod.itemLowDistance,
              m_lod.itemFadeEnd, m_propMaterial, m_propLowMaterial);
    drawProps(renderer, &ChunkMesh::grass, m_vegetationLod.lowDistance,
              m_vegetationLod.fadeEnd, m_grassMaterial, m_grassLowMaterial);
    drawTrees(renderer);
    m_stats.drawnMeshes = m_visible.size();
    return m_visible.size();
}

void ChunkRenderer::collectVisible(const render::Frustum& frustum,
                                   const render::DepthPyramid& occlusion,
                                   const bx::Vec3& viewer,
                                   const LodCover& cover)
{
    m_visible.clear();
    m_stats.occludedMeshes = 0;
    for (const auto& [position, mesh] : m_meshes)
    {
        if (!cover.draws(0, position.x, position.z))
        {
            continue;
        }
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
        if (!mesh.trees.empty())
        {
            // A sprite stands for the trunk too, which may start below.
            low.y -= kChunkSize * 0.5F;
        }
        if (!frustum.intersectsBox(low, max))
        {
            continue;
        }
        if (occlusion.occluded(low, max))
        {
            ++m_stats.occludedMeshes;
            continue;
        }
        const F32 half = kChunkSize * 0.5F;
        const F32 dx = min.x + half - viewer.x;
        const F32 dy = min.y + half - viewer.y;
        const F32 dz = min.z + half - viewer.z;
        const F32 nx = std::max(std::abs(dx) - half, 0.0F);
        const F32 ny = std::max(std::abs(dy) - half, 0.0F);
        const F32 nz = std::max(std::abs(dz) - half, 0.0F);
        const F32 fx = std::abs(dx) + half;
        const F32 fy = std::abs(dy) + half;
        const F32 fz = std::abs(dz) + half;
        m_visible.push_back(
            {&mesh, render::Mat4::translation(min.x, min.y, min.z),
             (dx * dx) + (dy * dy) + (dz * dz),
             (nx * nx) + (ny * ny) + (nz * nz),
             (fx * fx) + (fy * fy) + (fz * fz),
             m_faceCulling
                 ? facesSeenFrom(position, viewer.x, viewer.y, viewer.z)
                 : kAllSeen,
             cover.skirtFaces(0, position.x, position.z)});
    }

    // Nearest first, so the depth test rejects what is behind. Drawing one
    // material at a time lets the renderer keep its bindings between chunks.
    std::ranges::sort(m_visible, [](const Visible& a, const Visible& b)
                      { return a.distance < b.distance; });
}

void ChunkRenderer::drawRuns(render::Renderer& renderer,
                             const render::PooledBuffer& buffer,
                             const std::array<U32, kFaceCount>& faceQuads,
                             U8 faces, const render::Mat4& model) const
{
    const QuadRuns runs = faceRuns(faceQuads, faces);
    for (U32 i = 0; i < runs.size; ++i)
    {
        renderer.drawPulled(buffer, kQuadLayout, m_material, model,
                            runs.runs.at(i).first, runs.runs.at(i).count);
    }
}

void ChunkRenderer::drawQuads(render::Renderer& renderer) const
{
    for (const Visible& chunk : m_visible)
    {
        drawRuns(renderer, chunk.mesh->opaque, chunk.mesh->faceQuads,
                 chunk.seen, chunk.model);
    }
    for (const Visible& chunk : m_visible)
    {
        drawRuns(renderer, chunk.mesh->skirts, chunk.mesh->skirtFaceQuads,
                 static_cast<U8>(chunk.seen & chunk.skirts), chunk.model);
    }
}

void ChunkRenderer::drawHexes(render::Renderer& renderer) const
{
    for (const Visible& chunk : m_visible)
    {
        renderer.drawPulled(chunk.mesh->hex, kHexLayout, m_hexMaterial,
                            chunk.model);
    }
    // Far chunks have sprites for trees, so no trunks.
    const F32 spriteSq = m_lod.treeSpriteDistance * m_lod.treeSpriteDistance;
    for (const Visible& chunk : m_visible)
    {
        if (chunk.distance < spriteSq)
        {
            renderer.drawPulled(chunk.mesh->trunks, kHexLayout, m_hexMaterial,
                                chunk.model);
        }
    }
}

void ChunkRenderer::drawProps(render::Renderer& renderer,
                              render::PooledBuffer ChunkMesh::* stream,
                              F32 lowDistance, F32 fadeEnd,
                              const render::Material& full,
                              const render::Material& low) const
{
    // Each prop is in full or simplified by its own distance (see prop.sh), so
    // a chunk that spans lowDistance is drawn by both shaders.
    const F32 lowSq = lowDistance * lowDistance;
    for (const bool simple : {false, true})
    {
        for (const Visible& chunk : m_visible)
        {
            if (chunk.nearest <= fadeEnd * fadeEnd &&
                (simple ? chunk.farthest > lowSq : chunk.nearest <= lowSq))
            {
                renderer.drawPulled(chunk.mesh->*stream,
                                    simple ? kPropLowLayout : kPropLayout,
                                    simple ? low : full, chunk.model);
            }
        }
    }
}

void ChunkRenderer::drawTrees(render::Renderer& renderer)
{
    for (std::vector<CrownDraw>& draws : m_crownDraws)
    {
        draws.clear();
    }
    m_spriteDraws.clear();
    // Where each CrownDetail ends, then where sprites start.
    const std::array<F32, kCrownDetails> ends = {
        m_lod.treeSparseDistance, m_lod.treeTextureDistance,
        m_lod.treeMediumDistance, m_lod.treeSimpleDistance,
        m_lod.treeSpriteDistance};
    for (const Visible& chunk : m_visible)
    {
        std::size_t detail = 0;
        while (detail < ends.size() &&
               chunk.distance >= ends.at(detail) * ends.at(detail))
        {
            ++detail;
        }
        if (detail == ends.size())
        {
            m_spriteDraws.push_back(
                {.trees = &chunk.mesh->trees, .model = chunk.model});
            continue;
        }
        m_crownDraws.at(detail).push_back({.branches = &chunk.mesh->branches,
                                           .blobs = &chunk.mesh->blobs,
                                           .model = chunk.model});
    }
    for (std::size_t detail = 0; detail < m_crownDraws.size(); ++detail)
    {
        m_vegetation->drawCrowns(renderer, m_crownDraws.at(detail),
                                 static_cast<CrownDetail>(detail));
    }
    m_vegetation->drawTreeSprites(renderer, m_spriteDraws);
}

void ChunkRenderer::drawWater(render::Renderer& renderer)
{
    // Water blends over what is behind it, so farthest first.
    for (const Visible& chunk : std::views::reverse(m_visible))
    {
        renderer.drawPulled(chunk.mesh->translucent, kQuadLayout,
                            m_waterMaterial, chunk.model);
    }
}

} // namespace ekrixi::world_renderer

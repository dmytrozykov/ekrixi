#include "world_renderer/terrain_lod_renderer.hpp"

#include <algorithm>
#include <ranges>
#include <unordered_set>
#include <utility>

#include <SDL3/SDL.h>
#include <tracy/Tracy.hpp>

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::F32;
using core::I32;
using core::U32;
using core::U8;

// Blocks along a tile.
F32 tileSpan(const LodTilePos& position)
{
    return static_cast<F32>(kChunkSize << position.level);
}

bx::Vec3 tileOrigin(const LodTilePos& position)
{
    const F32 span = tileSpan(position);
    return {static_cast<F32>(position.x) * span,
            static_cast<F32>(position.y) * span,
            static_cast<F32>(position.z) * span};
}

F32 distanceSqToCentre(const LodTilePos& position, const bx::Vec3& viewer)
{
    const bx::Vec3 origin = tileOrigin(position);
    const F32 half = tileSpan(position) * 0.5F;
    const F32 dx = origin.x + half - viewer.x;
    const F32 dy = origin.y + half - viewer.y;
    const F32 dz = origin.z + half - viewer.z;
    return (dx * dx) + (dy * dy) + (dz * dz);
}

struct Box
{
    bx::Vec3 min;
    bx::Vec3 max;
};

// What a tile may draw into: trees reach out of it.
Box tileBounds(const LodTilePos& position)
{
    const bx::Vec3 origin = tileOrigin(position);
    const F32 span = tileSpan(position);
    return {.min = {origin.x - kCrownReachSide, origin.y - kCrownReachSide,
                    origin.z - kCrownReachSide},
            .max = {origin.x + span + kCrownReachSide,
                    origin.y + span + kCrownReachUp,
                    origin.z + span + kCrownReachSide}};
}

bool inFrustum(const LodTilePos& position, const render::Frustum& frustum)
{
    const Box box = tileBounds(position);
    return frustum.intersectsBox(box.min, box.max);
}

} // namespace

bool TerrainLodRenderer::init()
{
    const render::Texture& textures = m_resources->textures();
    m_material = render::Material(m_resources->chunkShader());
    m_material.setTexture("s_texColor", textures);
    m_material.setState({.cull = render::CullMode::Back});
    m_waterMaterial = render::Material(m_resources->waterShader());
    m_waterMaterial.setTexture("s_texColor", textures);
    m_waterMaterial.setState({.cull = render::CullMode::None,
                              .depthWrite = false,
                              .blend = render::BlendMode::Alpha});
    return true;
}

void TerrainLodRenderer::setWater(const WaterView& water)
{
    setWaterUniforms(m_material, water);
    setWaterUniforms(m_waterMaterial, water);
}

void TerrainLodRenderer::reset(const TreeCrownParams& crown)
{
    m_queue.reset(crown);
    m_visible.clear();
    m_meshes.clear();
    m_stats = {};
}

void TerrainLodRenderer::schedule(const World& world,
                                  const LodSelection& selection,
                                  const bx::Vec3& viewer,
                                  const render::Frustum& frustum)
{
    ZoneScopedN("TerrainLodRenderer::schedule");

    struct Missing
    {
        bool outside = false;
        F32 distance = 0.0F;
        LodTilePos position;
    };

    std::vector<Missing> missing;
    for (const LodTilePos& position : selection.tiles)
    {
        if (!m_meshes.contains(position))
        {
            missing.push_back({.outside = !inFrustum(position, frustum),
                               .distance = distanceSqToCentre(position, viewer),
                               .position = position});
        }
    }
    std::ranges::sort(missing,
                      [](const Missing& a, const Missing& b)
                      {
                          return std::pair{a.outside, a.distance} <
                                 std::pair{b.outside, b.distance};
                      });
    std::vector<LodTilePos> ordered;
    ordered.reserve(missing.size());
    for (const Missing& tile : missing)
    {
        ordered.push_back(tile.position);
    }
    m_queue.start(world.sharedGenerator(), ordered);
}

void TerrainLodRenderer::uploadFinished(core::U64 deadline)
{
    ZoneScopedN("TerrainLodRenderer::uploadFinished");
    m_queue.collect(
        deadline, [this](const LodTilePos& position, const ChunkMeshData& data)
        { upload(position, data); });
    m_stats.meshes = m_meshes.size();
    m_stats.pending = m_queue.pending();
    m_stats.inFlight = static_cast<int>(m_queue.inFlight());
    m_stats.failed = m_queue.failed();
}

void TerrainLodRenderer::upload(const LodTilePos& position,
                                const ChunkMeshData& data)
{
    // An empty tile keeps an entry too: it has been made.
    TileMesh& mesh = m_meshes[position];
    mesh.faceQuads = data.faceQuads;
    mesh.skirtFaceQuads = data.skirtFaceQuads;
    render::BufferPool& pool = m_resources->pool();
    if (!pool.upload(mesh.opaque, data.quadData) ||
        !pool.upload(mesh.skirts, data.skirtQuadData) ||
        !pool.upload(mesh.translucent, data.translucentQuadData) ||
        !pool.upload(mesh.trees, data.treeData))
    {
        SDL_Log("Failed to upload the mesh of tile (%d, %d, %d) level %d",
                static_cast<int>(position.x), static_cast<int>(position.y),
                static_cast<int>(position.z), position.level);
        m_meshes.erase(position);
    }
}

bool TerrainLodRenderer::ready(int level, I32 x, I32 z,
                               const LodSelection& selection) const
{
    const LodRows rows =
        lodRows(level, selection.minChunkY, selection.maxChunkY);
    for (I32 y = rows.first; y < rows.end; ++y)
    {
        if (!m_meshes.contains({.x = x, .y = y, .z = z, .level = level}))
        {
            return false;
        }
    }
    return true;
}

void TerrainLodRenderer::keep(const LodSelection& selection,
                              const LodDraw& draw)
{
    std::unordered_set<LodTilePos, LodTilePosHash> used(selection.tiles.begin(),
                                                        selection.tiles.end());
    used.insert(draw.tiles.begin(), draw.tiles.end());
    m_visible.clear();
    std::erase_if(m_meshes, [&used](const auto& entry)
                  { return !used.contains(entry.first); });
}

void TerrainLodRenderer::drawOpaque(render::Renderer& renderer,
                                    const render::Frustum& frustum,
                                    const render::DepthPyramid& occlusion,
                                    const bx::Vec3& viewer, const LodDraw& draw,
                                    const LodCover& cover)
{
    ZoneScopedN("TerrainLodRenderer::drawOpaque");
    m_visible.clear();
    m_stats.occluded = 0;
    for (const LodTilePos& position : draw.tiles)
    {
        const auto found = m_meshes.find(position);
        if (found == m_meshes.end() || !inFrustum(position, frustum))
        {
            continue;
        }
        const TileMesh& mesh = found->second;
        if (mesh.opaque.empty() && mesh.skirts.empty() &&
            mesh.translucent.empty() && mesh.trees.empty())
        {
            continue;
        }
        const Box box = tileBounds(position);
        if (occlusion.occluded(box.min, box.max))
        {
            ++m_stats.occluded;
            continue;
        }
        const bx::Vec3 origin = tileOrigin(position);
        // A tile is a chunk scaled up, so the viewer is scaled down.
        const F32 scale = 1.0F / static_cast<F32>(1 << position.level);
        m_visible.push_back(
            {.mesh = &mesh,
             .model = render::Mat4::translation(origin.x, origin.y, origin.z),
             .distance = distanceSqToCentre(position, viewer),
             .seen =
                 m_faceCulling
                     ? facesSeenFrom(
                           {.x = position.x, .y = position.y, .z = position.z},
                           viewer.x * scale, viewer.y * scale, viewer.z * scale)
                     : static_cast<U8>(0b111111U),
             .skirts =
                 cover.skirtFaces(position.level, position.x, position.z)});
    }
    std::ranges::sort(m_visible, [](const Visible& a, const Visible& b)
                      { return a.distance < b.distance; });

    const auto drawRuns = [&](const render::PooledBuffer& buffer,
                              const std::array<U32, kFaceCount>& faceQuads,
                              U8 faces, const render::Mat4& model)
    {
        const QuadRuns runs = faceRuns(faceQuads, faces);
        for (U32 i = 0; i < runs.size; ++i)
        {
            renderer.drawPulled(buffer, kQuadLayout, m_material, model,
                                runs.runs.at(i).first, runs.runs.at(i).count);
        }
    };
    m_sprites.clear();
    for (const Visible& tile : m_visible)
    {
        drawRuns(tile.mesh->opaque, tile.mesh->faceQuads, tile.seen,
                 tile.model);
        drawRuns(tile.mesh->skirts, tile.mesh->skirtFaceQuads,
                 static_cast<U8>(tile.seen & tile.skirts), tile.model);
        m_sprites.push_back({.trees = &tile.mesh->trees, .model = tile.model});
    }
    m_vegetation->drawTreeSprites(renderer, m_sprites);
    m_stats.drawn = m_visible.size();
}

void TerrainLodRenderer::drawWater(render::Renderer& renderer)
{
    for (const Visible& tile : std::views::reverse(m_visible))
    {
        renderer.drawPulled(tile.mesh->translucent, kQuadLayout,
                            m_waterMaterial, tile.model);
    }
}

} // namespace ekrixi::world_renderer

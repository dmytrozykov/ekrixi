#ifndef EKRIXI_WORLD_RENDERER_TERRAIN_LOD_RENDERER_HPP
#define EKRIXI_WORLD_RENDERER_TERRAIN_LOD_RENDERER_HPP

#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

#include <bx/math.h>

#include "content/block_registry.hpp"
#include "jobs/job_system.hpp"
#include "render/render.hpp"
#include "world/lod_tile.hpp"
#include "world/world.hpp"
#include "world_renderer/lod_selection.hpp"
#include "world_renderer/terrain_lod_queue.hpp"
#include "world_renderer/vegetation_renderer.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// For the debug overlay.
struct TerrainLodStats
{
    std::size_t meshes = 0;   // tiles held, the empty ones too
    std::size_t drawn = 0;    // drawn last frame
    std::size_t occluded = 0; // in the frustum but hidden, last frame
    int pending = 0;          // wanted, not being made yet
    int inFlight = 0;         // being made, or not uploaded yet
    int failed = 0;           // jobs that threw
};

// The far terrain: has LOD tiles made (TerrainLodQueue), keeps their meshes and
// draws them like the ChunkRenderer draws chunks.
class TerrainLodRenderer
{
public:
    // All four must outlive the renderer, and `registry` the last job `jobs`
    // runs.
    TerrainLodRenderer(const content::BlockRegistry& registry,
                       jobs::JobSystem& jobs, WorldRenderResources& resources,
                       const VegetationRenderer& vegetation)
        : m_resources(&resources),
          m_vegetation(&vegetation),
          m_queue(registry, jobs)
    {
    }

    ~TerrainLodRenderer() = default;

    TerrainLodRenderer(const TerrainLodRenderer&) = delete;
    TerrainLodRenderer& operator=(const TerrainLodRenderer&) = delete;
    TerrainLodRenderer(TerrainLodRenderer&&) = delete;
    TerrainLodRenderer& operator=(TerrainLodRenderer&&) = delete;

    bool init();

    // Drops every mesh and job, for a new world (or none) whose trees grow with
    // `crown`.
    void reset(const world::TreeCrownParams& crown);

    // Call once a frame: starts making the tiles of `selection` that have no
    // mesh, the ones in `frustum` first, nearest first.
    void schedule(const world::World& world, const LodSelection& selection,
                  const bx::Vec3& viewer, const render::Frustum& frustum);

    // Uploads finished meshes until `deadline` (SDL_GetPerformanceCounter()
    // ticks), at least one.
    void uploadFinished(core::U64 deadline);

    // Whether every tile of the square has its mesh.
    [[nodiscard]] bool ready(int level, core::I32 x, core::I32 z,
                             const LodSelection& selection) const;

    // Call once a frame before drawing: removes the meshes that are neither
    // wanted nor drawn.
    void keep(const LodSelection& selection, const LodDraw& draw);

    void setWater(const WaterView& water);

    void setFaceCulling(bool enabled) { m_faceCulling = enabled; }

    // Submits the opaque geometry of the tiles of `draw` inside `frustum` and
    // not hidden by `occlusion`.
    void drawOpaque(render::Renderer& renderer, const render::Frustum& frustum,
                    const render::DepthPyramid& occlusion,
                    const bx::Vec3& viewer, const LodDraw& draw,
                    const LodCover& cover);

    // Then their water, farthest first. Call after drawOpaque().
    void drawWater(render::Renderer& renderer);

    [[nodiscard]] const TerrainLodStats& stats() const { return m_stats; }

private:
    struct TileMesh
    {
        render::PooledBuffer opaque;
        std::array<core::U32, content::kFaceCount> faceQuads{};
        render::PooledBuffer skirts;
        std::array<core::U32, content::kFaceCount> skirtFaceQuads{};
        render::PooledBuffer translucent;
        render::PooledBuffer trees;
    };

    struct Visible
    {
        const TileMesh* mesh = nullptr;
        render::Mat4 model;
        core::F32 distance = 0.0F; // squared, from the viewer to the centre
        core::U8 seen = 0;
        core::U8 skirts = 0;
    };

    void upload(const world::LodTilePos& position, const ChunkMeshData& data);

    WorldRenderResources* m_resources;
    const VegetationRenderer* m_vegetation;
    TerrainLodQueue m_queue;
    TerrainLodStats m_stats;
    render::Material m_material;
    render::Material m_waterMaterial;
    bool m_faceCulling = true;
    std::unordered_map<world::LodTilePos, TileMesh, world::LodTilePosHash>
        m_meshes;
    // Scratch, kept so drawing doesn't allocate every frame.
    std::vector<Visible> m_visible;
    std::vector<SpriteDraw> m_sprites;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_TERRAIN_LOD_RENDERER_HPP

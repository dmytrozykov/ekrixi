#ifndef EKRIXI_WORLD_RENDERER_CHUNK_RENDERER_HPP
#define EKRIXI_WORLD_RENDERER_CHUNK_RENDERER_HPP

#include <array>
#include <unordered_map>
#include <vector>

#include <bx/math.h>

#include "content/block_registry.hpp"
#include "jobs/job_system.hpp"
#include "render/render.hpp"
#include "world/chunk.hpp"
#include "world/world.hpp"
#include "world_renderer/chunk_mesh_queue.hpp"
#include "world_renderer/chunk_mesher.hpp"
#include "world_renderer/lod.hpp"
#include "world_renderer/lod_selection.hpp"
#include "world_renderer/vegetation_renderer.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// What the last frame's streaming and draw() did, for the debug overlay.
struct WorldRenderStats
{
    std::size_t meshes = 0;         // chunk meshes held on the GPU
    std::size_t drawnMeshes = 0;    // drawn last frame
    std::size_t occludedMeshes = 0; // in the frustum but hidden, last frame
    int pendingMeshes = 0;          // dirty and ready to mesh, not meshing yet
    int meshesInFlight = 0; // being meshed, or meshed and not uploaded yet
    int meshedChunks = 0;   // uploaded this frame
    int workers = 0;        // threads meshing and generating
    core::F64 meshMs = 0.0; // main thread time uploading meshes
    int failedMeshes = 0;   // meshing threw, since the world was made
};

// Turns a world into pictures: has its changed chunks meshed (ChunkMeshQueue),
// keeps one range of packed quads per chunk in the shared BufferPool, removes
// them when the chunk is unloaded, and submits them to the render::Renderer.
// The chunk shader pulls the corners of every quad from that buffer, so chunks
// have no vertex or index buffers. The only place that knows how a chunk is
// drawn; the crowns in it are drawn by the VegetationRenderer.
class ChunkRenderer
{
public:
    // All four must outlive the renderer, and `registry` the last job `jobs`
    // runs.
    ChunkRenderer(const content::BlockRegistry& registry, jobs::JobSystem& jobs,
                  WorldRenderResources& resources,
                  const VegetationRenderer& vegetation)
        : m_jobs(&jobs),
          m_resources(&resources),
          m_vegetation(&vegetation),
          m_queue(registry, jobs)
    {
    }

    ~ChunkRenderer() = default;

    ChunkRenderer(const ChunkRenderer&) = delete;
    ChunkRenderer& operator=(const ChunkRenderer&) = delete;
    ChunkRenderer(ChunkRenderer&&) = delete;
    ChunkRenderer& operator=(ChunkRenderer&&) = delete;

    bool init();

    // Drops every mesh and job, for a new world (or none) whose trees grow with
    // `crown`.
    void reset(const world::TreeCrownParams& crown);

    // Call once a frame, after World::update: removes the meshes of unloaded
    // chunks and starts meshing changed chunks, in the order `priority` gives.
    // Uploads nothing.
    void schedule(world::World& world, const bx::Vec3& viewer,
                  const world::ColumnPriority& priority);

    // Call once a frame, after schedule() and before draw(): uploads finished
    // meshes within the stream budget.
    void uploadFinished(const world::World& world);

    // Milliseconds per frame that the main thread spends on streaming: what
    // World::update spent taking in columns, then what uploadFinished() spends
    // uploading meshes. At least one mesh is uploaded per call, so a single
    // slow upload can overrun the budget.
    [[nodiscard]] core::F64 streamBudgetMs() const { return m_streamBudgetMs; }

    void setStreamBudgetMs(core::F64 ms);

    [[nodiscard]] const WorldRenderStats& stats() const { return m_stats; }

    // Calls `visit` for every clump of leaves of the meshed trees whose centre
    // is within `range` blocks of `from`.
    template <typename Visit>
    void forEachLeafSpot(const bx::Vec3& from, core::F32 range,
                         const Visit& visit) const
    {
        const core::F32 limit = range * range;
        for (const auto& [position, spots] : m_leafSpots)
        {
            for (const LeafSpot& spot : spots)
            {
                const core::F32 dx = spot.centre.at(0) - from.x;
                const core::F32 dy = spot.centre.at(1) - from.y;
                const core::F32 dz = spot.centre.at(2) - from.z;
                if ((dx * dx) + (dy * dy) + (dz * dz) <= limit)
                {
                    visit(spot);
                }
            }
        }
    }

    // Call once a frame before draw().
    void setWater(const WaterView& water);

    // The distances of the levels of detail, from the next draw() on.
    void setLod(const LodSettings& lod,
                const VegetationLodSettings& vegetation);

    // Whether draw() skips the opaque quads that face away from the viewer
    // of each chunk (see facesSeenFrom). Takes effect at the next draw().
    void setFaceCulling(bool enabled) { m_faceCulling = enabled; }

    // Whether every chunk of the column has a mesh that is up to date.
    [[nodiscard]] bool columnReady(const world::World& world, core::I32 x,
                                   core::I32 z) const;

    // Submits to the renderer's current frame the opaque geometry of the
    // chunk meshes inside `frustum` and not hidden by `occlusion` whose column
    // `cover` draws, with skirts on the sides where it draws another level.
    // Returns how many chunks were submitted.
    std::size_t drawOpaque(render::Renderer& renderer,
                           const render::Frustum& frustum,
                           const render::DepthPyramid& occlusion,
                           const bx::Vec3& viewer, const LodCover& cover);

    // Then the water of the same chunks, farthest first, so it blends
    // correctly. Call after drawOpaque(), in the same frame.
    void drawWater(render::Renderer& renderer);

private:
    struct ChunkMesh
    {
        render::PooledBuffer opaque;
        // Quads of `opaque` per Face, see ChunkMeshData::faceQuads.
        std::array<core::U32, content::kFaceCount> faceQuads{};
        // See ChunkMeshData::skirtQuadData.
        render::PooledBuffer skirts;
        std::array<core::U32, content::kFaceCount> skirtFaceQuads{};
        render::PooledBuffer translucent;
        // Hexagonal blocks (kHexWords words per run), and apart from them the
        // trunks of trees.
        render::PooledBuffer hex;
        render::PooledBuffer trunks;
        // The trees as sprites (kTreeWords words each).
        render::PooledBuffer trees;
        // Pebbles and sticks, and tall grass (kPropWords words per prop).
        render::PooledBuffer props;
        render::PooledBuffer grass;
        // Branches and leaf blobs of tree crowns (kBranchWords and kBlobWords
        // words per record). Their crowns can reach out of the chunk.
        render::PooledBuffer branches;
        render::PooledBuffer blobs;
    };

    // A chunk to draw this frame.
    struct Visible
    {
        const ChunkMesh* mesh = nullptr;
        render::Mat4 model;
        core::F32 distance = 0.0F; // squared, from the viewer to the centre
        core::F32 nearest = 0.0F;  // squared, to the nearest point
        core::F32 farthest = 0.0F; // squared, to the farthest point
        core::U8 seen = 0;         // faces the viewer can see, see Face
        core::U8 skirts = 0;       // faces that need skirts
    };

    // The steps of drawOpaque(), over the chunks collectVisible() picked.
    void collectVisible(const render::Frustum& frustum,
                        const render::DepthPyramid& occlusion,
                        const bx::Vec3& viewer, const LodCover& cover);
    void drawRuns(render::Renderer& renderer,
                  const render::PooledBuffer& buffer,
                  const std::array<core::U32, content::kFaceCount>& faceQuads,
                  core::U8 faces, const render::Mat4& model) const;
    void drawQuads(render::Renderer& renderer) const;
    void drawHexes(render::Renderer& renderer) const;
    void drawProps(render::Renderer& renderer,
                   render::PooledBuffer ChunkMesh::* stream,
                   core::F32 lowDistance, core::F32 fadeEnd,
                   const render::Material& full,
                   const render::Material& low) const;
    void drawTrees(render::Renderer& renderer);

    // Replaces the GPU quads of the chunk at `position`. An empty mesh removes
    // them.
    void upload(const world::ChunkPos& position, const ChunkMeshData& data);
    // Fills the GPU buffers of `mesh` with `data`; false if one fails.
    bool uploadMesh(ChunkMesh& mesh, const ChunkMeshData& data);

    const jobs::JobSystem* m_jobs;
    WorldRenderResources* m_resources;
    const VegetationRenderer* m_vegetation;
    ChunkMeshQueue m_queue;
    static constexpr core::F64 kDefaultStreamBudgetMs = 4.0;
    core::F64 m_streamBudgetMs = kDefaultStreamBudgetMs;
    WorldRenderStats m_stats;
    // The clumps of leaves in each chunk's current mesh.
    std::unordered_map<world::ChunkPos, std::vector<LeafSpot>,
                       world::ChunkPosHash>
        m_leafSpots;

    // Declared so that the materials go before the shaders.
    render::Shader m_propShader;
    render::Shader m_propLowShader;
    render::Material m_material;
    render::Material m_waterMaterial;
    render::Material m_hexMaterial;
    // Pebbles and sticks fade over other distances than grass, so each has
    // materials of its own.
    render::Material m_propMaterial;
    render::Material m_propLowMaterial;
    render::Material m_grassMaterial;
    render::Material m_grassLowMaterial;
    LodSettings m_lod;
    VegetationLodSettings m_vegetationLod;
    bool m_faceCulling = true;
    // Scratch for draw(), kept so it doesn't allocate every frame.
    std::vector<Visible> m_visible;
    // One list per CrownDetail.
    std::array<std::vector<CrownDraw>, kCrownDetails> m_crownDraws;
    std::vector<SpriteDraw> m_spriteDraws;

    std::unordered_map<world::ChunkPos, ChunkMesh, world::ChunkPosHash>
        m_meshes;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_CHUNK_RENDERER_HPP

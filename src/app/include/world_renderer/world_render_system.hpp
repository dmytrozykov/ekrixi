#ifndef EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP
#define EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP

#include <array>
#include <span>
#include <unordered_map>
#include <vector>

#include "core/job_pool.hpp"
#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/world.hpp"
#include "world_renderer/chunk_mesh_queue.hpp"
#include "world_renderer/chunk_mesher.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::world;

// What the last update() and draw() did, for the debug overlay.
struct WorldRenderStats
{
    std::size_t meshes = 0;      // chunk meshes held on the GPU
    std::size_t drawnMeshes = 0; // inside the frustum, last frame
    int pendingMeshes = 0;       // dirty and ready to mesh, not meshing yet
    int meshesInFlight = 0;      // being meshed, or meshed and not uploaded yet
    int meshedChunks = 0;        // uploaded this update
    int workers = 0;             // threads meshing and generating
    core::F64 meshMs = 0.0;      // main thread time uploading meshes
};

// Turns a world into pictures: has its changed chunks meshed (ChunkMeshQueue),
// keeps one range of packed quads per chunk in a shared BufferPool, removes
// them when the chunk is unloaded, and submits them to the render::Renderer
// with the shaders, block texture array and materials they all share. The chunk
// shader pulls the corners of every quad from that buffer, so chunks have no
// vertex or index buffers. The only place that knows how a chunk is drawn.
//
// Must be created after the render::Renderer and destroyed before it.
class WorldRenderSystem
{
public:
    // `registry` and `jobs` must outlive the system.
    WorldRenderSystem(const BlockRegistry& registry, core::JobPool& jobs)
        : m_registry(&registry), m_jobs(&jobs), m_queue(registry, jobs)
    {
    }

    ~WorldRenderSystem() = default;

    WorldRenderSystem(const WorldRenderSystem&) = delete;
    WorldRenderSystem& operator=(const WorldRenderSystem&) = delete;
    WorldRenderSystem(WorldRenderSystem&&) = delete;
    WorldRenderSystem& operator=(WorldRenderSystem&&) = delete;

    // Builds the chunk shader and the block texture array (layer 0 is the
    // "missing texture" checker, layer i + 1 is registry.textureNames()[i]).
    // Returns false, and logs why, if either can't be created or the device
    // can't run pulled draws.
    bool init();

    // Drops every mesh and job, for a new world (or none) whose trees grow with
    // `crown`.
    void reset(const TreeCrownParams& crown = {});

    // Call once a frame, after World::update: removes the meshes of unloaded
    // chunks, uploads finished ones within the stream budget and starts meshing
    // changed chunks, in the order `priority` gives.
    void update(World& world, const bx::Vec3& viewer,
                const ColumnPriority& priority);

    // Milliseconds per update() call that the main thread spends on streaming:
    // what World::update spent taking in columns, then uploading meshes. At
    // least one mesh is uploaded per call, so a single slow upload can overrun
    // the budget.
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

    // Where the water is, for the tint of everything seen through it.
    struct WaterView
    {
        // Y of the water surface; water fills everything below it. A very low
        // value means no water.
        core::F32 level = kNoWater;
        bx::Vec3 camera{0.0F, 0.0F, 0.0F};
    };

    static constexpr core::F32 kNoWater = -1.0e9F;
    // How far water is drawn below the top of its block. Keep in step with
    // CHUNK_Y_OFFSET in shaders/vs_water.sc.
    static constexpr core::F32 kWaterSurfaceDrop = 0.125F;

    // Call once a frame before draw().
    void setWater(const WaterView& water);

    // How leaves are drawn from now on; takes effect at the next draw().
    void setLeafStyle(LeafStyle style) { m_leafStyle = style; }

    // Whether draw() skips the opaque quads that face away from the viewer
    // of each chunk (see facesSeenFrom). Takes effect at the next draw().
    void setFaceCulling(bool enabled) { m_faceCulling = enabled; }

    [[nodiscard]] LeafStyle leafStyle() const { return m_leafStyle; }

    // Submits the chunk meshes inside `frustum` to the renderer's current
    // frame: all the opaque quads, then the water of the chunks farthest from
    // `viewer` first, so it blends correctly. Returns how many chunks were
    // submitted.
    std::size_t draw(render::Renderer& renderer, const render::Frustum& frustum,
                     const bx::Vec3& viewer);

    // Draws a cube of block type `block`, `scale` blocks wide, centred on
    // `position` and turned by the unit quaternion `rotation` (x y z w), in
    // the renderer's current frame. Same shader and textures as the chunks. A
    // block with a "sprite" (see BlockRegistry) is its icon extruded into a
    // thick flat item instead: every opaque pixel of the picture is a little
    // box, so the sides are the colours of the picture's edge, carried back.
    // Does nothing for air or an unknown block. Call after draw().
    void drawCube(render::Renderer& renderer, BlockId block,
                  const std::array<core::F32, 3>& position,
                  const std::array<core::F32, 4>& rotation,
                  core::F32 scale) const;

    // Trees that have been cut loose and are falling: each is a mesh of its
    // own (see meshTree), drawn with a model matrix (column-major, 16 floats)
    // that moves it from where it stood. `id` is the caller's.
    void uploadTree(core::U32 id, const ChunkMeshData& data);
    void removeTree(core::U32 id);
    void clearTrees();
    // Call after draw(), in the same frame.
    void drawTree(render::Renderer& renderer, core::U32 id,
                  const std::array<core::F32, 16>& model) const;

    // Draws crack picture `stage` (0 to kCrackStages - 1, see
    // gameplay/break_progress.hpp) over the block at world block coordinates
    // (x, y, z), slightly larger than the block. Call after draw().
    void drawCrack(render::Renderer& renderer, core::I32 x, core::I32 y,
                   core::I32 z, int stage) const;

    // Number of crack pictures: assets/textures/blocks/crack_<stage>.png.
    static constexpr int kCrackStages = 10;

    // The pieces of broken blocks, for render::ParticleSystem::draw: a small
    // irregular shape that shows a patch of the block's texture rather than all
    // of it, unit-sized. `debrisMesh` picks the one for a block type and a
    // shape (any value; it counts around kDebrisShapes). Meshes of air are
    // empty and draw nothing.
    [[nodiscard]] std::span<const render::Mesh> debrisMeshes() const
    {
        return m_debris;
    }

    [[nodiscard]] const render::Material& debrisMaterial() const
    {
        return m_debrisMaterial;
    }

    [[nodiscard]] static core::U32 debrisMesh(BlockId block, core::U8 shape);

    // Different shapes of debris made per block.
    static constexpr std::size_t kDebrisShapes = 8;

private:
    struct ChunkMesh;
    // Replaces the GPU quads of the chunk at `position`. An empty mesh removes
    // them.
    void upload(const ChunkPos& position, const ChunkMeshData& data);
    // Fills the GPU buffers of `mesh` with `data`; false if one fails.
    bool uploadMesh(ChunkMesh& mesh, const ChunkMeshData& data);
    // Makes the debris meshes of every block type.
    bool buildDebris(const BlockRegistry& registry);
    // Makes the extruded pictures of the blocks with a "sprite".
    bool buildSprites(const BlockRegistry& registry);

    const BlockRegistry* m_registry;
    const core::JobPool* m_jobs;
    ChunkMeshQueue m_queue;
    core::F64 m_streamBudgetMs = 4.0;
    WorldRenderStats m_stats;
    // The clumps of leaves in each chunk's current mesh.
    std::unordered_map<ChunkPos, std::vector<LeafSpot>, ChunkPosHash>
        m_leafSpots;

    // Declared so that, destroyed in reverse order, the material goes before
    // the shader and texture it refers to, and the quads before their pool.
    render::Shader m_shader;
    render::Shader m_waterShader;
    render::Shader m_hexShader;
    render::Shader m_propShader;
    render::Shader m_branchShader;
    render::Shader m_leavesShader;
    render::Shader m_leafCoreShader;
    render::Shader m_foliageShader;
    render::Shader m_crackShader;
    render::Shader m_debrisShader;
    render::Texture m_textures;
    render::Material m_material;
    render::Material m_waterMaterial;
    render::Material m_hexMaterial;
    render::Material m_propMaterial;
    render::Material m_branchMaterial;
    render::Material m_leavesMaterial;
    render::Material m_leafCoreMaterial;
    render::Material m_foliageMaterial;
    render::Material m_crackMaterial;
    render::Material m_debrisMaterial;
    render::BufferPool m_pool;
    LeafStyle m_leafStyle = LeafStyle::Texture;
    bool m_faceCulling = true;

    struct ChunkMesh
    {
        render::PooledBuffer opaque;
        // Quads of `opaque` per Face, see ChunkMeshData::faceQuads.
        std::array<core::U32, kFaceCount> faceQuads{};
        render::PooledBuffer translucent;
        // Hexagonal blocks (kHexWords words per run).
        render::PooledBuffer hex;
        // Pebbles, sticks and tall grass (kPropWords words per prop).
        render::PooledBuffer props;
        // Branches and leaf blobs of tree crowns (kBranchWords and kBlobWords
        // words per record). Their crowns can reach out of the chunk.
        render::PooledBuffer branches;
        render::PooledBuffer blobs;
    };

    std::unordered_map<ChunkPos, ChunkMesh, ChunkPosHash> m_meshes;
    // Falling trees, by id.
    std::unordered_map<core::U32, ChunkMesh> m_trees;
    // The six faces of a one-block cube per block type, indexed by BlockId.
    std::vector<render::PooledBuffer> m_cubes;
    // Per BlockId: the extruded picture drawCube draws for a block with a
    // "sprite"; empty for the others.
    std::vector<render::Mesh> m_sprites;
    // One cube per crack picture.
    std::vector<render::PooledBuffer> m_crackCubes;
    // kDebrisShapes meshes per block type, at debrisMesh(block, shape).
    std::vector<render::Mesh> m_debris;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP

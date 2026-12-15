#ifndef EKRIXI_WORLD_WORLD_HPP
#define EKRIXI_WORLD_WORLD_HPP

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include <bx/math.h>

#include "core/core.hpp"
#include "render/frustum.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"
#include "world/tree_crown.hpp"
#include "world/world_generator.hpp"

namespace ekrixi::world
{

class ChunkRenderer;

struct WorldConfig
{
    // Columns around the viewer that are meshed and drawn (a disc, in chunks).
    // Columns up to 1 further out are generated so meshes have neighbours to
    // cull against, and up to 2 further out are kept before being unloaded.
    int viewRadius = 8;
    // Chunk rows that exist, [minChunkY, maxChunkY). The world is infinite in X
    // and Z only.
    int minChunkY = 0;
    int maxChunkY = 8;
    // Milliseconds per update() call that the main thread spends on streaming:
    // taking in generated columns and uploading finished meshes to the GPU.
    // Generating and meshing themselves run on worker threads and are not
    // counted. At least one mesh is uploaded per call so loading always makes
    // progress, which means a single slow upload can overrun the budget.
    core::F64 streamBudgetMs = 4.0;
    // Chunks within this many chunks of the viewer are loaded whichever way it
    // looks, so a quick turn doesn't show empty space.
    int nearRadius = 3;
    // Chunks up to this many chunks outside the view frustum are loaded too
    // (after the visible ones), so they are ready when the camera turns.
    int prefetchMargin = 2;
    // The branches and leaves that grow on trunks.
    TreeCrownParams crown;
};

// What the last update() did, for the debug overlay.
struct WorldStats
{
    std::size_t chunks = 0;
    std::size_t columns = 0;
    std::size_t meshes = 0;      // GPU meshes held by the ChunkRenderer
    int pendingColumns = 0;      // wanted, not generating yet
    int pendingMeshes = 0;       // dirty and ready to mesh, not meshing yet
    int columnsInFlight = 0;     // being generated on the workers
    int meshesInFlight = 0;      // being meshed, or meshed and not uploaded yet
    int workers = 0;             // worker threads
    int generatedColumns = 0;    // taken in this update
    int meshedChunks = 0;        // uploaded this update
    std::size_t drawnMeshes = 0; // inside the frustum, last frame
    core::F64 generateMs = 0.0;  // main thread time taking in columns
    core::F64 meshMs = 0.0;      // main thread time uploading meshes
    ChunkPos center;             // chunk the viewer is in
};

// An infinite world: owns the chunks around the viewer, creates them with a
// WorldGenerator as the viewer moves, drops them when it moves away and keeps
// their GPU meshes up to date. A column is every chunk at one (x, z); columns
// are the unit of loading.
//
// Generating columns and meshing chunks run on a pool of worker threads. The
// thread that calls update() (and every other member) owns the chunks and the
// renderer; workers only get what they need by value, a snapshot of the chunk
// and its neighbours for meshing, and hand back finished work through a queue,
// so no chunk is ever read by a worker while the world changes it.
//
// Generated terrain is not saved: an unloaded column comes back from the
// generator when the viewer returns, so edits made with setBlock() are lost
// with it.
class World
{
public:
    // `registry` must outlive the world.
    World(const BlockRegistry& registry,
          std::unique_ptr<WorldGenerator> generator, WorldConfig config = {});

    // Waits for the jobs that are running; queued ones are dropped.
    ~World();

    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;

    // Streams columns in and out around `viewer` (world block coordinates) and
    // meshes chunks that need it. Chunks in `frustum` come first, nearest
    // first, then the ones just outside it and the ones next to the viewer; the
    // rest are not loaded. Work is handed to the workers a few jobs at a time,
    // so the order stays current when the viewer turns, and what they finished
    // is taken in within WorldConfig::streamBudgetMs. Meshes go to `renderer`.
    void update(const bx::Vec3& viewer, const render::Frustum& frustum,
                ChunkRenderer& renderer);

    void setDrawnMeshes(std::size_t count) { m_stats.drawnMeshes = count; }

    // nullptr when that chunk is not loaded.
    [[nodiscard]] const Chunk* chunk(const ChunkPos& position) const;

    // World block coordinates. Air when the block is not loaded.
    [[nodiscard]] BlockId block(core::I32 x, core::I32 y, core::I32 z) const;

    // Whether the player is stopped at this block: solid blocks, and blocks
    // that are not loaded yet, so nothing falls through terrain that has not
    // streamed in. Below the lowest chunk row is solid too (a floor); above
    // the highest row is open air.
    [[nodiscard]] bool isSolid(core::I32 x, core::I32 y, core::I32 z) const;

    // Does nothing when the block is not loaded. Also marks the neighbouring
    // chunks dirty when the block is on a chunk border.
    void setBlock(core::I32 x, core::I32 y, core::I32 z, BlockId id);

    // Calls `visit` for every clump of leaves of the loaded, meshed trees whose
    // centre is within `range` blocks of `from`. Clumps appear once their
    // chunk's mesh is taken in.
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

    [[nodiscard]] int viewRadius() const { return m_config.viewRadius; }

    void setViewRadius(int radius);

    [[nodiscard]] core::F64 streamBudgetMs() const
    {
        return m_config.streamBudgetMs;
    }

    void setStreamBudgetMs(core::F64 ms);

    [[nodiscard]] const WorldStats& stats() const { return m_stats; }

    [[nodiscard]] const WorldGenerator& generator() const
    {
        return *m_generator;
    }

private:
    struct Candidate
    {
        ChunkPos pos;
        int distSq = 0;
    };

    [[nodiscard]] Chunk* chunkAt(const ChunkPos& position);
    [[nodiscard]] bool columnLoaded(core::I32 x, core::I32 z) const;

    struct Streaming;

    void unloadFarColumns(const ChunkPos& center, ChunkRenderer& renderer);
    // Takes in the columns the workers finished.
    void collectColumns(const ChunkPos& center);
    // Uploads the meshes the workers finished, until `deadline`
    // (SDL_GetPerformanceCounter() ticks).
    void collectMeshes(ChunkRenderer& renderer, core::U64 deadline);
    // Both start jobs for the best candidates until the workers have enough
    // queued.
    void startGenerating(const ChunkPos& center,
                         const render::Frustum& frustum);
    void startMeshing(const ChunkPos& center, const render::Frustum& frustum);
    // Lower loads sooner; kNotWanted when the chunk column needs no loading.
    // `reach` widens the wanted area by that many chunks (for neighbours).
    [[nodiscard]] int priority(const ChunkPos& center,
                               const render::Frustum& frustum, int dx, int dz,
                               int reach) const;
    void generateColumnAsync(const ChunkPos& column);
    void meshChunkAsync(const ChunkPos& position);

    const BlockRegistry* m_registry;
    std::unique_ptr<WorldGenerator> m_generator;
    WorldConfig m_config;

    std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash> m_chunks;
    // Loaded columns, as ChunkPos with y = 0.
    std::unordered_set<ChunkPos, ChunkPosHash> m_columns;
    // Columns being generated, as ChunkPos with y = 0.
    std::unordered_set<ChunkPos, ChunkPosHash> m_generating;
    // Chunks being meshed, with the ticket of that job. A finished mesh is only
    // used if its chunk is still listed with the same ticket: otherwise the
    // chunk was unloaded since (and maybe loaded again).
    std::unordered_map<ChunkPos, core::U64, ChunkPosHash> m_meshing;
    core::U64 m_nextTicket = 1;
    // The clumps of leaves in each chunk's current mesh.
    std::unordered_map<ChunkPos, std::vector<LeafSpot>, ChunkPosHash>
        m_leafSpots;
    WorldStats m_stats;
    // Last member, so the workers are gone before anything else is destroyed.
    std::unique_ptr<Streaming> m_streaming;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_HPP

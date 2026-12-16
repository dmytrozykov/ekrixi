#ifndef EKRIXI_WORLD_RENDERER_TERRAIN_LOD_QUEUE_HPP
#define EKRIXI_WORLD_RENDERER_TERRAIN_LOD_QUEUE_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <unordered_map>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "jobs/job_system.hpp"
#include "jobs/outbox.hpp"
#include "world/lod_tile.hpp"
#include "world/tree_crown.hpp"
#include "world/world_generator.hpp"
#include "world_renderer/chunk_mesher.hpp"

namespace ekrixi::world_renderer
{

// Generates and meshes LOD tiles on a JobSystem. CPU only. A tile never
// changes, so it is made once. One thread calls its members.
class TerrainLodQueue
{
public:
    // `jobs` must outlive the queue, and `registry` the last job `jobs` runs.
    TerrainLodQueue(const content::BlockRegistry& registry,
                    jobs::JobSystem& jobs);

    // Jobs still queued do nothing.
    ~TerrainLodQueue();

    TerrainLodQueue(const TerrainLodQueue&) = delete;
    TerrainLodQueue& operator=(const TerrainLodQueue&) = delete;
    TerrainLodQueue(TerrainLodQueue&&) = delete;
    TerrainLodQueue& operator=(TerrainLodQueue&&) = delete;

    // Forgets every job, for a new world whose trees grow with `crown`.
    void reset(const world::TreeCrownParams& crown);

    // Starts jobs for `missing`, the tiles without a mesh, most urgent first,
    // until the workers have enough queued, or too many meshes are waiting for
    // collect().
    void start(const std::shared_ptr<const world::WorldGenerator>& generator,
               std::span<const world::LodTilePos> missing);

    using Take = std::function<void(const world::LodTilePos& position,
                                    const ChunkMeshData& data)>;

    // Hands finished meshes to `take` until `deadline`
    // (SDL_GetPerformanceCounter() ticks), at least one so loading always
    // makes progress. The rest wait for the next call.
    void collect(core::U64 deadline, const Take& take);

    // Wanted and not started, at the last start().
    [[nodiscard]] int pending() const { return m_pending; }

    // Being made, or made and not collected yet.
    [[nodiscard]] std::size_t inFlight() const { return m_meshing.size(); }

    // Jobs that threw since the last reset().
    [[nodiscard]] int failed() const { return m_failed; }

private:
    struct Mesh;

    struct Meshing
    {
        core::U64 ticket = 0;
        jobs::JobHandle job;
    };

    // Drops the failed jobs, and counts the unfinished ones.
    [[nodiscard]] std::size_t sweepJobs();

    void
    meshAsync(const std::shared_ptr<const world::WorldGenerator>& generator,
              const world::LodTilePos& position);

    const content::BlockRegistry* m_registry;
    jobs::JobSystem* m_jobs;
    world::TreeCrownParams m_crown;
    std::unordered_map<world::LodTilePos, Meshing, world::LodTilePosHash>
        m_meshing;
    // How often the job of a tile has thrown.
    std::unordered_map<world::LodTilePos, int, world::LodTilePosHash>
        m_failures;
    core::U64 m_nextTicket = 1;
    int m_pending = 0;
    int m_failed = 0;
    // Shared with the jobs, which may outlive the queue.
    std::shared_ptr<jobs::Outbox<Mesh>> m_finished;
};

// The mesh of the tile at `position`: its cells, and the sprites of its trees,
// with the crowns they would have in full chunks.
[[nodiscard]] ChunkMeshData meshLodTile(const world::WorldGenerator& generator,
                                        const world::LodTilePos& position,
                                        const content::BlockRegistry& registry,
                                        const world::TreeCrownParams& crown);

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_TERRAIN_LOD_QUEUE_HPP

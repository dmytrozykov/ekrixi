#ifndef EKRIXI_WORLD_RENDERER_CHUNK_MESH_QUEUE_HPP
#define EKRIXI_WORLD_RENDERER_CHUNK_MESH_QUEUE_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <unordered_map>

#include <bx/math.h>

#include "core/core.hpp"
#include "jobs/job_system.hpp"
#include "jobs/outbox.hpp"
#include "render/frustum.hpp"
#include "world/world.hpp"
#include "world_renderer/chunk_mesher.hpp"

namespace ekrixi::world_renderer
{

// The order to load and mesh columns in for a camera at `viewer`: chunks in
// `frustum` first, nearest first, then the ones just outside it and the ones
// next to the viewer; the rest are not wanted. For World::update and
// ChunkMeshQueue::start. Keeps what it needs from `world` by value.
[[nodiscard]] world::ColumnPriority
viewPriority(const world::World& world, const bx::Vec3& viewer,
             const render::Frustum& frustum);

// Meshes the changed chunks of a world on a JobSystem. CPU only: it takes chunk
// snapshots in and gives ChunkMeshData out. One thread calls its members.
class ChunkMeshQueue
{
public:
    // `jobs` must outlive the queue, and `registry` the last job `jobs` runs.
    ChunkMeshQueue(const content::BlockRegistry& registry,
                   jobs::JobSystem& jobs);

    // Jobs still queued do nothing.
    ~ChunkMeshQueue();

    ChunkMeshQueue(const ChunkMeshQueue&) = delete;
    ChunkMeshQueue& operator=(const ChunkMeshQueue&) = delete;
    ChunkMeshQueue(ChunkMeshQueue&&) = delete;
    ChunkMeshQueue& operator=(ChunkMeshQueue&&) = delete;

    // Forgets every job, for a new world whose trees grow with `crown`.
    void reset(const world::TreeCrownParams& crown);

    // Starts jobs for the dirty chunks within the world's view radius, in the
    // order `priority` gives, until the workers have enough queued, or too many
    // meshes are waiting for collect().
    void start(world::World& world, const bx::Vec3& viewer,
               const world::ColumnPriority& priority);

    using Take = std::function<void(const world::ChunkPos& position,
                                    const ChunkMeshData& data)>;

    // Hands finished meshes to `take` until `deadline`
    // (SDL_GetPerformanceCounter() ticks), at least one so loading always
    // makes progress. The rest wait for the next call.
    void collect(core::U64 deadline, const Take& take);

    // Drops the jobs of columns `world` no longer has.
    void dropUnloaded(const world::World& world);

    // Dirty and ready to mesh, not meshing yet, at the last start().
    [[nodiscard]] int pending() const { return m_pending; }

    // Being meshed, or meshed and not collected yet.
    [[nodiscard]] std::size_t inFlight() const { return m_meshing.size(); }

    // Whether the chunk is being meshed, or meshed and not collected yet.
    [[nodiscard]] bool meshing(const world::ChunkPos& position) const
    {
        return m_meshing.contains(position);
    }

    // Meshing jobs that threw since the last reset(). A chunk is tried again a
    // few times, then only once it changes.
    [[nodiscard]] int failed() const { return m_failed; }

private:
    struct Mesh;

    struct Meshing
    {
        core::U64 ticket = 0;
        jobs::JobHandle job;
    };

    // Drops the failed jobs, to be tried again, and counts the unfinished
    // ones.
    [[nodiscard]] std::size_t sweepJobs(world::World& world);

    void meshAsync(const world::ChunkPos& position,
                   world::ChunkSnapshot snapshot);

    const content::BlockRegistry* m_registry;
    jobs::JobSystem* m_jobs;
    world::TreeCrownParams m_crown;
    // Chunks being meshed, with that job and its ticket. A finished mesh is
    // only used if its chunk is still listed with the same ticket: otherwise
    // the chunk was unloaded since (and maybe loaded again).
    std::unordered_map<world::ChunkPos, Meshing, world::ChunkPosHash> m_meshing;
    // Retries used by the chunks whose last job failed.
    std::unordered_map<world::ChunkPos, int, world::ChunkPosHash> m_retries;
    core::U64 m_nextTicket = 1;
    int m_pending = 0;
    int m_failed = 0;
    // Shared with the jobs, which may outlive the queue.
    std::shared_ptr<jobs::Outbox<Mesh>> m_finished;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_CHUNK_MESH_QUEUE_HPP

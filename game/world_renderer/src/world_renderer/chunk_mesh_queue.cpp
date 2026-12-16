#include "world_renderer/chunk_mesh_queue.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

// Jobs handed to the workers at once, per worker. A short queue keeps the order
// current when the viewer turns, but a worker that runs dry while the main
// thread waits for the next frame is wasted, and meshing jobs are short.
constexpr int kMeshJobsPerWorker = 8;

// Times a chunk whose meshing threw is tried again before giving up on it: the
// failure may pass (out of memory), but a persistent one must not loop.
constexpr int kMeshRetries = 2;

// Chunks within this many chunks of the viewer are loaded whichever way it
// looks, so a quick turn doesn't show empty space.
constexpr int kNearRadius = 3;
// Chunks up to this many chunks outside the view frustum are loaded too (after
// the visible ones), so they are ready when the camera turns.
constexpr int kPrefetchMargin = 2;

} // namespace

ColumnPriority viewPriority(const World& world, const bx::Vec3& viewer,
                            const render::Frustum& frustum)
{
    const ChunkPos center = chunkContaining(viewer);
    const int minY = world.config().minChunkY;
    const int maxY = world.config().maxChunkY;
    return [center, minY, maxY, frustum](I32 x, I32 z,
                                         int reach) -> std::optional<int>
    {
        // Whole column, from the lowest chunk to the highest.
        const auto size = static_cast<F32>(kChunkSize);
        const bx::Vec3 min{static_cast<F32>(x) * size,
                           static_cast<F32>(minY) * size,
                           static_cast<F32>(z) * size};
        const bx::Vec3 max{min.x + size, static_cast<F32>(maxY) * size,
                           min.z + size};
        const int dx = x - center.x;
        const int dz = z - center.z;
        const int d = (dx * dx) + (dz * dz);

        // Visible chunks sort before every other kind, whatever their distance.
        constexpr int kTier = 1 << 20;
        if (frustum.intersectsBox(min, max, static_cast<F32>(reach) * size))
        {
            return d;
        }
        const int near = kNearRadius + reach;
        const auto margin = static_cast<F32>(kPrefetchMargin + reach);
        if (d <= near * near || frustum.intersectsBox(min, max, margin * size))
        {
            return kTier + d;
        }
        return std::nullopt;
    };
}

// A mesh the workers finished.
struct ChunkMeshQueue::Mesh
{
    ChunkPos position;
    core::U64 ticket = 0;
    ChunkMeshData data;
};

ChunkMeshQueue::ChunkMeshQueue(const BlockRegistry& registry,
                               jobs::JobSystem& jobs)
    : m_registry(&registry),
      m_jobs(&jobs),
      m_finished(std::make_shared<jobs::Outbox<Mesh>>())
{
}

ChunkMeshQueue::~ChunkMeshQueue()
{
    m_finished->cancel();
}

void ChunkMeshQueue::reset(const TreeCrownParams& crown)
{
    m_finished->cancel();
    m_finished = std::make_shared<jobs::Outbox<Mesh>>();

    m_crown = crown;
    m_meshing.clear();
    m_retries.clear();
    m_pending = 0;
    m_failed = 0;
}

void ChunkMeshQueue::start(World& world, const bx::Vec3& viewer,
                           const ColumnPriority& priority)
{
    const auto capacity = static_cast<std::size_t>(kMeshJobsPerWorker) *
                          static_cast<std::size_t>(m_jobs->workers());

    // A chunk is meshed once its four side neighbours exist, so its borders
    // are culled against real terrain and never need redoing when more of the
    // world streams in.
    std::size_t running = sweepJobs(world);

    int pending = 0;
    for (const ChunkPos& column : wantedColumns(
             chunkContaining(viewer), world.viewRadius(), 0, priority))
    {
        const I32 x = column.x;
        const I32 z = column.z;
        if (!world.columnLoaded(x, z) || !world.columnLoaded(x + 1, z) ||
            !world.columnLoaded(x - 1, z) || !world.columnLoaded(x, z + 1) ||
            !world.columnLoaded(x, z - 1))
        {
            continue;
        }

        for (I32 y = world.config().minChunkY; y < world.config().maxChunkY;
             ++y)
        {
            const ChunkPos position{.x = x, .y = y, .z = z};
            const Chunk* found = world.chunk(position);
            // One job per chunk: a chunk edited while it is being meshed waits
            // for that job to finish.
            if (found == nullptr || !found->isDirty() ||
                m_meshing.contains(position))
            {
                continue;
            }
            // The second limit holds when uploading is what falls behind.
            if (running >= capacity || m_meshing.size() >= 2 * capacity)
            {
                ++pending;
                continue;
            }
            if (auto snapshot = world.takeSnapshot(position))
            {
                meshAsync(position, std::move(*snapshot));
                ++running;
            }
        }
    }
    m_pending = pending;
}

std::size_t ChunkMeshQueue::sweepJobs(World& world)
{
    // Only unfinished jobs keep a worker busy: a finished mesh waiting to be
    // collected must not hold back the next job. A failed one never delivers a
    // mesh, so its entry is dropped here, and its chunk, clean since the
    // snapshot, marked dirty to be tried again.
    std::size_t running = 0;
    for (auto it = m_meshing.begin(); it != m_meshing.end();)
    {
        const jobs::JobHandle::State state = it->second.job.state();
        if (state != jobs::JobHandle::State::Failed)
        {
            running += state == jobs::JobHandle::State::Pending ? 1U : 0U;
            ++it;
            continue;
        }
        ++m_failed;
        if (++m_retries[it->first] <= kMeshRetries)
        {
            world.markDirty(it->first);
        }
        else
        {
            m_retries.erase(it->first); // a later edit gets its own retries
        }
        it = m_meshing.erase(it);
    }
    return running;
}

void ChunkMeshQueue::meshAsync(const ChunkPos& position, ChunkSnapshot snapshot)
{
    const core::U64 ticket = m_nextTicket++;
    jobs::JobHandle job = m_jobs->run(
        "mesh chunk (" + std::to_string(position.x) + ", " +
            std::to_string(position.y) + ", " + std::to_string(position.z) +
            ")",
        jobs::Workload::Latency,
        [finished = m_finished, registry = m_registry, crown = m_crown,
         position, ticket, input = std::move(snapshot)]
        {
            ZoneScopedN("mesh chunk");
            if (finished->cancelled())
            {
                return;
            }
            ChunkNeighbours neighbours;
            for (std::size_t i = 0; i < input.neighbours.size(); ++i)
            {
                if (input.neighbours.at(i))
                {
                    neighbours.byFace.at(i) = &*input.neighbours.at(i);
                }
            }
            neighbours.sealed = input.sealed;

            ChunkMeshData data =
                meshChunk(input.chunk, neighbours, *registry, crown);

            finished->push({.position = position,
                            .ticket = ticket,
                            .data = std::move(data)});
        });
    m_meshing.emplace(position,
                      Meshing{.ticket = ticket, .job = std::move(job)});
}

void ChunkMeshQueue::collect(core::U64 deadline, const Take& take)
{
    std::vector<Mesh> done = m_finished->take();

    std::size_t used = 0;
    std::size_t next = 0;
    for (; next < done.size(); ++next)
    {
        const Mesh& mesh = done.at(next);
        const auto job = m_meshing.find(mesh.position);
        if (job == m_meshing.end() || job->second.ticket != mesh.ticket)
        {
            continue; // the chunk was unloaded in the meantime
        }
        if (used > 0 && SDL_GetPerformanceCounter() >= deadline)
        {
            break;
        }
        m_meshing.erase(job);
        m_retries.erase(mesh.position);
        take(mesh.position, mesh.data);
        ++used;
    }

    // What is left over waits for the next call.
    if (next < done.size())
    {
        m_finished->putBack(done, next);
    }
}

void ChunkMeshQueue::dropUnloaded(const World& world)
{
    const auto unloaded = [&world](const auto& entry)
    {
        return !world.columnLoaded(entry.first.x, entry.first.z);
    };
    std::erase_if(m_meshing, unloaded);
    std::erase_if(m_retries, unloaded);
}

} // namespace ekrixi::world_renderer

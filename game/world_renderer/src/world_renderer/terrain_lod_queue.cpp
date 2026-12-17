#include "world_renderer/terrain_lod_queue.hpp"

#include <array>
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

// Jobs handed to the workers at once, per worker, as in ChunkMeshQueue.
constexpr int kMeshJobsPerWorker = 8;

// Times a tile is tried before giving up on it.
constexpr int kTileAttempts = 3;

} // namespace

ChunkMeshData meshLodTile(const WorldGenerator& generator,
                          const LodTilePos& position,
                          const BlockRegistry& registry,
                          const TreeCrownParams& crown)
{
    const LodTileData tile = generator.generateLod(position, registry);

    ChunkNeighbours neighbours;
    for (std::size_t i = 0; i < tile.cells.neighbours.size(); ++i)
    {
        if (const auto& neighbour = tile.cells.neighbours.at(i))
        {
            neighbours.byFace.at(i) = &*neighbour;
        }
    }
    neighbours.sealed = tile.cells.sealed;
    ChunkMeshData mesh =
        meshChunk(tile.cells.chunk, neighbours, registry, {}, position.level);

    const int span = kChunkSize << position.level;
    for (const TreeSpot& tree : tile.trees)
    {
        const auto layers = registry.crown(tree.trunk);
        if (!layers)
        {
            continue;
        }
        const std::array<int, 3> base = {tree.x - (position.x * span),
                                         tree.y - (position.y * span),
                                         tree.z - (position.z * span)};
        const TreeCrown grown =
            growCrown(crownSeed(tree.x, tree.y + tree.height - 1, tree.z),
                      {static_cast<core::F32>(base.at(0)) + 0.5F,
                       static_cast<core::F32>(base.at(1)),
                       static_cast<core::F32>(base.at(2)) + 0.5F},
                      tree.height, crown);
        packTreeSprite(grown, base, tree.height, layers->bark, layers->leaves,
                       mesh.treeData);
    }
    return mesh;
}

// A mesh the workers finished.
struct TerrainLodQueue::Mesh
{
    LodTilePos position;
    core::U64 ticket = 0;
    ChunkMeshData data;
};

TerrainLodQueue::TerrainLodQueue(const BlockRegistry& registry,
                                 jobs::JobSystem& jobs)
    : m_registry(&registry),
      m_jobs(&jobs),
      m_finished(std::make_shared<jobs::Outbox<Mesh>>())
{
}

TerrainLodQueue::~TerrainLodQueue()
{
    m_finished->cancel();
}

void TerrainLodQueue::reset(const TreeCrownParams& crown)
{
    m_finished->cancel();
    m_finished = std::make_shared<jobs::Outbox<Mesh>>();

    m_crown = crown;
    m_meshing.clear();
    m_failures.clear();
    m_pending = 0;
    m_failed = 0;
}

void TerrainLodQueue::start(
    const std::shared_ptr<const WorldGenerator>& generator,
    std::span<const LodTilePos> missing)
{
    const auto capacity = static_cast<std::size_t>(kMeshJobsPerWorker) *
                          static_cast<std::size_t>(m_jobs->workers());
    std::size_t running = sweepJobs();

    int pending = 0;
    for (const LodTilePos& position : missing)
    {
        const auto failures = m_failures.find(position);
        if (m_meshing.contains(position) ||
            (failures != m_failures.end() && failures->second >= kTileAttempts))
        {
            continue;
        }
        // The second limit holds when uploading is what falls behind.
        if (running >= capacity || m_meshing.size() >= 2 * capacity)
        {
            ++pending;
            continue;
        }
        meshAsync(generator, position);
        ++running;
    }
    m_pending = pending;
}

std::size_t TerrainLodQueue::sweepJobs()
{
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
        ++m_failures[it->first];
        it = m_meshing.erase(it);
    }
    return running;
}

void TerrainLodQueue::meshAsync(
    const std::shared_ptr<const WorldGenerator>& generator,
    const LodTilePos& position)
{
    const core::U64 ticket = m_nextTicket++;
    jobs::JobHandle job = m_jobs->run(
        "mesh tile (" + std::to_string(position.x) + ", " +
            std::to_string(position.y) + ", " + std::to_string(position.z) +
            ") level " + std::to_string(position.level),
        jobs::Workload::Throughput,
        [finished = m_finished, registry = m_registry, crown = m_crown,
         generator, position, ticket]
        {
            ZoneScopedN("mesh tile");
            if (finished->cancelled())
            {
                return;
            }
            finished->push(
                {.position = position,
                 .ticket = ticket,
                 .data = meshLodTile(*generator, position, *registry, crown)});
        });
    m_meshing.emplace(position,
                      Meshing{.ticket = ticket, .job = std::move(job)});
}

void TerrainLodQueue::collect(core::U64 deadline, const Take& take)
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
            continue;
        }
        if (used > 0 && SDL_GetPerformanceCounter() >= deadline)
        {
            break;
        }
        m_meshing.erase(job);
        take(mesh.position, mesh.data);
        ++used;
    }

    // What is left over waits for the next call.
    if (next < done.size())
    {
        m_finished->putBack(done, next);
    }
}

} // namespace ekrixi::world_renderer

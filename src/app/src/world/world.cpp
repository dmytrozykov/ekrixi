#include "world/world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include <BS_thread_pool.hpp>
#include <SDL3/SDL.h>

#include "world/chunk_mesher.hpp"
#include "world/chunk_renderer.hpp"

namespace ekrixi::world
{

namespace
{

using core::F64;
using core::I32;

int distSq(int dx, int dz)
{
    return (dx * dx) + (dz * dz);
}

constexpr int kNotWanted = -1;

// Jobs handed to the workers at once, per worker. Short queues keep the order
// of the jobs current when the viewer turns, but a worker that runs dry while
// the main thread waits for the next frame is wasted. Meshing jobs are far
// shorter than generation ones, so they need a longer queue.
constexpr int kColumnJobsPerWorker = 2;
constexpr int kMeshJobsPerWorker = 8;

ChunkPos columnKey(I32 x, I32 z)
{
    return {.x = x, .y = 0, .z = z};
}

core::U64 msToTicks(F64 ms)
{
    return static_cast<core::U64>(
        ms * static_cast<F64>(SDL_GetPerformanceFrequency()) / 1000.0);
}

// True once `deadline` has passed, except for the first item (`done` == 0), so
// every call makes progress.
bool outOfTime(std::size_t done, core::U64 deadline)
{
    return done > 0 && SDL_GetPerformanceCounter() >= deadline;
}

using core::msSince;

} // namespace

// What the workers and the main thread share: the pool, and the queues the
// workers put finished jobs in. Everything else a job needs is handed to it by
// value.
struct World::Streaming
{
    struct Column
    {
        ChunkPos position; // y = 0
        std::vector<std::unique_ptr<Chunk>> chunks;
    };

    struct Mesh
    {
        ChunkPos position;
        core::U64 ticket = 0;
        ChunkMeshData data;
    };

    // What a meshing job reads: its own copy of the chunk and the chunks around
    // it.
    struct MeshInput
    {
        ChunkPos position;
        core::U64 ticket = 0;
        Chunk chunk;
        std::array<std::optional<Chunk>, kFaceCount> neighbours;
        std::array<bool, kFaceCount> sealed{};
    };

    explicit Streaming(std::size_t threads) : pool(threads) {}

    std::mutex mutex;
    std::vector<Column> columns; // finished, guarded by mutex
    std::vector<Mesh> meshes;    // finished, guarded by mutex
    // Last, so the threads are joined before the queues are destroyed.
    BS::priority_thread_pool pool;
};

World::World(const BlockRegistry& registry,
             std::unique_ptr<WorldGenerator> generator, WorldConfig config)
    : m_registry(&registry), m_generator(std::move(generator)), m_config(config)
{
    setViewRadius(m_config.viewRadius);
    setStreamBudgetMs(m_config.streamBudgetMs);

    // One thread is left for the game itself.
    const std::size_t cores = std::max(std::thread::hardware_concurrency(), 2U);
    m_streaming = std::make_unique<Streaming>(cores - 1);
    m_stats.workers = static_cast<int>(m_streaming->pool.get_thread_count());
}

// Worker jobs have no try/catch on purpose. The generator and mesher throw
// only on std::bad_alloc or a bug; neither can be recovered from, and a
// dropped job would leave its chunk "in flight" forever. An exception escaping
// a detached task terminates the process, so the failure is loud, not silent.
World::~World()
{
    // Jobs use the generator, the registry and the queues, which die with
    // this. Whatever they were making is no use any more.
    m_streaming->pool.purge();
    m_streaming->pool.wait();
}

void World::setStreamBudgetMs(F64 ms)
{
    m_config.streamBudgetMs = std::max(ms, 0.0);
}

void World::setViewRadius(int radius)
{
    m_config.viewRadius = std::max(radius, 1);
}

const Chunk* World::chunk(const ChunkPos& position) const
{
    const auto it = m_chunks.find(position);
    return it != m_chunks.end() ? it->second.get() : nullptr;
}

Chunk* World::chunkAt(const ChunkPos& position)
{
    const auto it = m_chunks.find(position);
    return it != m_chunks.end() ? it->second.get() : nullptr;
}

bool World::columnLoaded(I32 x, I32 z) const
{
    return m_columns.contains(columnKey(x, z));
}

BlockId World::block(I32 x, I32 y, I32 z) const
{
    const Chunk* found =
        chunk({.x = chunkCoord(x), .y = chunkCoord(y), .z = chunkCoord(z)});
    return found != nullptr
               ? found->get(localCoord(x), localCoord(y), localCoord(z))
               : kAir;
}

bool World::isSolid(I32 x, I32 y, I32 z) const
{
    const I32 chunkY = chunkCoord(y);
    if (chunkY < m_config.minChunkY)
    {
        return true;
    }
    if (chunkY >= m_config.maxChunkY)
    {
        return false;
    }
    const Chunk* found =
        chunk({.x = chunkCoord(x), .y = chunkY, .z = chunkCoord(z)});
    return found == nullptr ||
           m_registry->isSolid(
               found->get(localCoord(x), localCoord(y), localCoord(z)));
}

void World::setBlock(I32 x, I32 y, I32 z, BlockId id)
{
    const ChunkPos pos{
        .x = chunkCoord(x), .y = chunkCoord(y), .z = chunkCoord(z)};
    Chunk* target = chunkAt(pos);
    if (target == nullptr)
    {
        return;
    }

    const std::array<int, 3> local = {localCoord(x), localCoord(y),
                                      localCoord(z)};
    target->set(local.at(0), local.at(1), local.at(2), id);

    // A block on the border also changes which faces the neighbour shows.
    for (const Face face : kAllFaces)
    {
        const int along = axis(face);
        const int edge = isPositive(face) ? kChunkSize - 1 : 0;
        if (local.at(static_cast<std::size_t>(along)) != edge)
        {
            continue;
        }
        const std::array<int, 3> step = offset(face);
        Chunk* neighbour = chunkAt({.x = pos.x + step.at(0),
                                    .y = pos.y + step.at(1),
                                    .z = pos.z + step.at(2)});
        if (neighbour != nullptr)
        {
            neighbour->markDirty();
        }
    }
}

int World::priority(const ChunkPos& center, const render::Frustum& frustum,
                    int dx, int dz, int reach) const
{
    const int d = distSq(dx, dz);
    const int radius = m_config.viewRadius + reach;
    if (d > radius * radius)
    {
        return kNotWanted;
    }

    // Whole column, from the lowest chunk to the highest.
    const auto size = static_cast<core::F32>(kChunkSize);
    const bx::Vec3 min{static_cast<core::F32>((center.x + dx)) * size,
                       static_cast<core::F32>(m_config.minChunkY) * size,
                       static_cast<core::F32>((center.z + dz)) * size};
    const bx::Vec3 max{min.x + size,
                       static_cast<core::F32>(m_config.maxChunkY) * size,
                       min.z + size};

    // Visible chunks sort before every other kind, whatever their distance.
    constexpr int kTier = 1 << 20;
    const int near = m_config.nearRadius + reach;
    if (frustum.intersectsBox(min, max, static_cast<core::F32>(reach) * size))
    {
        return d;
    }
    const auto margin = static_cast<core::F32>(m_config.prefetchMargin + reach);
    if (d <= near * near || frustum.intersectsBox(min, max, margin * size))
    {
        return kTier + d;
    }
    return kNotWanted;
}

void World::update(const bx::Vec3& viewer, const render::Frustum& frustum,
                   ChunkRenderer& renderer)
{
    const ChunkPos center{
        .x = chunkCoord(static_cast<I32>(std::floor(viewer.x))),
        .y = chunkCoord(static_cast<I32>(std::floor(viewer.y))),
        .z = chunkCoord(static_cast<I32>(std::floor(viewer.z)))};

    // The scans and unloading count against the budget too.
    const core::U64 start = SDL_GetPerformanceCounter();
    const core::U64 deadline = start + msToTicks(m_config.streamBudgetMs);

    unloadFarColumns(center, renderer);
    // Columns first: a column that just arrived can make its neighbours
    // meshable right away.
    collectColumns(center);
    collectMeshes(renderer, deadline);
    startGenerating(center, frustum);
    startMeshing(center, frustum);

    m_stats.center = center;
    m_stats.chunks = m_chunks.size();
    m_stats.columns = m_columns.size();
    m_stats.meshes = renderer.meshCount();
    m_stats.columnsInFlight = static_cast<int>(m_generating.size());
    m_stats.meshesInFlight = static_cast<int>(m_meshing.size());
}

void World::unloadFarColumns(const ChunkPos& center, ChunkRenderer& renderer)
{
    const int keep = m_config.viewRadius + 2;
    const int keepSq = keep * keep;

    for (auto it = m_columns.begin(); it != m_columns.end();)
    {
        const ChunkPos column = *it;
        if (distSq(column.x - center.x, column.z - center.z) <= keepSq)
        {
            ++it;
            continue;
        }

        for (I32 y = m_config.minChunkY; y < m_config.maxChunkY; ++y)
        {
            const ChunkPos pos{.x = column.x, .y = y, .z = column.z};
            m_chunks.erase(pos);
            // A mesh still being made for it is dropped when it arrives.
            m_meshing.erase(pos);
            renderer.remove(pos);
            m_leafSpots.erase(pos);
        }
        it = m_columns.erase(it);
    }
}

void World::generateColumnAsync(const ChunkPos& column)
{
    m_generating.insert(column);

    Streaming* streaming = m_streaming.get();
    const WorldGenerator* generator = m_generator.get();
    const I32 minY = m_config.minChunkY;
    const I32 maxY = m_config.maxChunkY;
    streaming->pool.detach_task(
        [streaming, generator, column, minY, maxY]
        {
            Streaming::Column result{.position = column, .chunks = {}};
            std::vector<Chunk*> raw;
            for (I32 y = minY; y < maxY; ++y)
            {
                result.chunks.push_back(std::make_unique<Chunk>(
                    ChunkPos{.x = column.x, .y = y, .z = column.z}));
                raw.push_back(result.chunks.back().get());
            }
            generator->generateColumn(raw);

            const std::scoped_lock lock(streaming->mutex);
            streaming->columns.push_back(std::move(result));
        },
        BS::pr::normal);
}

void World::collectColumns(const ChunkPos& center)
{
    std::vector<Streaming::Column> done;
    {
        const std::scoped_lock lock(m_streaming->mutex);
        done.swap(m_streaming->columns);
    }

    const core::U64 start = SDL_GetPerformanceCounter();
    const int keep = m_config.viewRadius + 2;
    int taken = 0;
    for (Streaming::Column& column : done)
    {
        m_generating.erase(column.position);
        // The viewer may have moved on while it was being made.
        if (distSq(column.position.x - center.x, column.position.z - center.z) >
            keep * keep)
        {
            continue;
        }

        for (std::unique_ptr<Chunk>& chunk : column.chunks)
        {
            const ChunkPos pos = chunk->position();
            m_chunks.emplace(pos, std::move(chunk));
        }
        m_columns.insert(column.position);
        ++taken;
    }
    m_stats.generateMs = msSince(start);
    m_stats.generatedColumns = taken;
}

void World::startGenerating(const ChunkPos& center,
                            const render::Frustum& frustum)
{
    const auto capacity = static_cast<std::size_t>(kColumnJobsPerWorker) *
                          static_cast<std::size_t>(m_stats.workers);
    const int reach = m_config.viewRadius + 1;

    std::vector<Candidate> missing;
    for (int dz = -reach; dz <= reach; ++dz)
    {
        for (int dx = -reach; dx <= reach; ++dx)
        {
            // One chunk wider than meshing, for the neighbours meshes cull
            // against.
            const int p = priority(center, frustum, dx, dz, 1);
            const ChunkPos column = columnKey(center.x + dx, center.z + dz);
            if (p != kNotWanted && !m_columns.contains(column) &&
                !m_generating.contains(column))
            {
                missing.push_back({.pos = column, .distSq = p});
            }
        }
    }
    std::ranges::sort(missing, {}, &Candidate::distSq);

    std::size_t started = 0;
    while (started < missing.size() && m_generating.size() < capacity)
    {
        generateColumnAsync(missing.at(started).pos);
        ++started;
    }
    m_stats.pendingColumns = static_cast<int>(missing.size() - started);
}

void World::meshChunkAsync(const ChunkPos& position)
{
    Streaming::MeshInput input{.position = position,
                               .ticket = m_nextTicket++,
                               .chunk = chunkAt(position)->snapshot(),
                               .neighbours = {},
                               .sealed = {}};
    for (const Face face : kAllFaces)
    {
        const auto index = static_cast<std::size_t>(face);
        const std::array<int, 3> step = offset(face);
        const Chunk* neighbour = chunkAt({.x = position.x + step.at(0),
                                          .y = position.y + step.at(1),
                                          .z = position.z + step.at(2)});
        if (neighbour != nullptr)
        {
            input.neighbours.at(index) = neighbour->snapshot();
        }
    }
    // Nothing exists below the lowest chunk: its underside is never seen.
    input.sealed.at(static_cast<std::size_t>(Face::NegY)) =
        position.y == m_config.minChunkY;

    // Anything that changes the chunk or its borders from here on marks it
    // dirty again, and it is meshed again once this job is done.
    chunkAt(position)->clearDirty();
    m_meshing.emplace(position, input.ticket);

    Streaming* streaming = m_streaming.get();
    const BlockRegistry* registry = m_registry;
    const TreeCrownParams crown = m_config.crown;
    streaming->pool.detach_task(
        [streaming, registry, crown, input = std::move(input)]
        {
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

            const std::scoped_lock lock(streaming->mutex);
            streaming->meshes.push_back({.position = input.position,
                                         .ticket = input.ticket,
                                         .data = std::move(data)});
        },
        BS::pr::high);
}

void World::collectMeshes(ChunkRenderer& renderer, core::U64 deadline)
{
    std::vector<Streaming::Mesh> done;
    {
        const std::scoped_lock lock(m_streaming->mutex);
        done.swap(m_streaming->meshes);
    }

    const core::U64 start = SDL_GetPerformanceCounter();
    std::size_t used = 0;
    std::size_t next = 0;
    for (; next < done.size(); ++next)
    {
        const Streaming::Mesh& mesh = done.at(next);
        const auto job = m_meshing.find(mesh.position);
        if (job == m_meshing.end() || job->second != mesh.ticket)
        {
            continue; // the chunk was unloaded in the meantime
        }
        if (outOfTime(used, deadline))
        {
            break;
        }
        m_meshing.erase(job);
        renderer.upload(mesh.position, mesh.data);
        if (mesh.data.blobData.empty())
        {
            m_leafSpots.erase(mesh.position);
        }
        else
        {
            m_leafSpots[mesh.position] = leafSpots(mesh.data, mesh.position);
        }
        ++used;
    }

    // What is left over waits for the next update.
    if (next < done.size())
    {
        const std::scoped_lock lock(m_streaming->mutex);
        m_streaming->meshes.insert(
            m_streaming->meshes.begin(),
            std::make_move_iterator(done.begin() +
                                    static_cast<std::ptrdiff_t>(next)),
            std::make_move_iterator(done.end()));
    }
    m_stats.meshMs = msSince(start);
    m_stats.meshedChunks = static_cast<int>(used);
}

void World::startMeshing(const ChunkPos& center, const render::Frustum& frustum)
{
    const auto capacity = static_cast<std::size_t>(kMeshJobsPerWorker) *
                          static_cast<std::size_t>(m_stats.workers);
    const int radius = m_config.viewRadius;

    // A chunk is meshed once its four side neighbours exist, so its borders
    // are culled against real terrain and never need redoing when more of the
    // world streams in.
    std::vector<Candidate> ready;
    for (int dz = -radius; dz <= radius; ++dz)
    {
        for (int dx = -radius; dx <= radius; ++dx)
        {
            const int d = priority(center, frustum, dx, dz, 0);
            const I32 x = center.x + dx;
            const I32 z = center.z + dz;
            if (d == kNotWanted || !columnLoaded(x, z) ||
                !columnLoaded(x + 1, z) || !columnLoaded(x - 1, z) ||
                !columnLoaded(x, z + 1) || !columnLoaded(x, z - 1))
            {
                continue;
            }

            for (I32 y = m_config.minChunkY; y < m_config.maxChunkY; ++y)
            {
                const ChunkPos pos{.x = x, .y = y, .z = z};
                const Chunk* found = chunk(pos);
                // One job per chunk: a chunk edited while it is being meshed
                // waits for that job to finish.
                if (found != nullptr && found->isDirty() &&
                    !m_meshing.contains(pos))
                {
                    ready.push_back({.pos = pos, .distSq = d});
                }
            }
        }
    }
    std::ranges::sort(ready, {}, &Candidate::distSq);

    std::size_t started = 0;
    while (started < ready.size() && m_meshing.size() < capacity)
    {
        meshChunkAsync(ready.at(started).pos);
        ++started;
    }
    m_stats.pendingMeshes = static_cast<int>(ready.size() - started);
}

} // namespace ekrixi::world

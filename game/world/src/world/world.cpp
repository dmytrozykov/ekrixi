#include "world/world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <tracy/Tracy.hpp>

namespace ekrixi::world
{

using namespace ekrixi::content;

namespace
{

using core::I32;

int distSq(int dx, int dz)
{
    return (dx * dx) + (dz * dz);
}

// Generation jobs handed to the workers at once, per worker. A short queue
// keeps the order of the jobs current when the viewer turns.
constexpr int kColumnJobsPerWorker = 2;

// A failed column is retried, as the cause may pass (out of memory), but not
// forever: the generator may fail the same way every time.
constexpr int kColumnAttempts = 3;

ChunkPos columnKey(I32 x, I32 z)
{
    return {.x = x, .y = 0, .z = z};
}

using core::msSince;

} // namespace

std::vector<ChunkPos> wantedColumns(const ChunkPos& center, int radius,
                                    int reach, const ColumnPriority& priority)
{
    const int outer = radius + reach;
    std::vector<std::pair<int, ChunkPos>> ranked;
    const auto side = (2 * static_cast<std::size_t>(outer)) + 1;
    ranked.reserve(side * side);
    for (int dz = -outer; dz <= outer; ++dz)
    {
        for (int dx = -outer; dx <= outer; ++dx)
        {
            const int d = distSq(dx, dz);
            if (d > outer * outer)
            {
                continue;
            }
            const ChunkPos column = columnKey(center.x + dx, center.z + dz);
            const std::optional<int> rank =
                priority ? priority(column.x, column.z, reach) : d;
            if (rank)
            {
                ranked.emplace_back(*rank, column);
            }
        }
    }
    std::ranges::sort(ranked, {}, &std::pair<int, ChunkPos>::first);

    std::vector<ChunkPos> columns;
    columns.reserve(ranked.size());
    for (const auto& [rank, column] : ranked)
    {
        columns.push_back(column);
    }
    return columns;
}

ChunkPos chunkContaining(const bx::Vec3& position)
{
    return {.x = chunkCoord(static_cast<I32>(std::floor(position.x))),
            .y = chunkCoord(static_cast<I32>(std::floor(position.y))),
            .z = chunkCoord(static_cast<I32>(std::floor(position.z)))};
}

// A column the workers finished.
struct World::Column
{
    ChunkPos position; // y = 0
    std::vector<std::unique_ptr<Chunk>> chunks;
};

World::World(const BlockRegistry& registry, jobs::JobSystem& jobs,
             std::unique_ptr<WorldGenerator> generator, WorldConfig config)
    : m_registry(&registry),
      m_jobs(&jobs),
      m_generator(std::move(generator)),
      m_config(config),
      m_finished(std::make_shared<jobs::Outbox<Column>>())
{
    setViewRadius(m_config.viewRadius);
}

World::~World()
{
    m_finished->cancel();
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

void World::markDirty(const ChunkPos& position)
{
    if (Chunk* target = chunkAt(position))
    {
        target->markDirty();
    }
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

std::optional<ChunkSnapshot> World::takeSnapshot(const ChunkPos& position)
{
    Chunk* target = chunkAt(position);
    if (target == nullptr || !target->isDirty())
    {
        return std::nullopt;
    }

    ChunkSnapshot snapshot{
        .chunk = target->snapshot(), .neighbours = {}, .sealed = {}};
    for (const Face face : kAllFaces)
    {
        const std::array<int, 3> step = offset(face);
        const Chunk* neighbour = chunk({.x = position.x + step.at(0),
                                        .y = position.y + step.at(1),
                                        .z = position.z + step.at(2)});
        if (neighbour != nullptr)
        {
            snapshot.neighbours.at(static_cast<std::size_t>(face)) =
                neighbour->snapshot();
        }
    }
    // Nothing exists below the lowest chunk: its underside is never seen.
    snapshot.sealed.at(static_cast<std::size_t>(Face::NegY)) =
        position.y == m_config.minChunkY;

    target->clearDirty();
    return snapshot;
}

void World::update(const bx::Vec3& viewer, const ColumnPriority& priority)
{
    ZoneScopedN("World::update");
    const ChunkPos center = chunkContaining(viewer);

    if (m_state == WorldLoadState::ShuttingDown ||
        m_state == WorldLoadState::Stopped)
    {
        drainJobs();
    }
    else
    {
        if (m_state == WorldLoadState::NotStarted)
        {
            m_state = WorldLoadState::Initializing;
        }
        unloadFarColumns(center);
        collectColumns(center);
        dropFailedColumns();
        startGenerating(center, priority);
        if (m_state == WorldLoadState::Initializing && spawnAreaIn(center))
        {
            m_state = WorldLoadState::Ready;
        }
    }

    m_stats.center = center;
    m_stats.chunks = m_chunks.size();
    m_stats.columns = m_columns.size();
    m_stats.columnsInFlight = static_cast<int>(m_generating.size());
    m_stats.failedColumns = static_cast<int>(
        std::ranges::count_if(m_columnFailures, [](const auto& entry)
                              { return entry.second >= kColumnAttempts; }));
}

void World::shutdown()
{
    if (m_state == WorldLoadState::ShuttingDown ||
        m_state == WorldLoadState::Stopped)
    {
        return;
    }
    m_finished->cancel();
    m_chunks.clear();
    m_columns.clear();
    m_state = WorldLoadState::ShuttingDown;
    drainJobs();

    m_stats.chunks = 0;
    m_stats.columns = 0;
    m_stats.pendingColumns = 0;
    m_stats.columnsInFlight = static_cast<int>(m_generating.size());
    m_stats.generatedColumns = 0;
    m_stats.generateMs = 0.0;
}

void World::drainJobs()
{
    // Handles first: a job pushes before its handle reads finished, so take()
    // then gets the result of every job forgotten here.
    std::erase_if(m_generating,
                  [](const auto& entry) { return entry.second.finished(); });
    (void)m_finished->take();
    if (m_generating.empty())
    {
        m_state = WorldLoadState::Stopped;
    }
}

bool World::spawnAreaIn(const ChunkPos& center) const
{
    const std::array<ChunkPos, 5> area = {
        columnKey(center.x, center.z), columnKey(center.x + 1, center.z),
        columnKey(center.x - 1, center.z), columnKey(center.x, center.z + 1),
        columnKey(center.x, center.z - 1)};
    return std::ranges::all_of(area, [this](const ChunkPos& column)
                               { return m_columns.contains(column); });
}

void World::unloadFarColumns(const ChunkPos& center)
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
            m_chunks.erase({.x = column.x, .y = y, .z = column.z});
        }
        it = m_columns.erase(it);
    }

    // A column the viewer comes back to is tried again.
    std::erase_if(m_columnFailures,
                  [&center, keepSq](const auto& entry)
                  {
                      return distSq(entry.first.x - center.x,
                                    entry.first.z - center.z) > keepSq;
                  });
}

void World::generateColumnAsync(const ChunkPos& column)
{
    const I32 minY = m_config.minChunkY;
    const I32 maxY = m_config.maxChunkY;
    jobs::JobHandle job = m_jobs->run(
        "generate column (" + std::to_string(column.x) + ", " +
            std::to_string(column.z) + ")",
        jobs::Workload::Throughput,
        [finished = m_finished, generator = m_generator, column, minY, maxY]
        {
            ZoneScopedN("generate column");
            if (finished->cancelled())
            {
                return;
            }
            Column result{.position = column, .chunks = {}};
            std::vector<Chunk*> raw;
            for (I32 y = minY; y < maxY; ++y)
            {
                result.chunks.push_back(std::make_unique<Chunk>(
                    ChunkPos{.x = column.x, .y = y, .z = column.z}));
                raw.push_back(result.chunks.back().get());
            }
            generator->generateColumn(raw);

            finished->push(std::move(result));
        });
    m_generating.emplace(column, std::move(job));
}

void World::collectColumns(const ChunkPos& center)
{
    std::vector<Column> done = m_finished->take();

    const core::U64 start = SDL_GetPerformanceCounter();
    const int keep = m_config.viewRadius + 2;
    int taken = 0;
    for (Column& column : done)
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
        m_columnFailures.erase(column.position);
        ++taken;
    }
    m_stats.generateMs = msSince(start);
    m_stats.generatedColumns = taken;
}

void World::dropFailedColumns()
{
    for (auto it = m_generating.begin(); it != m_generating.end();)
    {
        if (it->second.state() != jobs::JobHandle::State::Failed)
        {
            ++it;
            continue;
        }
        // Given up: in, but with no chunks. The neighbours are then meshed,
        // and the hole stays solid like any block that isn't loaded.
        if (++m_columnFailures[it->first] >= kColumnAttempts)
        {
            m_columns.insert(it->first);
        }
        it = m_generating.erase(it);
    }
}

void World::startGenerating(const ChunkPos& center,
                            const ColumnPriority& priority)
{
    const auto capacity = static_cast<std::size_t>(kColumnJobsPerWorker) *
                          static_cast<std::size_t>(m_jobs->workers());

    int pending = 0;
    // One chunk wider than the view, for the neighbours.
    for (const ChunkPos& column :
         wantedColumns(center, m_config.viewRadius, 1, priority))
    {
        if (m_columns.contains(column) || m_generating.contains(column))
        {
            continue;
        }
        if (m_generating.size() < capacity)
        {
            generateColumnAsync(column);
        }
        else
        {
            ++pending;
        }
    }
    m_stats.pendingColumns = pending;
}

} // namespace ekrixi::world

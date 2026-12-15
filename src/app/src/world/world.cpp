#include "world/world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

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

F64 msSince(core::U64 start)
{
    return 1000.0 * static_cast<F64>(SDL_GetPerformanceCounter() - start) /
           static_cast<F64>(SDL_GetPerformanceFrequency());
}

} // namespace

World::World(const BlockRegistry& registry,
             std::unique_ptr<WorldGenerator> generator, WorldConfig config)
    : m_registry(&registry), m_generator(std::move(generator)), m_config(config)
{
    setViewRadius(m_config.viewRadius);
    setStreamBudgetMs(m_config.streamBudgetMs);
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
    const core::U64 budget = msToTicks(m_config.streamBudgetMs);

    unloadFarColumns(center, renderer);
    // Generation alone can't use the whole budget: meshing is what makes the
    // terrain visible.
    generateColumns(center, frustum, start + (budget / 2));
    meshChunks(center, frustum, renderer, start + budget);

    m_stats.center = center;
    m_stats.chunks = m_chunks.size();
    m_stats.columns = m_columns.size();
    m_stats.meshes = renderer.meshCount();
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
            renderer.remove(pos);
        }
        it = m_columns.erase(it);
    }
}

void World::generateColumn(I32 x, I32 z)
{
    std::vector<Chunk*> column;
    for (I32 y = m_config.minChunkY; y < m_config.maxChunkY; ++y)
    {
        const ChunkPos pos{.x = x, .y = y, .z = z};
        auto created = std::make_unique<Chunk>(pos);
        column.push_back(created.get());
        m_chunks.emplace(pos, std::move(created));
    }
    m_generator->generateColumn(column);
    m_columns.insert(columnKey(x, z));
}

void World::generateColumns(const ChunkPos& center,
                            const render::Frustum& frustum, core::U64 deadline)
{
    const int reach = m_config.viewRadius + 1;

    std::vector<Candidate> missing;
    for (int dz = -reach; dz <= reach; ++dz)
    {
        for (int dx = -reach; dx <= reach; ++dx)
        {
            // One chunk wider than meshing, for the neighbours meshes cull
            // against.
            const int p = priority(center, frustum, dx, dz, 1);
            if (p != kNotWanted && !columnLoaded(center.x + dx, center.z + dz))
            {
                missing.push_back(
                    {.pos = columnKey(center.x + dx, center.z + dz),
                     .distSq = p});
            }
        }
    }
    std::ranges::sort(missing, {}, &Candidate::distSq);

    const core::U64 start = SDL_GetPerformanceCounter();
    std::size_t done = 0;
    for (; done < missing.size() && !outOfTime(done, deadline); ++done)
    {
        generateColumn(missing.at(done).pos.x, missing.at(done).pos.z);
    }
    m_stats.generateMs = msSince(start);
    m_stats.generatedColumns = static_cast<int>(done);
    m_stats.pendingColumns = static_cast<int>(missing.size() - done);
}

void World::meshChunks(const ChunkPos& center, const render::Frustum& frustum,
                       ChunkRenderer& renderer, core::U64 deadline)
{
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
                if (found != nullptr && found->isDirty())
                {
                    ready.push_back({.pos = pos, .distSq = d});
                }
            }
        }
    }
    std::ranges::sort(ready, {}, &Candidate::distSq);

    const core::U64 start = SDL_GetPerformanceCounter();
    std::size_t done = 0;
    for (; done < ready.size() && !outOfTime(done, deadline); ++done)
    {
        const ChunkPos pos = ready.at(done).pos;
        Chunk* target = chunkAt(pos);

        ChunkNeighbours neighbours;
        for (const Face face : kAllFaces)
        {
            const std::array<int, 3> step = offset(face);
            neighbours.byFace.at(static_cast<std::size_t>(face)) =
                chunk({.x = pos.x + step.at(0),
                       .y = pos.y + step.at(1),
                       .z = pos.z + step.at(2)});
        }
        // Nothing exists below the lowest chunk: its underside is never seen.
        neighbours.sealed.at(static_cast<std::size_t>(Face::NegY)) =
            pos.y == m_config.minChunkY;

        renderer.upload(pos, meshChunk(*target, neighbours, *m_registry));
        target->clearDirty();
    }
    m_stats.meshMs = msSince(start);
    m_stats.meshedChunks = static_cast<int>(done);
    m_stats.pendingMeshes = static_cast<int>(ready.size() - done);
}

} // namespace ekrixi::world

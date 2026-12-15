#ifndef EKRIXI_WORLD_WORLD_HPP
#define EKRIXI_WORLD_WORLD_HPP

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include <bx/math.h>

#include "core/core.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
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
    // Work done per update() call, so streaming never stalls a frame.
    int columnsPerFrame = 4;
    int meshesPerFrame = 8;
};

// What the last update() did, for the debug overlay.
struct WorldStats
{
    std::size_t chunks = 0;
    std::size_t columns = 0;
    std::size_t meshes = 0; // GPU meshes held by the ChunkRenderer
    int pendingColumns = 0; // wanted but not generated yet
    int pendingMeshes = 0;  // dirty and ready to mesh, not meshed yet
    core::F64 generateMs = 0.0;
    core::F64 meshMs = 0.0;
    ChunkPos center; // chunk the viewer is in
};

// An infinite world: owns the chunks around the viewer, creates them with a
// WorldGenerator as the viewer moves, drops them when it moves away and keeps
// their GPU meshes up to date. A column is every chunk at one (x, z); columns
// are the unit of loading.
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

    // Streams columns in and out around `viewer` (world block coordinates) and
    // meshes chunks that need it, within the per-frame budgets. Meshes go to
    // `renderer`.
    void update(const bx::Vec3& viewer, ChunkRenderer& renderer);

    // nullptr when that chunk is not loaded.
    [[nodiscard]] const Chunk* chunk(const ChunkPos& position) const;

    // World block coordinates. Air when the block is not loaded.
    [[nodiscard]] BlockId block(core::I32 x, core::I32 y, core::I32 z) const;

    // Does nothing when the block is not loaded. Also marks the neighbouring
    // chunks dirty when the block is on a chunk border.
    void setBlock(core::I32 x, core::I32 y, core::I32 z, BlockId id);

    [[nodiscard]] int viewRadius() const { return m_config.viewRadius; }

    void setViewRadius(int radius);

    [[nodiscard]] const WorldStats& stats() const { return m_stats; }

private:
    struct Candidate
    {
        ChunkPos pos;
        int distSq = 0;
    };

    [[nodiscard]] Chunk* chunkAt(const ChunkPos& position);
    [[nodiscard]] bool columnLoaded(core::I32 x, core::I32 z) const;

    void unloadFarColumns(const ChunkPos& center, ChunkRenderer& renderer);
    void generateColumns(const ChunkPos& center);
    void meshChunks(const ChunkPos& center, ChunkRenderer& renderer);
    void generateColumn(core::I32 x, core::I32 z);

    const BlockRegistry* m_registry;
    std::unique_ptr<WorldGenerator> m_generator;
    WorldConfig m_config;

    std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash> m_chunks;
    // Loaded columns, as ChunkPos with y = 0.
    std::unordered_set<ChunkPos, ChunkPosHash> m_columns;
    WorldStats m_stats;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_HPP

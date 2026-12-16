#ifndef EKRIXI_WORLD_WORLD_HPP
#define EKRIXI_WORLD_WORLD_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <bx/math.h>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "jobs/job_system.hpp"
#include "jobs/outbox.hpp"
#include "world/chunk.hpp"
#include "world/world_generator.hpp"

namespace ekrixi::world
{

struct WorldConfig
{
    // Columns around the viewer that are wanted (a disc, in chunks). Columns
    // up to 1 further out are generated too, so each of those has all its
    // neighbours, and up to 2 further out are kept before being unloaded.
    int viewRadius = 8;
    // Chunk rows that exist, [minChunkY, maxChunkY). The world is infinite in X
    // and Z only.
    int minChunkY = 0;
    int maxChunkY = 8;
};

// Orders the loading of the column at (x, z), in chunk units: lower comes
// sooner, nullopt means not now. `reach` asks for the wanted area to be that
// many chunks wider.
using ColumnPriority =
    std::function<std::optional<int>(core::I32 x, core::I32 z, int reach)>;

// The columns within `radius` + `reach` chunks of `center` that `priority`
// wants, soonest first; without one, all of them, nearest first.
[[nodiscard]] std::vector<ChunkPos>
wantedColumns(const ChunkPos& center, int radius, int reach,
              const ColumnPriority& priority);

// The chunk that contains the point `position`, in world block coordinates.
[[nodiscard]] ChunkPos chunkContaining(const bx::Vec3& position);

// What the last update() did, for the debug overlay.
struct WorldStats
{
    std::size_t chunks = 0;
    std::size_t columns = 0;
    int pendingColumns = 0;     // wanted, not generating yet
    int columnsInFlight = 0;    // being generated on the workers
    int failedColumns = 0;      // their generation threw; left unloaded
    int generatedColumns = 0;   // taken in this update
    core::F64 generateMs = 0.0; // main thread time taking in columns
    ChunkPos center;            // chunk the viewer is in
};

// An infinite world: owns the chunks around the viewer, creates them with a
// WorldGenerator as the viewer moves and drops them when it moves away. A
// column is every chunk at one (x, z); columns are the unit of loading.
//
// Columns are generated on a JobSystem. The thread that calls update() (and
// every other member) owns the chunks; workers hand back finished columns
// through a queue, and others only ever get snapshots, so no chunk is read by a
// worker while the world changes it.
//
// Generated terrain is not saved: an unloaded column comes back from the
// generator when the viewer returns, so edits made with setBlock() are lost
// with it.
class World
{
public:
    // `registry` and `jobs` must outlive the world.
    World(const content::BlockRegistry& registry, jobs::JobSystem& jobs,
          std::unique_ptr<WorldGenerator> generator, WorldConfig config = {});

    // Jobs still queued do nothing.
    ~World();

    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;

    // Streams columns in and out around `viewer` (world block coordinates), in
    // the order `priority` gives. Work is handed to the workers a few jobs at a
    // time, so the order stays current when it changes.
    void update(const bx::Vec3& viewer, const ColumnPriority& priority = {});

    // nullptr when that chunk is not loaded.
    [[nodiscard]] const Chunk* chunk(const ChunkPos& position) const;

    [[nodiscard]] bool columnLoaded(core::I32 x, core::I32 z) const;

    // Copies the chunk at `position` and its neighbours, and marks it clean:
    // it turns dirty again when it or its borders change. nullopt when the
    // chunk isn't loaded or hasn't changed since the last call.
    [[nodiscard]] std::optional<ChunkSnapshot>
    takeSnapshot(const ChunkPos& position);

    // World block coordinates. Air when the block is not loaded.
    [[nodiscard]] content::BlockId block(core::I32 x, core::I32 y,
                                         core::I32 z) const;

    // Whether the player is stopped at this block: solid blocks, and blocks
    // that are not loaded yet, so nothing falls through terrain that has not
    // streamed in. Below the lowest chunk row is solid too (a floor); above
    // the highest row is open air.
    [[nodiscard]] bool isSolid(core::I32 x, core::I32 y, core::I32 z) const;

    // Does nothing when the block is not loaded. Also marks the neighbouring
    // chunks dirty when the block is on a chunk border.
    void setBlock(core::I32 x, core::I32 y, core::I32 z, content::BlockId id);

    [[nodiscard]] int viewRadius() const { return m_config.viewRadius; }

    void setViewRadius(int radius);

    [[nodiscard]] const WorldStats& stats() const { return m_stats; }

    [[nodiscard]] const WorldGenerator& generator() const
    {
        return *m_generator;
    }

    [[nodiscard]] const WorldConfig& config() const { return m_config; }

private:
    [[nodiscard]] Chunk* chunkAt(const ChunkPos& position);

    struct Column;

    void unloadFarColumns(const ChunkPos& center);
    // Takes in the columns the workers finished.
    void collectColumns(const ChunkPos& center);
    // Gives up on the columns whose job threw.
    void dropFailedColumns();
    // Starts jobs for the best candidates until the workers have enough queued.
    void startGenerating(const ChunkPos& center,
                         const ColumnPriority& priority);
    void generateColumnAsync(const ChunkPos& column);

    const content::BlockRegistry* m_registry;
    jobs::JobSystem* m_jobs;
    std::shared_ptr<const WorldGenerator> m_generator;
    WorldConfig m_config;

    std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash> m_chunks;
    // Loaded columns, as ChunkPos with y = 0.
    std::unordered_set<ChunkPos, ChunkPosHash> m_columns;
    // Columns being generated, as ChunkPos with y = 0.
    std::unordered_map<ChunkPos, jobs::JobHandle, ChunkPosHash> m_generating;
    // Columns not to generate again: the generator is deterministic, so it
    // would only fail the same way.
    std::unordered_set<ChunkPos, ChunkPosHash> m_failedColumns;
    WorldStats m_stats;
    // Shared with the jobs, which may outlive the world.
    std::shared_ptr<jobs::Outbox<Column>> m_finished;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_HPP

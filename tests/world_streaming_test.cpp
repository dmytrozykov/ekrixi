#include <chrono>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "jobs/job_system.hpp"
#include "render/camera.hpp"
#include "render/frustum.hpp"
#include "test_blocks.hpp"
#include "world/flat_generator.hpp"
#include "world/world.hpp"
#include "world_renderer/chunk_mesh_queue.hpp"

using namespace ekrixi::content;
using namespace ekrixi::world;
using namespace ekrixi::world_renderer;
using ekrixi::core::U64;
using ekrixi::jobs::JobSystem;
using ekrixi::render::Camera;
using ekrixi::render::Frustum;
using ekrixi::test::TestBlocks;

namespace
{

const bx::Vec3 kViewer{0.0F, 8.0F, 0.0F};
constexpr U64 kNoDeadline = std::numeric_limits<U64>::max();

std::unique_ptr<World> flatWorld(const TestBlocks& blocks, JobSystem& jobs,
                                 int viewRadius = 1)
{
    return std::make_unique<World>(
        blocks.registry, jobs,
        std::make_unique<FlatGenerator>(std::vector<FlatLayer>{
            {.block = blocks.registry.find("stone"), .thickness = 4}}),
        WorldConfig{.viewRadius = viewRadius, .minChunkY = 0, .maxChunkY = 1});
}

// Updates until every column around kViewer that is wanted has arrived.
void load(World& world, const ColumnPriority& priority = {})
{
    for (int i = 0; i < 2000; ++i)
    {
        world.update(kViewer, priority);
        if (world.stats().columnsInFlight == 0 &&
            world.stats().pendingColumns == 0)
        {
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    FAIL("the world did not load");
}

// Empty terrain, except that the column at (0, 0) cannot be generated.
class FailingGenerator : public WorldGenerator
{
public:
    void generate(Chunk& chunk) const override
    {
        if (chunk.position().x == 0 && chunk.position().z == 0)
        {
            throw std::runtime_error("no terrain here");
        }
    }
};

} // namespace

TEST_CASE("a column that fails to generate is given up on", "[world][jobs]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    World world(blocks.registry, jobs, std::make_unique<FailingGenerator>(),
                WorldConfig{.viewRadius = 1, .minChunkY = 0, .maxChunkY = 1});
    load(world);

    CHECK_FALSE(world.columnLoaded(0, 0));
    CHECK(world.columnLoaded(1, 0));
    CHECK(world.stats().failedColumns == 1);

    world.update(kViewer);
    jobs.waitIdle();
    world.update(kViewer);
    CHECK(world.stats().columnsInFlight == 0);

    const auto failures = jobs.takeFailures();
    REQUIRE(failures.size() == 1);
    CHECK(failures.front().job == "generate column (0, 0)");
    CHECK(failures.front().error == "no terrain here");
}

TEST_CASE("finished meshes do not hold back new jobs", "[world][mesh]")
{
    const TestBlocks blocks;
    // One worker: eight meshing jobs at once.
    JobSystem jobs({.workerThreads = 1});
    const std::unique_ptr<World> world = flatWorld(blocks, jobs, 3);
    ChunkMeshQueue queue(blocks.registry, jobs);
    load(*world);

    queue.start(*world, kViewer, {});
    REQUIRE(queue.inFlight() == 8);
    jobs.waitIdle();

    // Nothing has been collected, but the workers are free again.
    queue.start(*world, kViewer, {});
    CHECK(queue.inFlight() == 16);
    jobs.waitIdle();

    // Twice the capacity waiting to be collected is as far as it goes.
    queue.start(*world, kViewer, {});
    CHECK(queue.inFlight() == 16);
    CHECK(queue.pending() > 0);
}

TEST_CASE("a world's chunks are meshed, remeshed on edits and forgotten",
          "[world][mesh]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> owned = flatWorld(blocks, jobs);
    World& world = *owned;
    ChunkMeshQueue queue(blocks.registry, jobs);

    std::vector<ChunkPos> meshed;
    const auto streamUntil = [&](std::size_t wanted)
    {
        for (int i = 0; i < 2000 && meshed.size() < wanted; ++i)
        {
            world.update(kViewer);
            queue.start(world, kViewer, {});
            queue.collect(kNoDeadline,
                          [&](const ChunkPos& position, const ChunkMeshData&)
                          { meshed.push_back(position); });
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return std::unordered_set<ChunkPos, ChunkPosHash>(meshed.begin(),
                                                          meshed.end());
    };

    // The column the viewer is in and its four neighbours.
    const std::unordered_set<ChunkPos, ChunkPosHash> around{
        {}, {.x = 1}, {.x = -1}, {.z = 1}, {.z = -1}};
    REQUIRE(streamUntil(5) == around);
    CHECK(queue.inFlight() == 0);
    CHECK_FALSE(world.takeSnapshot({}).has_value());

    meshed.clear();
    world.setBlock(8, 3, 8, kAir);
    CHECK(streamUntil(1) ==
          std::unordered_set<ChunkPos, ChunkPosHash>{ChunkPos{}});

    // A block on a chunk's border also changes the neighbour.
    meshed.clear();
    world.setBlock(kChunkSize - 1, 3, 8, kAir);
    CHECK(streamUntil(2) ==
          std::unordered_set<ChunkPos, ChunkPosHash>{{}, {.x = 1}});

    // A job whose column is gone is dropped.
    world.setBlock(8, 2, 8, kAir);
    queue.start(world, kViewer, {});
    REQUIRE(queue.inFlight() == 1);
    world.update({10000.0F, 8.0F, 0.0F});
    queue.dropUnloaded(world);
    CHECK(queue.inFlight() == 0);
}

TEST_CASE("a column is meshed only once its four neighbours exist",
          "[world][mesh]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    ChunkMeshQueue queue(blocks.registry, jobs);

    load(*world, [](auto x, auto z, int) -> std::optional<int>
         { return x == 0 && z == 0 ? std::optional<int>(0) : std::nullopt; });
    REQUIRE(world->columnLoaded(0, 0));
    queue.start(*world, kViewer, {});
    CHECK(queue.inFlight() == 0);
}

TEST_CASE("finished meshes are taken within the deadline or thrown away",
          "[world][mesh]")
{
    const TestBlocks blocks;
    auto jobs = std::make_unique<JobSystem>();
    const std::unique_ptr<World> world = flatWorld(blocks, *jobs);
    ChunkMeshQueue queue(blocks.registry, *jobs);
    load(*world);
    queue.start(*world, kViewer, {});
    REQUIRE(queue.inFlight() == 5);

    int taken = 0;
    const auto take = [&](const ChunkPos&, const ChunkMeshData&)
    {
        ++taken;
    };

    SECTION("a deadline that has passed still lets one through per call")
    {
        jobs.reset(); // waits for the meshes
        for (int i = 1; i <= 5; ++i)
        {
            queue.collect(0, take);
            CHECK(taken == i);
        }
        CHECK(queue.inFlight() == 0);
    }
    SECTION("unloaded chunks")
    {
        // Far away: the columns are unloaded, and none are wanted instead.
        world->update({10000.0F, 8.0F, 0.0F},
                      [](auto, auto, int) -> std::optional<int>
                      { return std::nullopt; });
        jobs.reset();
        queue.dropUnloaded(*world);
        queue.collect(kNoDeadline, take);
        CHECK(taken == 0);
    }
    SECTION("a reset")
    {
        queue.reset({});
        jobs.reset();
        queue.collect(kNoDeadline, take);
        CHECK(taken == 0);
        CHECK(queue.inFlight() == 0);
    }
}

TEST_CASE("visible columns come first and far ones behind are not wanted",
          "[world][mesh]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    // At (0, 0, -4), looking down +Z.
    const Camera camera;
    const ColumnPriority priority = viewPriority(
        *world, camera.position(), Frustum::fromCamera(camera, 1.0F));

    const auto ahead = priority(0, 2, 0);
    const auto besideViewer = priority(0, -2, 0);
    REQUIRE(ahead.has_value());
    REQUIRE(besideViewer.has_value());
    CHECK(*ahead < *besideViewer);
    CHECK_FALSE(priority(0, -20, 0).has_value());
}

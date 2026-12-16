#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <new>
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

// Updates until every column around `viewer` that is wanted has arrived.
void load(World& world, const ColumnPriority& priority = {},
          const bx::Vec3& viewer = kViewer)
{
    for (int i = 0; i < 2000; ++i)
    {
        world.update(viewer, priority);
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

// Empty terrain that fails once, at (0, 0), as if out of memory.
class FlakyGenerator : public WorldGenerator
{
public:
    void generate(Chunk& chunk) const override
    {
        if (chunk.position().x == 0 && chunk.position().z == 0 &&
            !m_failed.exchange(true))
        {
            throw std::bad_alloc();
        }
    }

private:
    mutable std::atomic<bool> m_failed = false;
};

// Waits until `done`, for jobs that waitIdle() cannot wait for because some
// are held.
template <typename Predicate>
void waitFor(const Predicate& done)
{
    for (int i = 0; i < 10000; ++i)
    {
        if (done())
        {
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    FAIL("timed out");
}

// What a GatedGenerator did, readable after its world is gone.
struct Probe
{
    std::atomic<int> entered = 0;
    std::atomic<bool> destroyed = false;
};

// Empty terrain whose held columns wait for the gate.
//
// Declare the gate's promise after the JobSystem: a failed REQUIRE then
// abandons the promise first, which releases the workers that ~JobSystem joins.
class GatedGenerator : public WorldGenerator
{
public:
    using Held = std::function<bool(ekrixi::core::I32, ekrixi::core::I32)>;

    GatedGenerator(
        std::shared_ptr<Probe> probe, std::shared_future<void> gate,
        Held held = [](auto, auto) { return true; })
        : m_probe(std::move(probe)),
          m_gate(std::move(gate)),
          m_held(std::move(held))
    {
    }

    ~GatedGenerator() override { m_probe->destroyed = true; }

    GatedGenerator(const GatedGenerator&) = delete;
    GatedGenerator& operator=(const GatedGenerator&) = delete;
    GatedGenerator(GatedGenerator&&) = delete;
    GatedGenerator& operator=(GatedGenerator&&) = delete;

    void generate(Chunk& chunk) const override
    {
        ++m_probe->entered;
        if (m_held(chunk.position().x, chunk.position().z))
        {
            m_gate.wait();
        }
    }

private:
    std::shared_ptr<Probe> m_probe;
    std::shared_future<void> m_gate;
    Held m_held;
};

std::unique_ptr<World> gatedWorld(const TestBlocks& blocks, JobSystem& jobs,
                                  std::unique_ptr<GatedGenerator> generator,
                                  int viewRadius = 1)
{
    return std::make_unique<World>(
        blocks.registry, jobs, std::move(generator),
        WorldConfig{.viewRadius = viewRadius, .minChunkY = 0, .maxChunkY = 1});
}

} // namespace

TEST_CASE("a column that keeps failing to generate is given up on",
          "[world][jobs]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    World world(blocks.registry, jobs, std::make_unique<FailingGenerator>(),
                WorldConfig{.viewRadius = 1, .minChunkY = 0, .maxChunkY = 1});
    load(world);

    // Loaded without chunks, and solid.
    CHECK(world.columnLoaded(0, 0));
    CHECK(world.chunk({}) == nullptr);
    CHECK(world.isSolid(0, 8, 0));
    CHECK(world.stats().failedColumns == 1);
    CHECK(world.loadState() == WorldLoadState::Ready);

    // Its 4 neighbours are meshed all the same.
    ChunkMeshQueue queue(blocks.registry, jobs);
    queue.start(world, kViewer, {});
    CHECK(queue.inFlight() == 4);

    jobs.waitIdle();
    world.update(kViewer);
    CHECK(world.stats().columnsInFlight == 0);

    const auto failures = jobs.takeFailures();
    REQUIRE(failures.size() == 3);
    CHECK(failures.front().job == "generate column (0, 0)");
    CHECK(failures.front().error == "no terrain here");
}

TEST_CASE("a column that fails once is generated again", "[world][jobs]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    World world(blocks.registry, jobs, std::make_unique<FlakyGenerator>(),
                WorldConfig{.viewRadius = 1, .minChunkY = 0, .maxChunkY = 1});
    load(world);

    CHECK(world.chunk({}) != nullptr);
    CHECK(world.stats().failedColumns == 0);
    CHECK(jobs.takeFailures().size() == 1);
}

TEST_CASE("a failed column is forgotten once the viewer leaves it",
          "[world][jobs]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    World world(blocks.registry, jobs, std::make_unique<FailingGenerator>(),
                WorldConfig{.viewRadius = 1, .minChunkY = 0, .maxChunkY = 1});
    load(world);
    REQUIRE(jobs.takeFailures().size() == 3);

    load(world, {}, {10000.0F, 8.0F, 0.0F});
    CHECK_FALSE(world.columnLoaded(0, 0));
    CHECK(world.stats().failedColumns == 0);

    load(world);
    CHECK(world.stats().failedColumns == 1);
    CHECK(jobs.takeFailures().size() == 3);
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

TEST_CASE("a failed mesh is retried a few times", "[world][mesh]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    ChunkMeshQueue queue(blocks.registry, jobs);
    load(*world);

    // Starts what is dirty and waits for it, until nothing is left to do.
    const auto settle = [&]
    {
        for (int i = 0; i < 10; ++i)
        {
            queue.start(*world, kViewer, {});
            jobs.waitIdle();
            queue.collect(kNoDeadline,
                          [](const ChunkPos&, const ChunkMeshData&) {});
        }
    };
    settle();
    REQUIRE(queue.failed() == 0);

    // A block the registry does not have makes the mesher throw.
    world->setBlock(8, 8, 8, BlockId{200});
    settle();
    CHECK(queue.failed() == 3);
    CHECK(queue.inFlight() == 0);

    // A later edit gets its own retries.
    world->setBlock(8, 9, 8, BlockId{200});
    settle();
    CHECK(queue.failed() == 6);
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

TEST_CASE("a world loads its spawn area before it is ready",
          "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> gate;
    const auto probe = std::make_shared<Probe>();
    const std::unique_ptr<World> world = gatedWorld(
        blocks, jobs,
        std::make_unique<GatedGenerator>(probe, gate.get_future().share()));

    CHECK(world->loadState() == WorldLoadState::NotStarted);
    CHECK(world->stats().columnsInFlight == 0);
    CHECK(probe->entered == 0);

    world->update(kViewer);
    CHECK(world->loadState() == WorldLoadState::Initializing);
    CHECK(world->stats().columnsInFlight == 2);
    CHECK(world->stats().pendingColumns > 0);

    gate.set_value();
    load(*world);
    CHECK(world->loadState() == WorldLoadState::Ready);
}

TEST_CASE("ready does not wait for the whole view radius", "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> gate;
    const auto probe = std::make_shared<Probe>();
    // Only the viewer's column and its 4 neighbours can be generated.
    const std::unique_ptr<World> world =
        gatedWorld(blocks, jobs,
                   std::make_unique<GatedGenerator>(
                       probe, gate.get_future().share(),
                       [](auto x, auto z) { return (x * x) + (z * z) > 1; }),
                   2);

    waitFor(
        [&]
        {
            world->update(kViewer);
            return world->loadState() == WorldLoadState::Ready;
        });
    CHECK(world->columnLoaded(0, 0));
    CHECK(world->columnLoaded(1, 0));
    CHECK(world->columnLoaded(-1, 0));
    CHECK(world->columnLoaded(0, 1));
    CHECK(world->columnLoaded(0, -1));
    CHECK_FALSE(world->columnLoaded(2, 0));
    CHECK(world->stats().columnsInFlight > 0);

    gate.set_value();
}

TEST_CASE("ready stays ready when the viewer outruns streaming",
          "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    load(*world);
    REQUIRE(world->loadState() == WorldLoadState::Ready);

    world->update({10000.0F, 8.0F, 0.0F});
    CHECK_FALSE(world->columnLoaded(0, 0));
    CHECK(world->loadState() == WorldLoadState::Ready);
}

TEST_CASE("shutting down waits out the jobs in flight", "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> gate;
    const auto probe = std::make_shared<Probe>();
    const std::unique_ptr<World> world =
        gatedWorld(blocks, jobs,
                   std::make_unique<GatedGenerator>(
                       probe, gate.get_future().share(),
                       [](auto x, auto z) { return x != 0 || z != 0; }));

    // The viewer's column is in, two more jobs are in flight: one held on the
    // worker and one queued behind it.
    waitFor(
        [&]
        {
            world->update(kViewer);
            return world->columnLoaded(0, 0) && probe->entered == 2;
        });
    REQUIRE(world->stats().columnsInFlight == 2);

    world->shutdown();
    CHECK(world->loadState() == WorldLoadState::ShuttingDown);
    CHECK(world->chunk({}) == nullptr);
    CHECK_FALSE(world->columnLoaded(0, 0));
    CHECK(world->stats().chunks == 0);
    CHECK(world->stats().columns == 0);

    world->update(kViewer);
    CHECK(world->loadState() == WorldLoadState::ShuttingDown);
    CHECK(world->stats().columnsInFlight == 2);

    gate.set_value();
    jobs.waitIdle();
    world->update(kViewer);
    CHECK(world->loadState() == WorldLoadState::Stopped);
    CHECK(world->stats().columnsInFlight == 0);
    CHECK(world->stats().columns == 0);
    // The queued job skipped its work.
    CHECK(probe->entered == 2);

    world->shutdown();
    world->update(kViewer);
    jobs.waitIdle();
    CHECK(world->loadState() == WorldLoadState::Stopped);
    CHECK(probe->entered == 2);
}

TEST_CASE("a world shut down before its first update stops at once",
          "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);

    world->shutdown();
    CHECK(world->loadState() == WorldLoadState::Stopped);

    world->update(kViewer);
    CHECK(world->loadState() == WorldLoadState::Stopped);
    CHECK(world->stats().columnsInFlight == 0);
    CHECK(world->stats().pendingColumns == 0);
}

TEST_CASE("destroying a world with jobs queued and running",
          "[world][lifecycle]")
{
    const TestBlocks blocks;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> gate;
    const auto probe = std::make_shared<Probe>();
    std::unique_ptr<World> world = gatedWorld(
        blocks, jobs,
        std::make_unique<GatedGenerator>(probe, gate.get_future().share()));

    SECTION("one running, one queued")
    {
        world->update(kViewer);
        waitFor([&] { return probe->entered == 1; });
        world.reset();
        // The running job still uses the generator.
        CHECK_FALSE(probe->destroyed);

        gate.set_value();
        jobs.waitIdle();
        CHECK(probe->entered == 1);
        CHECK(probe->destroyed);
        CHECK(jobs.takeFailures().empty());
    }
    SECTION("results finished but never collected")
    {
        gate.set_value();
        world->update(kViewer);
        jobs.waitIdle();
        REQUIRE(probe->entered == 2);
        world.reset();
        CHECK(probe->destroyed);
        CHECK(jobs.takeFailures().empty());
    }
}

TEST_CASE("columns are kept within two chunks of the view and unloaded past it",
          "[world][streaming]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    load(*world);

    // View radius 1: kept up to 3 chunks away.
    constexpr auto kSize = static_cast<float>(kChunkSize);
    world->update({3.0F * kSize, 8.0F, 0.0F});
    CHECK(world->columnLoaded(0, 0));

    world->update({4.0F * kSize, 8.0F, 0.0F});
    CHECK_FALSE(world->columnLoaded(0, 0));
    CHECK(world->chunk({}) == nullptr);
}

TEST_CASE("an unloaded column comes back from the generator without its edits",
          "[world][streaming]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs);
    load(*world);
    const BlockId stone = blocks.registry.find("stone");
    world->setBlock(8, 3, 8, kAir);
    REQUIRE(world->block(8, 3, 8) == kAir);

    world->update({10000.0F, 8.0F, 0.0F});
    REQUIRE_FALSE(world->columnLoaded(0, 0));

    load(*world);
    CHECK(world->block(8, 3, 8) == stone);
}

TEST_CASE("a column that arrives after the viewer left is thrown away",
          "[world][streaming]")
{
    const TestBlocks blocks;
    JobSystem jobs({.workerThreads = 1});
    std::promise<void> gate;
    const auto probe = std::make_shared<Probe>();
    const std::unique_ptr<World> world = gatedWorld(
        blocks, jobs,
        std::make_unique<GatedGenerator>(probe, gate.get_future().share()));
    const bx::Vec3 away{10000.0F, 8.0F, 0.0F};

    world->update(kViewer);
    // The workers are full, so nothing is started for the new position.
    world->update(away);
    REQUIRE(world->stats().columnsInFlight == 2);
    REQUIRE(world->stats().pendingColumns > 0);

    gate.set_value();
    jobs.waitIdle();
    world->update(away);
    CHECK_FALSE(world->columnLoaded(0, 0));
    CHECK(world->stats().columns == 0);

    load(*world, {}, away);
    CHECK(world->columnLoaded(chunkContaining(away).x, 0));
    CHECK_FALSE(world->columnLoaded(0, 0));
}

TEST_CASE("shrinking the view radius unloads the outer columns",
          "[world][streaming]")
{
    const TestBlocks blocks;
    JobSystem jobs;
    const std::unique_ptr<World> world = flatWorld(blocks, jobs, 3);
    load(*world);
    REQUIRE(world->columnLoaded(4, 0));

    world->setViewRadius(1);
    world->update(kViewer);
    CHECK_FALSE(world->columnLoaded(4, 0));
    CHECK(world->columnLoaded(3, 0));
}

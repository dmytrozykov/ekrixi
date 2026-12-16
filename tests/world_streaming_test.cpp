#include <chrono>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "jobs/job_pool.hpp"
#include "test_blocks.hpp"
#include "world/flat_generator.hpp"
#include "world/world.hpp"
#include "world_renderer/chunk_mesh_queue.hpp"

using namespace ekrixi::world;
using namespace ekrixi::world_renderer;
using ekrixi::jobs::JobPool;
using ekrixi::test::TestBlocks;

TEST_CASE("a world's chunks are meshed, remeshed on edits and forgotten",
          "[world][mesh]")
{
    const TestBlocks blocks;
    JobPool jobs;
    World world(blocks.registry, jobs,
                std::make_unique<FlatGenerator>(std::vector<FlatLayer>{
                    {.block = blocks.registry.find("stone"), .thickness = 4}}),
                {.viewRadius = 1, .minChunkY = 0, .maxChunkY = 1});
    ChunkMeshQueue queue(blocks.registry, jobs);

    int meshes = 0;
    const auto streamUntil = [&](int wanted)
    {
        const bx::Vec3 viewer{0.0F, 8.0F, 0.0F};
        for (int i = 0; i < 2000 && meshes < wanted; ++i)
        {
            world.update(viewer);
            queue.start(world, viewer, {});
            queue.collect(std::numeric_limits<ekrixi::core::U64>::max(),
                          [&](const ChunkPos&, const ChunkMeshData&)
                          { ++meshes; });
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return meshes;
    };

    // The column the viewer is in and its four neighbours.
    REQUIRE(streamUntil(5) == 5);
    CHECK(queue.inFlight() == 0);
    CHECK_FALSE(world.takeSnapshot({}).has_value());

    world.setBlock(8, 3, 8, kAir);
    CHECK(streamUntil(6) == 6);

    // A job whose column is gone is dropped.
    world.setBlock(8, 2, 8, kAir);
    queue.start(world, {0.0F, 8.0F, 0.0F}, {});
    REQUIRE(queue.inFlight() == 1);
    world.update({10000.0F, 8.0F, 0.0F});
    queue.dropUnloaded(world);
    CHECK(queue.inFlight() == 0);
}

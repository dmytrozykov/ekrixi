#include <catch2/catch_test_macros.hpp>

#include "test_blocks.hpp"
#include "world/flat_generator.hpp"

using namespace ekrixi::content;
using namespace ekrixi::world;

TEST_CASE("flat layers stack upward from y = 0", "[generator]")
{
    const FlatGenerator generator(
        {{.block = 1, .thickness = 2}, {.block = 2, .thickness = 1}});
    Chunk chunk;
    generator.generate(chunk);

    CHECK(chunk.get(0, 0, 0) == 1);
    CHECK(chunk.get(31, 1, 31) == 1);
    CHECK(chunk.get(0, 2, 0) == 2);
    CHECK(chunk.get(0, 3, 0) == kAir);
}

TEST_CASE("below y = 0 is the first layer and high up is air", "[generator]")
{
    const FlatGenerator generator({{.block = 1, .thickness = 2}});

    Chunk below(ChunkPos{.y = -1});
    generator.generate(below);
    CHECK(below.isUniform());
    CHECK(below.get(0, 0, 0) == 1);

    Chunk above(ChunkPos{.y = 1});
    generator.generate(above);
    CHECK(above.isEmpty());
}

TEST_CASE("a flat LOD tile matches the downsampled chunks", "[generator][lod]")
{
    using ekrixi::test::TestBlocks;
    const TestBlocks blocks;
    const FlatGenerator generator(
        {{.block = TestBlocks::kStone, .thickness = 9},
         {.block = TestBlocks::kDirt, .thickness = 2},
         {.block = TestBlocks::kWater, .thickness = 3}});
    const LodTilePos position{.level = 2};

    const LodTileData fast = generator.generateLod(position, blocks.registry);
    const LodTileData exact =
        generator.WorldGenerator::generateLod(position, blocks.registry);

    bool equal = true;
    for (int y = 0; y < kChunkSize; ++y)
    {
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                equal = equal && fast.cells.chunk.get(x, y, z) ==
                                     exact.cells.chunk.get(x, y, z);
            }
        }
    }
    CHECK(equal);
}

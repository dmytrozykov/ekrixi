#include <catch2/catch_test_macros.hpp>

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

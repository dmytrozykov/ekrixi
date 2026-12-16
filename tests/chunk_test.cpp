#include <algorithm>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "world/chunk.hpp"

using namespace ekrixi::content;
using namespace ekrixi::world;

TEST_CASE("world coordinates floor into chunks", "[chunk]")
{
    CHECK(chunkCoord(0) == 0);
    CHECK(chunkCoord(31) == 0);
    CHECK(chunkCoord(32) == 1);
    CHECK(chunkCoord(-1) == -1);
    CHECK(chunkCoord(-33) == -2);
    CHECK(localCoord(33) == 1);
    CHECK(localCoord(-1) == 31);
}

TEST_CASE("set counts non-air blocks and marks the chunk dirty", "[chunk]")
{
    Chunk chunk;
    chunk.clearDirty();

    chunk.set(1, 2, 3, kAir);
    CHECK_FALSE(chunk.isDirty());
    CHECK(chunk.isUniform());

    chunk.set(1, 2, 3, 7);
    CHECK(chunk.get(1, 2, 3) == 7);
    CHECK(chunk.get(3, 2, 1) == kAir);
    CHECK(chunk.solidCount() == 1);
    CHECK(chunk.isDirty());

    chunk.set(1, 2, 3, kAir);
    CHECK(chunk.isEmpty());
}

TEST_CASE("a snapshot does not see later edits", "[chunk]")
{
    Chunk chunk;
    chunk.set(0, 0, 0, 1);
    const Chunk snapshot = chunk.snapshot();

    chunk.set(0, 0, 0, 2);
    CHECK(snapshot.get(0, 0, 0) == 1);
    CHECK(chunk.get(0, 0, 0) == 2);
}

TEST_CASE("assign stays uniform when every block is the same", "[chunk]")
{
    std::vector<BlockId> blocks(kChunkVolume, 5);
    Chunk chunk;

    chunk.assign(std::span<const BlockId, kChunkVolume>(blocks));
    CHECK(chunk.isUniform());
    CHECK(chunk.isFull());

    blocks.at(0) = kAir;
    chunk.assign(std::span<const BlockId, kChunkVolume>(blocks));
    CHECK_FALSE(chunk.isUniform());
    CHECK(chunk.solidCount() == kChunkVolume - 1);
}

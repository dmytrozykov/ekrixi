#include <catch2/catch_test_macros.hpp>

#include "test_blocks.hpp"
#include "world/chunk_mesher.hpp"

using ekrixi::test::TestBlocks;
using namespace ekrixi::world;

TEST_CASE("an empty chunk has no mesh", "[mesher]")
{
    const TestBlocks blocks;
    const ChunkMeshData mesh = meshChunk(Chunk{}, {}, blocks.registry);
    CHECK(mesh.quads == 0);
    CHECK(mesh.quadData.empty());
}

TEST_CASE("a lone block has six faces", "[mesher]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.visibleFaces == 6);
    CHECK(mesh.quads == 6);
    CHECK(mesh.quadData.size() == 6 * kQuadWords);
}

TEST_CASE("faces merge only when the texture matches", "[mesher]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);

    SECTION("same block")
    {
        chunk.set(6, 5, 5, TestBlocks::kStone);
        const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
        CHECK(mesh.visibleFaces == 10);
        CHECK(mesh.quads == 6);
    }

    SECTION("different blocks")
    {
        chunk.set(6, 5, 5, TestBlocks::kDirt);
        const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
        CHECK(mesh.visibleFaces == 10);
        CHECK(mesh.quads == 10);
    }
}

TEST_CASE("translucent blocks go into their own list", "[mesher]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    chunk.set(6, 5, 5, TestBlocks::kWater);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    // Stone shows through the water; water's face against stone is hidden.
    CHECK(mesh.quadData.size() == 6 * kQuadWords);
    CHECK(mesh.translucentQuadData.size() == 5 * kQuadWords);
}

TEST_CASE("chunk borders are culled against neighbours", "[mesher]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.fill(TestBlocks::kStone);
    Chunk solid;
    solid.fill(TestBlocks::kStone);
    ChunkNeighbours neighbours;

    SECTION("missing neighbours count as air")
    {
        const ChunkMeshData mesh =
            meshChunk(chunk, neighbours, blocks.registry);
        CHECK(mesh.visibleFaces == 6 * kChunkSize * kChunkSize);
        CHECK(mesh.quads == 6);
    }

    SECTION("a sealed border has no faces")
    {
        neighbours.sealed.at(static_cast<std::size_t>(Face::NegY)) = true;
        CHECK(meshChunk(chunk, neighbours, blocks.registry).quads == 5);
    }

    SECTION("a buried chunk has no faces")
    {
        neighbours.byFace.fill(&solid);
        CHECK(meshChunk(chunk, neighbours, blocks.registry).quads == 0);
    }
}

TEST_CASE("a hexagonal block is a run, not quads", "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kLog);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.quads == 0);
    CHECK(mesh.visibleFaces == 0);
    REQUIRE(mesh.hexRuns == 1);
    REQUIRE(mesh.hexData.size() == kHexWords);

    const ekrixi::core::U32 word0 = mesh.hexData.at(0);
    CHECK((word0 & 31U) == 5U);
    CHECK(((word0 >> 5U) & 31U) == 5U);
    CHECK(((word0 >> 10U) & 31U) == 5U);
    CHECK(((word0 >> 15U) & 31U) == 0U); // one block
    CHECK(((word0 >> 20U) & 1U) == 1U);  // top cap
    CHECK(((word0 >> 21U) & 1U) == 1U);  // bottom cap
}

TEST_CASE("a stack of hexagonal blocks is one run", "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk chunk;
    for (int y = 3; y < 6; ++y)
    {
        chunk.set(7, y, 9, TestBlocks::kLog);
    }
    chunk.set(7, 7, 9, TestBlocks::kLog); // a gap splits it

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    REQUIRE(mesh.hexRuns == 2);
    CHECK(((mesh.hexData.at(0) >> 5U) & 31U) == 3U);
    CHECK(((mesh.hexData.at(0) >> 15U) & 31U) == 2U); // three blocks
    CHECK(((mesh.hexData.at(kHexWords) >> 5U) & 31U) == 7U);
}

TEST_CASE("caps are hidden by opaque blocks", "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    chunk.set(5, 6, 5, TestBlocks::kLog);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    REQUIRE(mesh.hexRuns == 1);
    CHECK(((mesh.hexData.at(0) >> 20U) & 1U) == 1U);
    CHECK(((mesh.hexData.at(0) >> 21U) & 1U) == 0U);
}

TEST_CASE("blocks next to a hexagonal block still show their faces",
          "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    chunk.set(6, 5, 5, TestBlocks::kLog);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.quads == 6);
    CHECK(mesh.hexRuns == 1);
}

TEST_CASE("a trunk continues across a chunk border", "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk lower;
    lower.set(2, kChunkSize - 1, 2, TestBlocks::kLog);
    Chunk upper;
    upper.set(2, 0, 2, TestBlocks::kLog);

    ChunkNeighbours neighbours;
    neighbours.byFace.at(static_cast<std::size_t>(Face::PosY)) = &upper;
    const ChunkMeshData mesh = meshChunk(lower, neighbours, blocks.registry);
    REQUIRE(mesh.hexRuns == 1);
    // The same block goes on above, so there is no cap there.
    CHECK(((mesh.hexData.at(0) >> 20U) & 1U) == 0U);
    CHECK(((mesh.hexData.at(0) >> 21U) & 1U) == 1U);
}

TEST_CASE("the bottom cap at the closed edge of the world is not drawn",
          "[mesher][hex]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(2, 0, 2, TestBlocks::kLog);

    ChunkNeighbours neighbours;
    const auto bottomCap = [&]
    {
        return (meshChunk(chunk, neighbours, blocks.registry).hexData.at(0) >>
                21U) &
               1U;
    };
    CHECK(bottomCap() == 1U);
    neighbours.sealed.at(static_cast<std::size_t>(Face::NegY)) = true;
    CHECK(bottomCap() == 0U);
}

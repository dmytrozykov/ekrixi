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

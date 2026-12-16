#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "test_blocks.hpp"
#include "world/tree_crown.hpp"
#include "world_renderer/chunk_mesher.hpp"

using ekrixi::test::TestBlocks;
using namespace ekrixi::content;
using namespace ekrixi::world;
using namespace ekrixi::world_renderer;
namespace core = ekrixi::core;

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

TEST_CASE("the top of a trunk grows a crown", "[mesher][crown]")
{
    const TestBlocks blocks;
    Chunk chunk(ChunkPos{.x = 3, .y = 1, .z = -2});
    for (int y = 4; y < 9; ++y)
    {
        chunk.set(7, y, 9, TestBlocks::kTreeLog);
    }

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.crowns == 1);
    CHECK_FALSE(mesh.branchData.empty());
    CHECK_FALSE(mesh.blobData.empty());
    CHECK(mesh.branchData.size() % kBranchWords == 0);
    CHECK(mesh.blobData.size() % kBlobWords == 0);

    // The same chunk meshed again, or with other chunks edited, gives the same
    // crown; one somewhere else gives another.
    const ChunkMeshData again = meshChunk(chunk, {}, blocks.registry);
    CHECK(again.branchData == mesh.branchData);
    CHECK(again.blobData == mesh.blobData);

    Chunk moved(ChunkPos{.x = 4, .y = 1, .z = -2});
    for (int y = 4; y < 9; ++y)
    {
        moved.set(7, y, 9, TestBlocks::kTreeLog);
    }
    CHECK(meshChunk(moved, {}, blocks.registry).blobData != mesh.blobData);
}

TEST_CASE("a block without a crown grows nothing", "[mesher][crown]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.crowns == 0);
    CHECK(mesh.branchData.empty());
    CHECK(mesh.blobData.empty());
}

TEST_CASE("a trunk across a chunk border grows one crown, in the upper chunk",
          "[mesher][crown]")
{
    const TestBlocks blocks;
    Chunk lower(ChunkPos{.x = 0, .y = 0, .z = 0});
    Chunk upper(ChunkPos{.x = 0, .y = 1, .z = 0});
    for (int y = kChunkSize - 3; y < kChunkSize; ++y)
    {
        lower.set(2, y, 2, TestBlocks::kTreeLog);
    }
    for (int y = 0; y < 3; ++y)
    {
        upper.set(2, y, 2, TestBlocks::kTreeLog);
    }

    ChunkNeighbours below;
    below.byFace.at(static_cast<std::size_t>(Face::PosY)) = &upper;
    CHECK(meshChunk(lower, below, blocks.registry).crowns == 0);

    ChunkNeighbours above;
    above.byFace.at(static_cast<std::size_t>(Face::NegY)) = &lower;
    const ChunkMeshData mesh = meshChunk(upper, above, blocks.registry);
    REQUIRE(mesh.crowns == 1);

    // The trunk is six blocks tall, not three, so branches start low: the top
    // is at y = 3, and a three block trunk's lowest branch would start at
    // about y = 1.4.
    ekrixi::core::F32 lowest = 1.0e9F;
    for (std::size_t i = 0; i < mesh.branchData.size(); i += kBranchWords)
    {
        lowest =
            std::min(lowest, unpackCrownPoint(mesh.branchData.at(i)).at(1));
    }
    CHECK(lowest < 1.0F);
}

TEST_CASE("only the top of a stack of logs grows a crown", "[mesher][crown]")
{
    const TestBlocks blocks;
    Chunk chunk;
    for (int y = 0; y < 4; ++y)
    {
        chunk.set(5, y, 5, TestBlocks::kTreeLog);
    }
    chunk.set(9, 3, 9, TestBlocks::kTreeLog);
    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.crowns == 2);
}

TEST_CASE("a prop is one record and hides nothing", "[mesher][props]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    chunk.set(5, 6, 5, TestBlocks::kPebble);
    chunk.set(9, 5, 9, TestBlocks::kTallGrass);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    // The stone block shows all six faces: the pebble above it hides none.
    CHECK(mesh.visibleFaces == 6);
    REQUIRE(mesh.props == 1);
    REQUIRE(mesh.propData.size() == kPropWords);
    // Grass has a list of its own: it has its own distances.
    REQUIRE(mesh.grass == 1);
    REQUIRE(mesh.grassData.size() == kPropWords);

    const ekrixi::core::U32 grass = mesh.grassData.at(0);
    CHECK(((grass >> 15U) & 3U) == 2U); // kind: grass
    const ekrixi::core::U32 pebble = mesh.propData.at(0);
    CHECK((pebble & 31U) == 5U);
    CHECK(((pebble >> 5U) & 31U) == 6U);
    CHECK(((pebble >> 10U) & 31U) == 5U);
    CHECK(((pebble >> 15U) & 3U) == 0U); // kind: pebble
}

TEST_CASE("a prop looks the same each time its chunk is meshed",
          "[mesher][props]")
{
    const TestBlocks blocks;
    Chunk chunk(ChunkPos{.x = 3, .y = 1, .z = -2});
    chunk.set(4, 4, 4, TestBlocks::kTallGrass);
    const ChunkMeshData first = meshChunk(chunk, {}, blocks.registry);
    const ChunkMeshData second = meshChunk(chunk, {}, blocks.registry);
    CHECK(first.grassData == second.grassData);

    // A tuft elsewhere gets other random bits.
    Chunk other(ChunkPos{.x = 4, .y = 1, .z = -2});
    other.set(4, 4, 4, TestBlocks::kTallGrass);
    CHECK(meshChunk(other, {}, blocks.registry).grassData != first.grassData);
}

TEST_CASE("opaque quads are counted per face", "[mesher][faces]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    for (const core::U32 quads : mesh.faceQuads)
    {
        CHECK(quads == 1);
    }
}

TEST_CASE("water is not counted in the opaque faces", "[mesher][faces]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kWater);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK_FALSE(mesh.translucentQuadData.empty());
    for (const core::U32 quads : mesh.faceQuads)
    {
        CHECK(quads == 0);
    }
}

TEST_CASE("the quads of a face are contiguous in face order", "[mesher][faces]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);
    chunk.set(9, 5, 5, TestBlocks::kStone);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    core::U32 quad = 0;
    for (std::size_t face = 0; face < mesh.faceQuads.size(); ++face)
    {
        for (core::U32 i = 0; i < mesh.faceQuads.at(face); ++i, ++quad)
        {
            const core::U32 word =
                mesh.quadData.at(std::size_t{quad} * kQuadWords);
            CHECK(((word >> 25) & 7U) == face);
        }
    }
    CHECK(quad * kQuadWords == mesh.quadData.size());
}

TEST_CASE("a viewer sees the faces that point towards it", "[mesher][faces]")
{
    constexpr auto kBit = [](Face face)
    {
        return static_cast<core::U8>(1U << static_cast<unsigned>(face));
    };
    const ChunkPos origin{.x = 0, .y = 0, .z = 0};

    // Far along +X, +Y and +Z: only the positive faces.
    CHECK(facesSeenFrom(origin, 500.0F, 500.0F, 500.0F) ==
          (kBit(Face::PosX) | kBit(Face::PosY) | kBit(Face::PosZ)));
    // Far along -X, -Y and -Z: only the negative faces.
    CHECK(facesSeenFrom(origin, -500.0F, -500.0F, -500.0F) ==
          (kBit(Face::NegX) | kBit(Face::NegY) | kBit(Face::NegZ)));
    // Inside: all of them.
    CHECK(facesSeenFrom(origin, 16.0F, 16.0F, 16.0F) == 0x3F);
    // On the boundary plane the face is kept.
    CHECK((facesSeenFrom(origin, 0.0F, 16.0F, 16.0F) & kBit(Face::PosX)) != 0);
    CHECK((facesSeenFrom(origin, 32.0F, 16.0F, 16.0F) & kBit(Face::NegX)) != 0);
    // Chunk position is taken into account.
    CHECK(facesSeenFrom({2, 0, 0}, 16.0F, 16.0F, 16.0F) ==
          (0x3F & ~kBit(Face::PosX)));
}

TEST_CASE("faces to draw merge into runs of quads", "[mesher][faces]")
{
    // Quads per face: +X 2, -X 3, +Y 0, -Y 4, +Z 5, -Z 6.
    const std::array<core::U32, kFaceCount> quads = {2, 3, 0, 4, 5, 6};

    SECTION("everything is one run")
    {
        const QuadRuns runs = faceRuns(quads, 0x3F);
        REQUIRE(runs.size == 1);
        CHECK(runs.runs.at(0).first == 0);
        CHECK(runs.runs.at(0).count == 20);
    }
    SECTION("nothing is no run")
    {
        CHECK(faceRuns(quads, 0).size == 0);
    }
    SECTION("alternate faces give separate runs")
    {
        // +X, +Y (empty), +Z: +X at 0, +Z at 9.
        const QuadRuns runs = faceRuns(quads, 0b010101);
        REQUIRE(runs.size == 2);
        CHECK(runs.runs.at(0).first == 0);
        CHECK(runs.runs.at(0).count == 2);
        CHECK(runs.runs.at(1).first == 9);
        CHECK(runs.runs.at(1).count == 5);
    }
    SECTION("an empty face between two seen ones does not split them")
    {
        // -X and -Y with the empty +Y between them are one run.
        const QuadRuns runs = faceRuns(quads, 0b001010);
        REQUIRE(runs.size == 1);
        CHECK(runs.runs.at(0).first == 2);
        CHECK(runs.runs.at(0).count == 7);
    }
    SECTION("at most three runs")
    {
        const std::array<core::U32, kFaceCount> ones = {1, 1, 1, 1, 1, 1};
        const QuadRuns runs = faceRuns(ones, 0b010101);
        CHECK(runs.size == 3);
    }
}

TEST_CASE("a stack of placed logs grows no crown", "[mesher][crown]")
{
    const TestBlocks blocks;
    Chunk chunk;
    for (int y = 0; y < 4; ++y)
    {
        chunk.set(5, y, 5, TestBlocks::kLog);
    }
    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.hexRuns == 1);
    CHECK(mesh.crowns == 0);
    CHECK(mesh.branchData.empty());
    CHECK(mesh.blobData.empty());
}

TEST_CASE("a tree on its own has the trunk and the crown it grew",
          "[mesher][crown]")
{
    const TestBlocks blocks;
    const TreeCrown crown =
        growCrown(crownSeed(4, 20, 25), {0.5F, 0.0F, 0.5F}, 5, {});
    const ChunkMeshData mesh =
        meshTree(blocks.registry, TestBlocks::kTreeLog, 5, crown);
    CHECK(mesh.hexRuns == 1);
    CHECK(mesh.crowns == 1);
    CHECK(mesh.blobData.size() == crown.blobs.size() * kBlobWords);
    CHECK(mesh.branchData.size() == crown.branches.size() * kBranchWords);

    // The same trunk standing in a chunk has the same crown, shifted to where
    // it stands: the seed only depends on where the top of the trunk is.
    Chunk chunk(ChunkPos{.x = 0, .y = 0, .z = 0});
    for (int y = 16; y < 21; ++y)
    {
        chunk.set(4, y, 25, TestBlocks::kTreeLog);
    }
    const ChunkMeshData standing = meshChunk(chunk, {}, blocks.registry);
    REQUIRE(standing.blobData.size() == mesh.blobData.size());
    CHECK(standing.hexRuns == 1);
    // First blob: the same radius, seed and layer; the centre moved by the
    // position of the trunk (4, 16, 25).
    CHECK(standing.blobData.at(1) == mesh.blobData.at(1));
    CHECK(standing.blobData.at(2) == mesh.blobData.at(2));
}

TEST_CASE("the clumps of leaves of a mesh are found in world coordinates",
          "[mesher][crown]")
{
    const TestBlocks blocks;
    const ChunkPos at{.x = 2, .y = 1, .z = -3};
    Chunk chunk(at);
    for (int y = 4; y < 9; ++y)
    {
        chunk.set(7, y, 9, TestBlocks::kTreeLog);
    }
    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    const std::vector<LeafSpot> spots = leafSpots(mesh, at);
    REQUIRE(spots.size() == mesh.blobData.size() / kBlobWords);
    REQUIRE_FALSE(spots.empty());
    for (const LeafSpot& spot : spots)
    {
        // Around the trunk at (2 * 32 + 7, 32 + 4.., -3 * 32 + 9).
        CHECK(std::abs(spot.centre.at(0) - 71.5F) < kCrownReachSide + 0.5F);
        CHECK(std::abs(spot.centre.at(2) - (-86.5F)) < kCrownReachSide + 0.5F);
        CHECK(spot.centre.at(1) > 36.0F);
        CHECK(spot.radius > 0.5F);
        CHECK(spot.radius < 3.0F);
    }
    CHECK(leafSpots(ChunkMeshData{}, at).empty());
}

TEST_CASE("each crown has a sprite of its whole tree", "[mesher][crown][lod]")
{
    const TestBlocks blocks;
    Chunk chunk;
    for (int y = 3; y < 8; ++y)
    {
        chunk.set(10, y, 12, TestBlocks::kTreeLog);
    }

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    REQUIRE(mesh.treeData.size() == kTreeWords);
    CHECK(mesh.hexData.empty());
    CHECK(mesh.trunkHexData.size() == kHexWords);

    const core::U32 at = mesh.treeData.at(0);
    CHECK(static_cast<int>(at & 1023U) - kTreePackOrigin == 10);
    CHECK(static_cast<int>((at >> 10U) & 1023U) - kTreePackOrigin == 3);
    CHECK(static_cast<int>((at >> 20U) & 1023U) - kTreePackOrigin == 12);
    const core::U32 size = mesh.treeData.at(1);
    CHECK((size & 255U) == 5U);
    CHECK(((size >> 8U) & 255U) >= 5U); // the crown tops the trunk
    CHECK(((size >> 16U) & 255U) > 0U);
    const auto layers = blocks.registry.crown(TestBlocks::kTreeLog);
    REQUIRE(layers);
    CHECK((mesh.treeData.at(2) & 0xFFFFU) == layers->leaves);
    CHECK((mesh.treeData.at(2) >> 16U) == layers->bark);
}

TEST_CASE("the sprite of a trunk from the chunk below starts there",
          "[mesher][crown][lod]")
{
    const TestBlocks blocks;
    Chunk lower(ChunkPos{.x = 0, .y = 0, .z = 0});
    Chunk upper(ChunkPos{.x = 0, .y = 1, .z = 0});
    lower.set(2, 30, 2, TestBlocks::kTreeLog);
    lower.set(2, 31, 2, TestBlocks::kTreeLog);
    upper.set(2, 0, 2, TestBlocks::kTreeLog);

    ChunkNeighbours neighbours;
    neighbours.byFace.at(static_cast<std::size_t>(Face::NegY)) = &lower;
    const ChunkMeshData mesh = meshChunk(upper, neighbours, blocks.registry);
    REQUIRE(mesh.treeData.size() == kTreeWords);
    CHECK(static_cast<int>((mesh.treeData.at(0) >> 10U) & 1023U) -
              kTreePackOrigin ==
          -2);
    CHECK((mesh.treeData.at(1) & 255U) == 3U);
}

TEST_CASE("placed logs are not trunks", "[mesher][crown][lod]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(4, 4, 4, TestBlocks::kLog);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry);
    CHECK(mesh.hexData.size() == kHexWords);
    CHECK(mesh.trunkHexData.empty());
    CHECK(mesh.treeData.empty());
}

TEST_CASE("the level of detail is written into each quad", "[mesher][lod]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(5, 5, 5, TestBlocks::kStone);

    const ChunkMeshData mesh = meshChunk(chunk, {}, blocks.registry, {}, 3);
    REQUIRE(mesh.quads == 6);
    for (std::size_t i = 1; i < mesh.quadData.size(); i += kQuadWords)
    {
        CHECK(((mesh.quadData.at(i) >> 16U) & 7U) == 3U);
    }
}

TEST_CASE("a face hidden by the neighbour is a skirt", "[mesher][lod]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(31, 5, 5, TestBlocks::kStone);
    Chunk east(ChunkPos{.x = 1});
    east.set(0, 5, 5, TestBlocks::kStone);

    ChunkNeighbours neighbours;
    neighbours.byFace.at(static_cast<std::size_t>(Face::PosX)) = &east;
    const ChunkMeshData mesh = meshChunk(chunk, neighbours, blocks.registry);
    CHECK(mesh.quads == 5);
    CHECK(mesh.skirtQuadData.size() == kQuadWords);
    CHECK(mesh.skirtFaceQuads.at(static_cast<std::size_t>(Face::PosX)) == 1);
}

TEST_CASE("water and faces inside the chunk make no skirts", "[mesher][lod]")
{
    const TestBlocks blocks;
    Chunk chunk;
    chunk.set(31, 5, 5, TestBlocks::kWater);
    chunk.set(8, 8, 8, TestBlocks::kStone);
    chunk.set(9, 8, 8, TestBlocks::kStone);
    Chunk east(ChunkPos{.x = 1});
    east.set(0, 5, 5, TestBlocks::kWater);

    ChunkNeighbours neighbours;
    neighbours.byFace.at(static_cast<std::size_t>(Face::PosX)) = &east;
    const ChunkMeshData mesh = meshChunk(chunk, neighbours, blocks.registry);
    CHECK(mesh.skirtQuadData.empty());
}

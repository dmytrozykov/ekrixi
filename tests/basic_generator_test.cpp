#include <algorithm>
#include <memory>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "world/basic_generator.hpp"

using namespace ekrixi::world;

namespace
{

constexpr BasicBlocks kBlocks{.stone = 1,
                              .dirt = 2,
                              .grass = 3,
                              .sand = 4,
                              .gravel = 5,
                              .water = 6,
                              .log = 7};
constexpr int kRows = BasicGenerator::kTerrainHeight / kChunkSize;

std::vector<std::unique_ptr<Chunk>> column(const BasicGenerator& generator)
{
    std::vector<std::unique_ptr<Chunk>> chunks;
    std::vector<Chunk*> raw;
    for (int y = 0; y < kRows; ++y)
    {
        chunks.push_back(
            std::make_unique<Chunk>(ChunkPos{.x = -3, .y = y, .z = 7}));
        raw.push_back(chunks.back().get());
    }
    generator.generateColumn(raw);
    return chunks;
}

bool sameBlocks(const Chunk& a, const Chunk& b)
{
    for (int y = 0; y < kChunkSize; ++y)
    {
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                if (a.get(x, y, z) != b.get(x, y, z))
                {
                    return false;
                }
            }
        }
    }
    return true;
}

} // namespace

TEST_CASE("a column matches its chunks generated one by one", "[generator]")
{
    const BasicGenerator generator({.seed = 1234}, kBlocks);
    for (const auto& chunk : column(generator))
    {
        Chunk single(chunk->position());
        generator.generate(single);
        CHECK(sameBlocks(*chunk, single));
    }
}

TEST_CASE("the seed decides the terrain", "[generator]")
{
    const auto first = column(BasicGenerator({.seed = 1}, kBlocks));
    const auto again = column(BasicGenerator({.seed = 1}, kBlocks));
    const auto other = column(BasicGenerator({.seed = 2}, kBlocks));

    bool differs = false;
    for (std::size_t i = 0; i < first.size(); ++i)
    {
        CHECK(sameBlocks(*first.at(i), *again.at(i)));
        differs = differs || !sameBlocks(*first.at(i), *other.at(i));
    }
    CHECK(differs);
}

TEST_CASE("below the terrain is stone and above it is air", "[generator]")
{
    const BasicGenerator generator({.seed = 1}, kBlocks);

    Chunk below(ChunkPos{.y = -1});
    generator.generate(below);
    CHECK(below.isFull());
    CHECK(below.get(0, 0, 0) == kBlocks.stone);

    Chunk above(ChunkPos{.y = kRows});
    generator.generate(above);
    CHECK(above.isEmpty());
}

TEST_CASE("trees are trunks on grass of varying height", "[generator][trees]")
{
    const BasicGenerator generator({.seed = 99, .treeChance = 1.0}, kBlocks);
    const auto chunks = column(generator);

    const auto at = [&chunks](int x, int y, int z)
    {
        return chunks.at(static_cast<std::size_t>(y / kChunkSize))
            ->get(x, y % kChunkSize, z);
    };

    int trunks = 0;
    int lowest = 1000;
    int highest = 0;
    for (int z = 0; z < kChunkSize; ++z)
    {
        for (int x = 0; x < kChunkSize; ++x)
        {
            int base = -1;
            for (int y = 0; y < BasicGenerator::kTerrainHeight; ++y)
            {
                if (at(x, y, z) == kBlocks.log && base < 0)
                {
                    base = y;
                }
            }
            if (base < 0)
            {
                continue;
            }
            ++trunks;
            // Grass under it, logs up to a clear top.
            CHECK(at(x, base - 1, z) == kBlocks.grass);
            int top = base;
            while (at(x, top + 1, z) == kBlocks.log)
            {
                ++top;
            }
            CHECK(at(x, top + 1, z) == kAir);
            const int height = top - base + 1;
            CHECK(height >= 4);
            CHECK(height <= 8);
            lowest = std::min(lowest, height);
            highest = std::max(highest, height);
        }
    }
    CHECK(trunks > 0);
    CHECK(lowest < highest);
}

TEST_CASE("trees are the same however a column is made", "[generator][trees]")
{
    const BasicGenerator generator({.seed = 99, .treeChance = 1.0}, kBlocks);
    for (const auto& chunk : column(generator))
    {
        Chunk single(chunk->position());
        generator.generate(single);
        CHECK(sameBlocks(*chunk, single));
    }
}

TEST_CASE("no trees without chance or without a log block",
          "[generator][trees]")
{
    const auto hasLog = [](const BasicGenerator& generator)
    {
        for (const auto& chunk : column(generator))
        {
            if (!chunk->isUniform())
            {
                for (int y = 0; y < kChunkSize; ++y)
                {
                    for (int z = 0; z < kChunkSize; ++z)
                    {
                        for (int x = 0; x < kChunkSize; ++x)
                        {
                            if (chunk->get(x, y, z) == kBlocks.log)
                            {
                                return true;
                            }
                        }
                    }
                }
            }
        }
        return false;
    };

    CHECK_FALSE(
        hasLog(BasicGenerator({.seed = 99, .treeChance = 0.0}, kBlocks)));
    BasicBlocks noLog = kBlocks;
    noLog.log = kAir;
    CHECK_FALSE(hasLog(BasicGenerator({.seed = 99, .treeChance = 1.0}, noLog)));
}

namespace
{

constexpr BasicBlocks kCoverBlocks{.stone = 1,
                                   .dirt = 2,
                                   .grass = 3,
                                   .sand = 4,
                                   .gravel = 5,
                                   .water = 6,
                                   .log = 7,
                                   .pebble = 8,
                                   .stick = 9,
                                   .tallGrass = 10};

// How many blocks of each kind there are in the column, and whether every prop
// stands on suitable ground.
struct CoverCount
{
    int pebbles = 0;
    int sticks = 0;
    int grass = 0;
    bool wellSupported = true;
};

CoverCount countCover(const BasicGenerator& generator)
{
    const auto chunks = column(generator);
    const auto at = [&chunks](int x, int y, int z)
    {
        return chunks.at(static_cast<std::size_t>(y / kChunkSize))
            ->get(x, y % kChunkSize, z);
    };
    CoverCount count;
    for (int z = 0; z < kChunkSize; ++z)
    {
        for (int x = 0; x < kChunkSize; ++x)
        {
            for (int y = 1; y < BasicGenerator::kTerrainHeight; ++y)
            {
                const BlockId block = at(x, y, z);
                const BlockId below = at(x, y - 1, z);
                if (block == kCoverBlocks.pebble)
                {
                    ++count.pebbles;
                    count.wellSupported =
                        count.wellSupported && (below == kCoverBlocks.grass ||
                                                below == kCoverBlocks.dirt ||
                                                below == kCoverBlocks.sand ||
                                                below == kCoverBlocks.gravel ||
                                                below == kCoverBlocks.stone);
                }
                else if (block == kCoverBlocks.stick)
                {
                    ++count.sticks;
                    count.wellSupported =
                        count.wellSupported && below == kCoverBlocks.grass;
                }
                else if (block == kCoverBlocks.tallGrass)
                {
                    ++count.grass;
                    count.wellSupported =
                        count.wellSupported && below == kCoverBlocks.grass;
                }
            }
        }
    }
    return count;
}

} // namespace

TEST_CASE("ground cover lies on the ground", "[generator][cover]")
{
    const BasicGenerator generator({.seed = 99,
                                    .treeChance = 1.0,
                                    .pebbleChance = 0.2,
                                    .stickChance = 1.0,
                                    .grassChance = 1.0},
                                   kCoverBlocks);
    const CoverCount count = countCover(generator);
    CHECK(count.pebbles > 0);
    CHECK(count.sticks > 0);
    CHECK(count.grass > 0);
    CHECK(count.wellSupported);
}

TEST_CASE("sticks only lie near trees", "[generator][cover]")
{
    const BasicGenerator noTrees({.seed = 99,
                                  .treeChance = 0.0,
                                  .pebbleChance = 0.2,
                                  .stickChance = 1.0,
                                  .grassChance = 1.0},
                                 kCoverBlocks);
    CHECK(countCover(noTrees).sticks == 0);
}

TEST_CASE("no ground cover without its block or its chance",
          "[generator][cover]")
{
    BasicBlocks none = kCoverBlocks;
    none.pebble = kAir;
    none.stick = kAir;
    none.tallGrass = kAir;
    const CoverCount missing = countCover(BasicGenerator({.seed = 99,
                                                          .pebbleChance = 1.0,
                                                          .stickChance = 1.0,
                                                          .grassChance = 1.0},
                                                         none));
    CHECK(missing.pebbles + missing.sticks + missing.grass == 0);

    const CoverCount zero = countCover(BasicGenerator({.seed = 99,
                                                       .pebbleChance = 0.0,
                                                       .stickChance = 0.0,
                                                       .grassChance = 0.0},
                                                      kCoverBlocks));
    CHECK(zero.pebbles + zero.sticks + zero.grass == 0);
}

TEST_CASE("ground cover is the same however a column is made",
          "[generator][cover]")
{
    const BasicGenerator generator({.seed = 99,
                                    .treeChance = 1.0,
                                    .pebbleChance = 0.2,
                                    .stickChance = 1.0,
                                    .grassChance = 1.0},
                                   kCoverBlocks);
    for (const auto& chunk : column(generator))
    {
        Chunk single(chunk->position());
        generator.generate(single);
        CHECK(sameBlocks(*chunk, single));
    }
}

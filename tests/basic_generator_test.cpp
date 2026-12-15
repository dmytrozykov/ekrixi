#include <memory>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "world/basic_generator.hpp"

using namespace ekrixi::world;

namespace
{

constexpr BasicBlocks kBlocks{
    .stone = 1, .dirt = 2, .grass = 3, .sand = 4, .gravel = 5, .water = 6};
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

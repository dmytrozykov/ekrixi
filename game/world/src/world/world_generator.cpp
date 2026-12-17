#include "world/world_generator.hpp"

#include <map>
#include <memory>
#include <vector>

namespace ekrixi::world
{

using namespace ekrixi::content;

void WorldGenerator::generateColumn(std::span<Chunk* const> column) const
{
    for (Chunk* chunk : column)
    {
        generate(*chunk);
    }
}

namespace
{

// The chunks of one column, generated as they are asked for.
class ColumnCache
{
public:
    ColumnCache(const WorldGenerator& generator, core::I32 x, core::I32 z)
        : m_generator(&generator), m_x(x), m_z(z)
    {
    }

    [[nodiscard]] BlockId block(int lx, core::I32 y, int lz)
    {
        const core::I32 cy = chunkCoord(y);
        auto found = m_chunks.find(cy);
        if (found == m_chunks.end())
        {
            auto chunk =
                std::make_unique<Chunk>(ChunkPos{.x = m_x, .y = cy, .z = m_z});
            m_generator->generate(*chunk);
            found = m_chunks.emplace(cy, std::move(chunk)).first;
        }
        return found->second->get(lx, localCoord(y), lz);
    }

private:
    const WorldGenerator* m_generator;
    core::I32 m_x;
    core::I32 m_z;
    std::map<core::I32, std::unique_ptr<Chunk>> m_chunks;
};

} // namespace

namespace
{

// The index of cell (i, j, k) of a tile.
std::size_t cellIndex(int i, int j, int k)
{
    const auto side = static_cast<std::size_t>(kChunkSize);
    return static_cast<std::size_t>(i) +
           (side * (static_cast<std::size_t>(k) +
                    (side * static_cast<std::size_t>(j))));
}

// The trunks that start in the blocks [bottom, top) of the block column (x, z)
// of a chunk column, at world column (wx, wz).
void findTrunks(ColumnCache& column, const BlockRegistry& registry, int x,
                int z, core::I32 wx, core::I32 wz, core::I32 bottom,
                core::I32 top, std::vector<TreeSpot>& trees)
{
    BlockId below = column.block(x, bottom - 1, z);
    for (core::I32 y = bottom; y < top; ++y)
    {
        const BlockId block = column.block(x, y, z);
        if (block != below && registry.crown(block))
        {
            int height = 1;
            while (column.block(x, y + height, z) == block)
            {
                ++height;
            }
            trees.push_back(
                {.x = wx, .y = y, .z = wz, .height = height, .trunk = block});
        }
        below = block;
    }
}

} // namespace

LodTileData WorldGenerator::generateLod(const LodTilePos& position,
                                        const BlockRegistry& registry) const
{
    const int size = 1 << position.level; // blocks per cell, chunks per tile
    const int cells = kChunkSize / size;  // cells of one chunk, per axis
    const core::I32 bottom = position.y * size * kChunkSize;
    const core::I32 top = bottom + (size * kChunkSize);

    std::vector<CellBlock> votes(kChunkVolume, CellBlock(registry));
    LodTileData data;
    // Every block column of the tile, one chunk column at a time.
    for (int chunk = 0; chunk < size * size; ++chunk)
    {
        const int cx = chunk % size;
        const int cz = chunk / size;
        const core::I32 chunkX = (position.x * size) + cx;
        const core::I32 chunkZ = (position.z * size) + cz;
        ColumnCache column(*this, chunkX, chunkZ);
        for (int n = 0; n < kChunkSize * kChunkSize; ++n)
        {
            const int x = n % kChunkSize;
            const int z = n / kChunkSize;
            for (core::I32 y = bottom; y < top; ++y)
            {
                votes
                    .at(cellIndex((cx * cells) + (x / size),
                                  (y - bottom) / size,
                                  (cz * cells) + (z / size)))
                    .add(column.block(x, y, z));
            }
            findTrunks(column, registry, x, z, (chunkX * kChunkSize) + x,
                       (chunkZ * kChunkSize) + z, bottom, top, data.trees);
        }
    }

    data.cells = makeLodCells(position, false, [&votes](int i, int j, int k)
                              { return votes.at(cellIndex(i, j, k)).block(); });
    data.cells.sealed.at(static_cast<std::size_t>(Face::NegY)) =
        position.y == 0;
    return data;
}

std::optional<TerrainProbe> WorldGenerator::probe(core::I32 /*x*/,
                                                  core::I32 /*z*/) const
{
    return std::nullopt;
}

} // namespace ekrixi::world

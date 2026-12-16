#include "world/flat_generator.hpp"

#include <algorithm>

namespace ekrixi::world
{

using namespace ekrixi::content;

FlatGenerator::FlatGenerator(const std::vector<FlatLayer>& layers)
    : m_below(layers.empty() ? kAir : layers.front().block)
{
    for (const FlatLayer& layer : layers)
    {
        m_column.insert(m_column.end(),
                        static_cast<std::size_t>(std::max(layer.thickness, 0)),
                        layer.block);
    }
}

BlockId FlatGenerator::blockAt(core::I32 y) const
{
    if (y < 0)
    {
        return m_below;
    }
    return static_cast<std::size_t>(y) < m_column.size()
               ? m_column.at(static_cast<std::size_t>(y))
               : kAir;
}

void FlatGenerator::generate(Chunk& chunk) const
{
    const core::I32 baseY = chunk.position().y * kChunkSize;

    // Most chunks lie wholly inside one layer (or in the air): keep those
    // uniform.
    const BlockId first = blockAt(baseY);
    bool uniform = true;
    for (int y = 1; y < kChunkSize && uniform; ++y)
    {
        uniform = blockAt(baseY + y) == first;
    }
    if (uniform)
    {
        chunk.fill(first);
        return;
    }

    for (int y = 0; y < kChunkSize; ++y)
    {
        const BlockId block = blockAt(baseY + y);
        if (block == kAir)
        {
            continue;
        }
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                chunk.set(x, y, z, block);
            }
        }
    }
}

LodTileData FlatGenerator::generateLod(const LodTilePos& position,
                                       const BlockRegistry& registry) const
{
    const int size = 1 << position.level;
    const core::I32 bottom = position.y * size * kChunkSize;

    // Every cell of a row is the same, the apron included.
    std::array<BlockId, std::size_t{kChunkSize} + 2> rows{};
    for (int j = -1; j <= kChunkSize; ++j)
    {
        CellBlock cell(registry);
        for (int y = 0; y < size; ++y)
        {
            cell.add(blockAt(bottom + (j * size) + y));
        }
        rows.at(static_cast<std::size_t>(j) + 1) = cell.block();
    }

    LodTileData data;
    data.cells =
        makeLodCells(position, true, [&rows](int /*i*/, int j, int /*k*/)
                     { return rows.at(static_cast<std::size_t>(j) + 1); });
    return data;
}

} // namespace ekrixi::world

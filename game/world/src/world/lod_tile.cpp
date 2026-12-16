#include "world/lod_tile.hpp"

#include <memory>

namespace ekrixi::world
{

using namespace ekrixi::content;

namespace
{

using Blocks = std::array<BlockId, kChunkVolume>;

std::size_t indexOf(const std::array<int, 3>& pos)
{
    return static_cast<std::size_t>(pos.at(0)) +
           (static_cast<std::size_t>(pos.at(2)) * kChunkSize) +
           (static_cast<std::size_t>(pos.at(1)) * kChunkSize * kChunkSize);
}

} // namespace

void CellBlock::add(BlockId id, int count)
{
    m_total += count;
    if (count <= 0 || id == kAir || m_registry->shape(id) != BlockShape::Cube)
    {
        return;
    }
    if (m_registry->isOpaque(id))
    {
        m_solid += count;
        m_solidBlock = id;
    }
    else
    {
        m_water += count;
        m_waterBlock = id;
    }
}

BlockId CellBlock::block() const
{
    if (m_solid * 2 >= m_total && m_solid > 0)
    {
        return m_solidBlock;
    }
    if (m_water * 2 >= m_total && m_water > 0)
    {
        return m_waterBlock;
    }
    return kAir;
}

ChunkSnapshot makeLodCells(const LodTilePos& position, bool apron,
                           const std::function<BlockId(int, int, int)>& cell)
{
    const ChunkPos at{.x = position.x, .y = position.y, .z = position.z};
    ChunkSnapshot snapshot{.chunk = Chunk(at), .neighbours = {}, .sealed = {}};
    auto blocks = std::make_unique<Blocks>();

    std::size_t next = 0;
    for (int y = 0; y < kChunkSize; ++y)
    {
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                blocks->at(next++) = cell(x, y, z);
            }
        }
    }
    snapshot.chunk.assign(*blocks);

    if (!apron)
    {
        return snapshot;
    }
    for (const Face face : kAllFaces)
    {
        const auto normal = static_cast<std::size_t>(axis(face));
        const int outside = isPositive(face) ? kChunkSize : -1;
        const int inside = isPositive(face) ? 0 : kChunkSize - 1;
        blocks->fill(kAir);
        for (int v = 0; v < kChunkSize; ++v)
        {
            for (int u = 0; u < kChunkSize; ++u)
            {
                std::array<int, 3> from{};
                from.at(normal) = outside;
                from.at((normal + 1) % 3) = u;
                from.at((normal + 2) % 3) = v;
                std::array<int, 3> to = from;
                to.at(normal) = inside;
                blocks->at(indexOf(to)) =
                    cell(from.at(0), from.at(1), from.at(2));
            }
        }
        Chunk neighbour(at);
        neighbour.assign(*blocks);
        snapshot.neighbours.at(static_cast<std::size_t>(face)) =
            std::move(neighbour);
    }
    return snapshot;
}

} // namespace ekrixi::world

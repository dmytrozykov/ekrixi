#include "world/chunk.hpp"

#include <algorithm>
#include <memory>

namespace ekrixi::world
{

void Chunk::ownBlocks()
{
    if (!m_blocks)
    {
        m_blocks = std::make_shared<Blocks>();
        m_blocks->fill(m_fill);
    }
    else if (m_shared)
    {
        m_blocks = std::make_shared<Blocks>(*m_blocks);
    }
    m_shared = false;
}

void Chunk::set(int x, int y, int z, BlockId id)
{
    const std::size_t i = index(x, y, z);
    const BlockId current = m_blocks ? m_blocks->at(i) : m_fill;
    if (current == id)
    {
        return;
    }

    ownBlocks();

    if (current == kAir)
    {
        ++m_solidCount;
    }
    else if (id == kAir)
    {
        --m_solidCount;
    }

    m_blocks->at(i) = id;
    m_dirty = true;
}

void Chunk::fill(BlockId id)
{
    m_blocks.reset();
    m_shared = false;
    m_fill = id;
    m_solidCount = id == kAir ? 0 : kChunkVolume;
    m_dirty = true;
}

void Chunk::assign(std::span<const BlockId, kChunkVolume> blocks)
{
    const BlockId first = blocks.front();
    if (std::ranges::all_of(blocks,
                            [first](BlockId id) { return id == first; }))
    {
        fill(first);
        return;
    }

    // Every block is replaced, so a snapshot's array is never worth copying.
    m_blocks = std::make_shared<Blocks>();
    m_shared = false;
    std::ranges::copy(blocks, m_blocks->begin());
    m_solidCount =
        kChunkVolume - static_cast<int>(std::ranges::count(blocks, kAir));
    m_dirty = true;
}

} // namespace ekrixi::world

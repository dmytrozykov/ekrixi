#include "world/chunk.hpp"

namespace ekrixi::world
{

void Chunk::set(int x, int y, int z, BlockId id)
{
    BlockId& slot = m_blocks.at(index(x, y, z));
    if (slot == id)
    {
        return;
    }

    if (slot == kAir)
    {
        ++m_solidCount;
    }
    else if (id == kAir)
    {
        --m_solidCount;
    }

    slot = id;
    m_dirty = true;
}

} // namespace ekrixi::world

#include "player/hotbar.hpp"

namespace ekrixi::player
{

void Hotbar::fill(const world::BlockRegistry& registry)
{
    m_slots = {};
    m_selected = 0;
    std::size_t next = 0;
    for (world::BlockId id = 1; id < registry.blockCount() && next < kSlots;
         ++id)
    {
        if (registry.isSolid(id))
        {
            m_slots.at(next++) = id;
        }
    }
}

void Hotbar::select(std::size_t slot)
{
    if (slot < kSlots)
    {
        m_selected = slot;
    }
}

void Hotbar::scroll(int notches)
{
    const auto count = static_cast<int>(kSlots);
    const int next =
        (((static_cast<int>(m_selected) + notches) % count) + count) % count;
    m_selected = static_cast<std::size_t>(next);
}

} // namespace ekrixi::player

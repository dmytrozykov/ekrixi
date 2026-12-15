#include "gameplay/inventory.hpp"

#include <algorithm>
#include <utility>

namespace ekrixi::gameplay
{

core::U32 Inventory::add(world::BlockId block, core::U32 count)
{
    if (block == world::kAir)
    {
        return count;
    }
    // Two passes: top up stacks first so a new slot is only used when needed.
    for (const bool wantEmpty : {false, true})
    {
        for (ItemStack& stack : m_slots)
        {
            if (count == 0)
            {
                return 0;
            }
            if (stack.empty() != wantEmpty ||
                (!wantEmpty && stack.block != block))
            {
                continue;
            }
            const auto room = static_cast<core::U32>(kMaxStack - stack.count);
            const core::U32 put = std::min(room, count);
            if (put == 0)
            {
                continue;
            }
            stack.block = block;
            stack.count = static_cast<core::U8>(stack.count + put);
            count -= put;
            ++m_version;
        }
    }
    return count;
}

bool Inventory::canAccept(world::BlockId block) const
{
    return block != world::kAir &&
           std::ranges::any_of(m_slots,
                               [block](const ItemStack& stack)
                               {
                                   return stack.empty() ||
                                          (stack.block == block &&
                                           stack.count < kMaxStack);
                               });
}

bool Inventory::takeOne(std::size_t slot)
{
    if (slot >= kSlots || m_slots.at(slot).empty())
    {
        return false;
    }
    ItemStack& stack = m_slots.at(slot);
    --stack.count;
    if (stack.empty())
    {
        stack = {};
    }
    ++m_version;
    return true;
}

void Inventory::move(std::size_t from, std::size_t to)
{
    if (from >= kSlots || to >= kSlots || from == to ||
        m_slots.at(from).empty())
    {
        return;
    }
    ItemStack& source = m_slots.at(from);
    ItemStack& target = m_slots.at(to);
    if (target.empty())
    {
        target = std::exchange(source, {});
    }
    else if (target.block == source.block)
    {
        const auto moved = static_cast<core::U8>(
            std::min<int>(kMaxStack - target.count, source.count));
        target.count = static_cast<core::U8>(target.count + moved);
        source.count = static_cast<core::U8>(source.count - moved);
        if (source.empty())
        {
            source = {};
        }
    }
    else
    {
        std::swap(source, target);
    }
    ++m_version;
}

ItemStack Inventory::slot(std::size_t index) const
{
    return index < kSlots ? m_slots.at(index) : ItemStack{};
}

void Inventory::select(std::size_t slot)
{
    if (slot < kHotbar)
    {
        m_selected = slot;
    }
}

void Inventory::scroll(int notches)
{
    const auto count = static_cast<int>(kHotbar);
    const int next =
        (((static_cast<int>(m_selected) + notches) % count) + count) % count;
    m_selected = static_cast<std::size_t>(next);
}

} // namespace ekrixi::gameplay

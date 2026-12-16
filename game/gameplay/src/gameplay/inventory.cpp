#include "gameplay/inventory.hpp"

#include <algorithm>
#include <utility>

namespace ekrixi::gameplay
{

core::U8 Inventory::limit(content::BlockId block) const
{
    return m_limit ? std::max<core::U8>(1, m_limit(block)) : kMaxStack;
}

core::U32 Inventory::add(content::BlockId block, core::U32 count)
{
    if (block == content::kAir)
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
            const auto room =
                static_cast<core::U32>(std::max(0, limit(block) - stack.count));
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

bool Inventory::canAccept(content::BlockId block) const
{
    return block != content::kAir &&
           std::ranges::any_of(m_slots,
                               [this, block](const ItemStack& stack)
                               {
                                   return stack.empty() ||
                                          (stack.block == block &&
                                           stack.count < limit(block));
                               });
}

core::U32 Inventory::count(content::BlockId block) const
{
    core::U32 total = 0;
    for (const ItemStack& stack : m_slots)
    {
        if (!stack.empty() && stack.block == block)
        {
            total += stack.count;
        }
    }
    return total;
}

bool Inventory::remove(content::BlockId block, core::U32 count)
{
    if (this->count(block) < count)
    {
        return false;
    }
    for (auto it = m_slots.rbegin(); it != m_slots.rend() && count > 0; ++it)
    {
        if (it->empty() || it->block != block)
        {
            continue;
        }
        const core::U32 taken = std::min<core::U32>(count, it->count);
        it->count = static_cast<core::U8>(it->count - taken);
        if (it->empty())
        {
            *it = {};
        }
        count -= taken;
    }
    ++m_version;
    return true;
}

void Inventory::clear()
{
    m_slots = {};
    m_selected = 0;
    ++m_version;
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
            std::max(0, std::min<int>(limit(target.block) - target.count,
                                      source.count)));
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

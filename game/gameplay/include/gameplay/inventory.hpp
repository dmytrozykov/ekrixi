#ifndef EKRIXI_GAMEPLAY_INVENTORY_HPP
#define EKRIXI_GAMEPLAY_INVENTORY_HPP

#include <array>
#include <cstddef>
#include <functional>
#include <utility>

#include "content/block.hpp"
#include "core/core.hpp"

namespace ekrixi::gameplay
{

struct ItemStack
{
    content::BlockId block = content::kAir;
    core::U8 count = 0;

    [[nodiscard]] bool empty() const { return count == 0; }
};

// What the player carries: slots 0..8 are the hotbar, one of them selected;
// the rest is the bag. Every slot holds one block type, up to kMaxStack.
class Inventory
{
public:
    // Most of a block one slot holds; kMaxStack for every block by default.
    using StackLimit = std::function<core::U8(content::BlockId)>;

    Inventory() = default;

    explicit Inventory(StackLimit limit) : m_limit(std::move(limit)) {}

    static constexpr std::size_t kHotbar = 9;
    static constexpr std::size_t kSlots = 36;
    static constexpr core::U8 kMaxStack = 64;

    // Puts `count` blocks in: first onto stacks of the same block, then into
    // empty slots, lowest slot first. Returns how many did not fit.
    core::U32 add(content::BlockId block, core::U32 count);

    // Whether at least one more of `block` fits.
    [[nodiscard]] bool canAccept(content::BlockId block) const;

    // How many of `block` are carried in all.
    [[nodiscard]] core::U32 count(content::BlockId block) const;

    // Takes `count` of `block` out, from the last slots first. Does nothing and
    // returns false if there are fewer than that.
    bool remove(content::BlockId block, core::U32 count);

    // Empties every slot; the stack limit stays.
    void clear();

    // Takes one block out of `slot`; false if it is empty or out of range.
    bool takeOne(std::size_t slot);

    // Drag and drop: an empty target takes the stack, the same block merges
    // up to the stack limit (the rest stays in `from`), another block swaps.
    void move(std::size_t from, std::size_t to);

    // Empty for an out-of-range slot.
    [[nodiscard]] ItemStack slot(std::size_t index) const;

    [[nodiscard]] std::size_t selected() const { return m_selected; }

    // Out-of-range slots are ignored. Only hotbar slots can be selected.
    void select(std::size_t slot);

    // Moves the selection by `notches`, wrapping around the hotbar.
    void scroll(int notches);

    [[nodiscard]] ItemStack current() const { return slot(m_selected); }

    // Changes whenever any slot does, so the UI knows when to redraw.
    [[nodiscard]] core::U32 version() const { return m_version; }

private:
    [[nodiscard]] core::U8 limit(content::BlockId block) const;

    StackLimit m_limit;
    std::array<ItemStack, kSlots> m_slots{};
    std::size_t m_selected = 0;
    core::U32 m_version = 0;
};

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_INVENTORY_HPP

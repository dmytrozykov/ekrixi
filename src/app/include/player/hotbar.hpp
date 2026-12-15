#ifndef EKRIXI_PLAYER_HOTBAR_HPP
#define EKRIXI_PLAYER_HOTBAR_HPP

#include <array>
#include <cstddef>

#include "world/block.hpp"
#include "world/block_registry.hpp"

namespace ekrixi::player
{

// The row of blocks the player can place, one of them selected.
class Hotbar
{
public:
    static constexpr std::size_t kSlots = 9;

    // Puts every solid block of `registry` (so not water), in id order, into
    // the slots; slots left over are empty. Selects the first slot.
    void fill(const world::BlockRegistry& registry);

    [[nodiscard]] std::size_t selected() const { return m_selected; }

    // Out-of-range slots are ignored.
    void select(std::size_t slot);

    // Moves the selection by `notches`, wrapping around.
    void scroll(int notches);

    // kAir for an empty slot.
    [[nodiscard]] world::BlockId slot(std::size_t index) const
    {
        return m_slots.at(index);
    }

    [[nodiscard]] world::BlockId current() const { return slot(m_selected); }

private:
    std::array<world::BlockId, kSlots> m_slots{};
    std::size_t m_selected = 0;
};

} // namespace ekrixi::player

#endif // EKRIXI_PLAYER_HOTBAR_HPP

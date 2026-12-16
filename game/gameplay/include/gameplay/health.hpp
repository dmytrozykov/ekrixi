#ifndef EKRIXI_GAMEPLAY_HEALTH_HPP
#define EKRIXI_GAMEPLAY_HEALTH_HPP

#include "core/core.hpp"

namespace ekrixi::gameplay
{

// The player's hit points: full at the start, 0 means dead.
class Health
{
public:
    static constexpr int kMax = 20;

    [[nodiscard]] int current() const { return m_current; }

    [[nodiscard]] core::F32 fraction() const
    {
        return static_cast<core::F32>(m_current) / static_cast<core::F32>(kMax);
    }

    [[nodiscard]] bool dead() const { return m_current <= 0; }

    // Takes `amount` points off, down to 0. Zero or less does nothing.
    void damage(int amount);

    // Back to full.
    void reset();

    // Changes whenever the health does, so the HUD can tell when to redraw.
    [[nodiscard]] core::U32 version() const { return m_version; }

private:
    int m_current = kMax;
    core::U32 m_version = 0;
};

// Points of damage for a fall of `blocks`: the first 3 blocks are free, each
// further block (or part of one) costs a point.
int fallDamage(core::F64 blocks);

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_HEALTH_HPP

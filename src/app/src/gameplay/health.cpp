#include "gameplay/health.hpp"

#include <algorithm>
#include <cmath>

namespace ekrixi::gameplay
{

void Health::damage(int amount)
{
    const int next = std::max(0, m_current - std::max(0, amount));
    if (next != m_current)
    {
        m_current = next;
        ++m_version;
    }
}

void Health::reset()
{
    if (m_current != kMax)
    {
        m_current = kMax;
        ++m_version;
    }
}

int fallDamage(core::F64 blocks)
{
    constexpr core::F64 kFreeFall = 3.0;
    return std::max(0, static_cast<int>(std::ceil(blocks - kFreeFall)));
}

} // namespace ekrixi::gameplay

#include "gameplay/break_progress.hpp"

#include <algorithm>

namespace ekrixi::gameplay
{

bool BreakProgress::update(core::F32 dt, const std::optional<Cell>& target,
                           bool holding, core::F32 seconds)
{
    if (!holding || !target)
    {
        reset();
        return false;
    }
    if (m_cell != target)
    {
        m_cell = target;
        m_seconds = 0.0F;
    }
    m_duration = std::max(seconds, 1e-3F);
    m_seconds += dt;
    if (m_seconds >= m_duration)
    {
        reset();
        return true;
    }
    return false;
}

int BreakProgress::stage() const
{
    const int stage = static_cast<int>(fraction() * kCrackStages);
    return std::clamp(stage, 0, kCrackStages - 1);
}

void BreakProgress::reset()
{
    m_cell.reset();
    m_seconds = 0.0F;
    m_duration = kBreakSeconds;
}

} // namespace ekrixi::gameplay

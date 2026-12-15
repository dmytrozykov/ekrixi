#ifndef EKRIXI_GAMEPLAY_BREAK_PROGRESS_HPP
#define EKRIXI_GAMEPLAY_BREAK_PROGRESS_HPP

#include <compare>
#include <optional>

#include "core/core.hpp"

namespace ekrixi::gameplay
{

// How long holding the button takes to break any block, in seconds. Every
// block is the same for now; per-block hardness and tools would replace this.
constexpr core::F32 kBreakSeconds = 1.0F;

// Number of crack pictures drawn on the block being broken.
constexpr int kCrackStages = 10;

struct Cell
{
    core::I32 x = 0;
    core::I32 y = 0;
    core::I32 z = 0;

    friend bool operator==(const Cell&, const Cell&) = default;
};

// How far the block under the crosshair is broken. Progress builds while the
// button is held on one block, and starts over when the button is released or
// the crosshair moves to another block.
class BreakProgress
{
public:
    // Call once per frame. `target` is the block looked at, if any, and
    // `seconds` how long holding the button takes to break it. Returns true in
    // the frame the block breaks; progress is cleared then.
    bool update(core::F32 dt, const std::optional<Cell>& target, bool holding,
                core::F32 seconds = kBreakSeconds);

    // 0 (untouched) up to just below 1.
    [[nodiscard]] core::F32 fraction() const { return m_seconds / m_duration; }

    // The block being broken, or nothing when no progress is made.
    [[nodiscard]] const std::optional<Cell>& cell() const { return m_cell; }

    // Crack picture to show, 0..kCrackStages-1.
    [[nodiscard]] int stage() const;

    void reset();

private:
    std::optional<Cell> m_cell;
    core::F32 m_seconds = 0.0F;
    core::F32 m_duration = kBreakSeconds;
};

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_BREAK_PROGRESS_HPP

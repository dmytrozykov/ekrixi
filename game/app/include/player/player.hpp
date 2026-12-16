#ifndef EKRIXI_PLAYER_PLAYER_HPP
#define EKRIXI_PLAYER_PLAYER_HPP

#include <array>
#include <functional>

#include "controls/walk_controller.hpp"
#include "core/core.hpp"

namespace ekrixi::player
{

// True when the block at these world block coordinates stops the player.
using SolidQuery = std::function<bool(core::I32, core::I32, core::I32)>;

// Minecraft's numbers, converted from per-tick (20 ticks per second) to per
// second. One block is one meter.
struct PlayerConfig
{
    core::F64 width = 0.6;
    core::F64 height = 1.8;
    core::F64 eyeHeight = 1.62;
    core::F64 walkSpeed = 4.317;    // blocks per second
    core::F64 jumpSpeed = 8.94;     // rises ~1.25 blocks
    core::F64 jumpCooldown = 0.5;   // seconds between jumps while Space is held
    core::F64 gravity = 32.0;       // blocks per second squared
    core::F64 terminalSpeed = 78.4; // fastest fall, blocks per second
    core::F64 groundAccel = 60.0;   // reaches walk speed in ~0.07 s
    core::F64 airAccel = 8.0;       // little control in the air
    core::F64 airDrag = 1.9;        // 1/s; momentum fades slowly in the air
    core::F64 maxStep = 1.0 / 120.0; // longest physics step, seconds
};

// The player's body: an axis-aligned box that walks, jumps and falls through
// the voxel grid. It knows nothing about the world beyond a SolidQuery, so it
// can be driven without one.
class Player
{
public:
    explicit Player(PlayerConfig config = {}) : m_config(config) {}

    // `feet` is the middle of the bottom face. Stops all movement.
    void setPosition(const std::array<core::F64, 3>& feet);

    [[nodiscard]] const std::array<core::F64, 3>& position() const
    {
        return m_pos;
    }

    [[nodiscard]] core::F64 eyeHeight() const { return m_config.eyeHeight; }

    [[nodiscard]] bool onGround() const { return m_onGround; }

    // How many blocks the player dropped in the landings since the last call
    // (from the highest point to the ground), then forgets them. A jump's own
    // height counts too: about 1.25 blocks.
    [[nodiscard]] core::F64 takeLanding();

    // Whether the body overlaps the unit cube of block (x, y, z).
    [[nodiscard]] bool intersectsCell(core::I32 x, core::I32 y,
                                      core::I32 z) const;

    [[nodiscard]] const std::array<core::F64, 3>& velocity() const
    {
        return m_vel;
    }

    // Advances the body by `dt` seconds in as many small steps as it takes to
    // keep the result independent of the frame rate. `yaw` is the way the
    // player faces (radians, 0 looks down +Z, positive turns toward +X).
    void update(core::F32 dt, const controls::WalkMotion& motion, core::F32 yaw,
                const SolidQuery& isSolid);

private:
    void step(core::F64 dt, const controls::WalkMotion& motion, core::F64 yaw,
              const SolidQuery& isSolid);

    // Moves along axis 0 (X), 1 (Y) or 2 (Z), stopping at the first solid
    // block. Returns true if something was in the way.
    bool moveAxis(int axis, core::F64 delta, const SolidQuery& isSolid);

    // Whether any solid block is in the slab of blocks at `cell` along `axis`
    // that the box overlaps on the other two axes.
    [[nodiscard]] bool slabHasSolid(int axis, core::I32 cell,
                                    const SolidQuery& isSolid) const;

    // Where the box's far (positive) or near face lies on `axis`, relative to
    // the feet position.
    [[nodiscard]] core::F64 offset(int axis, bool positive) const;

    PlayerConfig m_config;
    std::array<core::F64, 3> m_pos{};
    std::array<core::F64, 3> m_vel{};
    core::F64 m_jumpTimer = 0.0;
    core::F64 m_fallPeak = 0.0; // highest feet height since last on the ground
    core::F64 m_landedFall = 0.0; // blocks fallen in landings not yet taken
    bool m_onGround = false;
};

} // namespace ekrixi::player

#endif // EKRIXI_PLAYER_PLAYER_HPP

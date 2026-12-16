#ifndef EKRIXI_GAMEPLAY_CAMERA_BOB_HPP
#define EKRIXI_GAMEPLAY_CAMERA_BOB_HPP

#include "core/core.hpp"

namespace ekrixi::gameplay
{

// The sway of the eyes while walking: up and down twice, and side to side
// once, per two strides. It builds up when the player starts walking and
// fades out when they stop or leave the ground. Purely visual: aim and
// collision use the real eye position.
class CameraBob
{
public:
    // Blocks to move the eyes from their real position.
    struct Offset
    {
        core::F32 up = 0.0F;
        core::F32 right = 0.0F;
    };

    // `speed` is the walking speed over the ground in blocks per second;
    // `grounded` is whether the player stands on something.
    Offset update(core::F32 dt, core::F32 speed, bool grounded);

private:
    core::F32 m_phase = 0.0F;    // radians along the stride
    core::F32 m_strength = 0.0F; // 0 (still) to 1 (full sway)
};

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_CAMERA_BOB_HPP

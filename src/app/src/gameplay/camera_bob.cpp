#include "gameplay/camera_bob.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ekrixi::gameplay
{

namespace
{
constexpr core::F32 kMinSpeed = 0.5F;        // slower than this is standing
constexpr core::F32 kRadiansPerBlock = 2.2F; // stride length
constexpr core::F32 kEaseRate = 10.0F; // 1/s; how fast the sway fades in/out
constexpr core::F32 kUp = 0.035F;      // blocks
constexpr core::F32 kRight = 0.025F;   // blocks
} // namespace

CameraBob::Offset CameraBob::update(core::F32 dt, core::F32 speed,
                                    bool grounded)
{
    const bool walking = grounded && speed > kMinSpeed;
    if (walking)
    {
        m_phase += speed * dt * kRadiansPerBlock;
        m_phase = std::fmod(m_phase, 2.0F * std::numbers::pi_v<core::F32>);
    }
    const core::F32 target = walking ? 1.0F : 0.0F;
    m_strength += (target - m_strength) * std::min(1.0F, dt * kEaseRate);
    return {.up = std::sin(m_phase * 2.0F) * kUp * m_strength,
            .right = std::sin(m_phase) * kRight * m_strength};
}

} // namespace ekrixi::gameplay

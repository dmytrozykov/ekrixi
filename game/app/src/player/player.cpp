#include "player/player.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ekrixi::player
{

namespace
{

using core::F32;
using core::F64;
using core::I32;

// Distance the box keeps from a block it ran into, so rounding can never
// leave it overlapping that block.
constexpr F64 kSkin = 1e-3;
// Tolerance when deciding which blocks lie ahead of the box's leading face.
constexpr F64 kEps = 1e-6;

I32 floorToInt(F64 value)
{
    return static_cast<I32>(std::floor(value));
}

I32 ceilToInt(F64 value)
{
    return static_cast<I32>(std::ceil(value));
}

} // namespace

bool Player::intersectsCell(I32 x, I32 y, I32 z) const
{
    const std::array<I32, 3> cell = {x, y, z};
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto i = static_cast<std::size_t>(axis);
        const F64 lo = m_pos.at(i) + offset(axis, false);
        const F64 hi = m_pos.at(i) + offset(axis, true);
        if (hi <= static_cast<F64>(cell.at(i)) ||
            lo >= static_cast<F64>(cell.at(i)) + 1.0)
        {
            return false;
        }
    }
    return true;
}

void Player::setPosition(const std::array<F64, 3>& feet)
{
    m_pos = feet;
    m_vel = {};
    m_jumpTimer = 0.0;
    m_onGround = false;
    m_fallPeak = feet[1];
    m_landedFall = 0.0;
}

F64 Player::takeLanding()
{
    return std::exchange(m_landedFall, 0.0);
}

void Player::update(F32 dt, const controls::WalkMotion& motion, F32 yaw,
                    const SolidQuery& isSolid)
{
    const F64 total = dt;
    const int steps = std::max(1, ceilToInt(total / m_config.maxStep));
    const F64 stepTime = total / steps;
    for (int i = 0; i < steps; ++i)
    {
        step(stepTime, motion, static_cast<F64>(yaw), isSolid);
    }
}

void Player::step(F64 dt, const controls::WalkMotion& motion, F64 yaw,
                  const SolidQuery& isSolid)
{
    if (m_onGround)
    {
        m_fallPeak = m_pos.at(1);
    }
    const bool wasOnGround = m_onGround;

    // Horizontal: head for the wanted velocity.
    const F64 forwardX = std::sin(yaw);
    const F64 forwardZ = std::cos(yaw);
    const F64 rightX = std::cos(yaw);
    const F64 rightZ = -std::sin(yaw);
    F64 wishX = (forwardX * motion.forward) + (rightX * motion.right);
    F64 wishZ = (forwardZ * motion.forward) + (rightZ * motion.right);
    const F64 wishLength = std::hypot(wishX, wishZ);
    const bool hasWish = wishLength > 1e-4;
    if (hasWish)
    {
        wishX = wishX / wishLength * m_config.walkSpeed;
        wishZ = wishZ / wishLength * m_config.walkSpeed;
    }
    else
    {
        wishX = 0.0;
        wishZ = 0.0;
    }

    if (m_onGround || hasWish)
    {
        const F64 accel = m_onGround ? m_config.groundAccel : m_config.airAccel;
        const F64 diffX = wishX - m_vel.at(0);
        const F64 diffZ = wishZ - m_vel.at(2);
        const F64 diff = std::hypot(diffX, diffZ);
        const F64 most = accel * dt;
        if (diff <= most)
        {
            m_vel.at(0) = wishX;
            m_vel.at(2) = wishZ;
        }
        else
        {
            m_vel.at(0) += diffX / diff * most;
            m_vel.at(2) += diffZ / diff * most;
        }
    }
    else
    {
        // In the air with nothing held: keep the momentum, let it fade.
        const F64 keep = std::exp(-m_config.airDrag * dt);
        m_vel.at(0) *= keep;
        m_vel.at(2) *= keep;
    }

    // Vertical.
    m_jumpTimer = std::max(0.0, m_jumpTimer - dt);
    if (!motion.jump)
    {
        m_jumpTimer = 0.0; // tapping jumps right on landing
    }
    else if (m_onGround && m_jumpTimer <= 0.0)
    {
        m_vel.at(1) = m_config.jumpSpeed;
        m_jumpTimer = m_config.jumpCooldown;
        m_onGround = false;
    }
    const F64 oldVy = m_vel.at(1);
    m_vel.at(1) =
        std::max(oldVy - (m_config.gravity * dt), -m_config.terminalSpeed);
    // Average of the speeds before and after: exact for constant gravity.
    const F64 dy = (oldVy + m_vel.at(1)) * 0.5 * dt;

    // Same order as Minecraft: Y, then X, then Z.
    const bool blockedY = moveAxis(1, dy, isSolid);
    m_onGround = blockedY && dy < 0.0;
    if (!m_onGround)
    {
        m_fallPeak = std::max(m_fallPeak, m_pos.at(1));
    }
    else if (!wasOnGround)
    {
        m_landedFall += m_fallPeak - m_pos.at(1);
    }
    if (blockedY)
    {
        m_vel.at(1) = 0.0;
    }
    if (moveAxis(0, m_vel.at(0) * dt, isSolid))
    {
        m_vel.at(0) = 0.0;
    }
    if (moveAxis(2, m_vel.at(2) * dt, isSolid))
    {
        m_vel.at(2) = 0.0;
    }
}

F64 Player::offset(int axis, bool positive) const
{
    if (axis == 1)
    {
        return positive ? m_config.height : 0.0;
    }
    return positive ? m_config.width / 2 : -m_config.width / 2;
}

bool Player::moveAxis(int axis, F64 delta, const SolidQuery& isSolid)
{
    if (delta == 0.0)
    {
        return false;
    }

    const auto a = static_cast<std::size_t>(axis);
    const bool positive = delta > 0.0;
    const F64 leading = m_pos.at(a) + offset(axis, positive);
    const F64 target = leading + delta;

    // Blocks whose near face the box would reach, nearest first. A block the
    // leading face is already inside (it started embedded) is not in the way.
    // Reaching within the skin of a block counts as reaching it, so a body
    // resting on the ground keeps reporting contact however small the step.
    const I32 first =
        positive ? ceilToInt(leading - kEps) : floorToInt(leading + kEps) - 1;
    const I32 last =
        positive ? ceilToInt(target + kSkin) - 1 : floorToInt(target - kSkin);
    const I32 stepDir = positive ? 1 : -1;

    for (I32 cell = first; positive ? cell <= last : cell >= last;
         cell += stepDir)
    {
        if (slabHasSolid(axis, cell, isSolid))
        {
            m_pos.at(a) =
                positive
                    ? static_cast<F64>(cell) - offset(axis, true) - kSkin
                    : static_cast<F64>(cell + 1) - offset(axis, false) + kSkin;
            return true;
        }
    }

    m_pos.at(a) += delta;
    return false;
}

bool Player::slabHasSolid(int axis, I32 cell, const SolidQuery& isSolid) const
{
    // The blocks the box overlaps across the other two axes.
    const int axisB = (axis + 1) % 3;
    const int axisC = (axis + 2) % 3;
    const auto b = static_cast<std::size_t>(axisB);
    const auto c = static_cast<std::size_t>(axisC);
    const I32 b0 = floorToInt(m_pos.at(b) + offset(axisB, false));
    const I32 b1 = ceilToInt(m_pos.at(b) + offset(axisB, true)) - 1;
    const I32 c0 = floorToInt(m_pos.at(c) + offset(axisC, false));
    const I32 c1 = ceilToInt(m_pos.at(c) + offset(axisC, true)) - 1;

    for (I32 u = b0; u <= b1; ++u)
    {
        for (I32 v = c0; v <= c1; ++v)
        {
            std::array<I32, 3> at{};
            at.at(static_cast<std::size_t>(axis)) = cell;
            at.at(b) = u;
            at.at(c) = v;
            if (isSolid(at[0], at[1], at[2]))
            {
                return true;
            }
        }
    }
    return false;
}

} // namespace ekrixi::player

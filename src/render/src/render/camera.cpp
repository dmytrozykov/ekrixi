#include "render/camera.hpp"

namespace ekrixi::render
{

namespace
{

using core::F32;

constexpr F32 kMaxPitch = bx::kPi * 0.5F * (89.0F / 90.0F); // 89 degrees
constexpr F32 kTwoPi = bx::kPi * 2.0F;

// Keeps yaw in [-pi, pi] so it doesn't lose precision after many turns.
F32 wrapAngle(F32 angle)
{
    while (angle > bx::kPi)
    {
        angle -= kTwoPi;
    }
    while (angle < -bx::kPi)
    {
        angle += kTwoPi;
    }
    return angle;
}

} // namespace

void Camera::rotate(F32 deltaYaw, F32 deltaPitch)
{
    m_yaw = wrapAngle(m_yaw + deltaYaw);
    m_pitch = bx::clamp(m_pitch + deltaPitch, -kMaxPitch, kMaxPitch);
}

void Camera::translate(const bx::Vec3& worldDelta)
{
    m_position = bx::add(m_position, worldDelta);
}

void Camera::setPosition(const bx::Vec3& position)
{
    m_position = position;
}

void Camera::setFovY(F32 degrees)
{
    m_fovY = degrees;
}

void Camera::setClipPlanes(F32 nearPlane, F32 farPlane)
{
    m_near = nearPlane;
    m_far = farPlane;
}

const bx::Vec3& Camera::position() const
{
    return m_position;
}

F32 Camera::yaw() const
{
    return m_yaw;
}

F32 Camera::pitch() const
{
    return m_pitch;
}

bx::Vec3 Camera::forward() const
{
    const F32 cosPitch = bx::cos(m_pitch);
    return {cosPitch * bx::sin(m_yaw), bx::sin(m_pitch),
            cosPitch * bx::cos(m_yaw)};
}

bx::Vec3 Camera::right() const
{
    // Same as normalize(cross(up, forward)), without the pitch terms.
    return {bx::cos(m_yaw), 0.0F, -bx::sin(m_yaw)};
}

void Camera::viewMatrix(F32* out) const
{
    bx::mtxLookAt(out, m_position, bx::add(m_position, forward()));
}

void Camera::projMatrix(F32* out, F32 aspect, bool homogeneousDepth) const
{
    bx::mtxProj(out, m_fovY, aspect, m_near, m_far, homogeneousDepth);
}

} // namespace ekrixi::render

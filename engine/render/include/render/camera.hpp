#ifndef EKRIXI_RENDER_CAMERA_HPP
#define EKRIXI_RENDER_CAMERA_HPP

#include <bx/math.h>

#include "core/core.hpp"

namespace ekrixi::render
{

// A first-person camera: position plus yaw/pitch, and a perspective
// projection. Pure math, no SDL or bgfx calls, so it is easy to drive from any
// controller. Uses bx's left-handed, Y-up convention: yaw 0 / pitch 0 looks
// down +Z, positive yaw turns toward +X, positive pitch looks up.
class Camera
{
public:
    // Matches the view the app used before the camera existed.
    Camera() = default;

    // Radians. Pitch is clamped so the view can never flip over the poles.
    void rotate(core::F32 deltaYaw, core::F32 deltaPitch);

    // Moves by a world-space offset.
    void translate(const bx::Vec3& worldDelta);

    void setPosition(const bx::Vec3& position);
    void setFovY(core::F32 degrees);
    void setClipPlanes(core::F32 nearPlane, core::F32 farPlane);

    [[nodiscard]] const bx::Vec3& position() const;
    [[nodiscard]] core::F32 yaw() const;
    [[nodiscard]] core::F32 pitch() const;

    [[nodiscard]] core::F32 fovY() const { return m_fovY; } // degrees

    [[nodiscard]] core::F32 nearPlane() const { return m_near; }

    [[nodiscard]] core::F32 farPlane() const { return m_far; }

    // Unit vectors in world space. right() is always horizontal.
    [[nodiscard]] bx::Vec3 forward() const;
    [[nodiscard]] bx::Vec3 right() const;

    // Write a 4x4 matrix (16 floats) in bgfx's column layout.
    void viewMatrix(core::F32* out) const;
    void projMatrix(core::F32* out, core::F32 aspect,
                    bool homogeneousDepth) const;

private:
    bx::Vec3 m_position{0.0F, 0.0F, -4.0F};
    core::F32 m_yaw = 0.0F;
    core::F32 m_pitch = 0.0F;
    core::F32 m_fovY = 60.0F;
    core::F32 m_near = 0.1F;
    core::F32 m_far = 100.0F;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_CAMERA_HPP

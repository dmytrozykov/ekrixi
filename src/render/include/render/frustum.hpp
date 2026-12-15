#ifndef EKRIXI_RENDER_FRUSTUM_HPP
#define EKRIXI_RENDER_FRUSTUM_HPP

#include <array>

#include <bx/math.h>

#include "core/core.hpp"

namespace ekrixi::render
{

class Camera;

// The camera's view volume as six inward-facing planes. Pure math.
class Frustum
{
public:
    // Includes everything until built from a camera.
    Frustum() = default;

    [[nodiscard]] static Frustum fromCamera(const Camera& camera,
                                            core::F32 aspect);

    // True unless the box [min, max], grown by `margin` on every side, lies
    // fully outside one plane. Conservative: may accept boxes near corners
    // that are really outside.
    [[nodiscard]] bool intersectsBox(const bx::Vec3& min, const bx::Vec3& max,
                                     core::F32 margin = 0.0F) const;

private:
    struct Plane
    {
        bx::Vec3 normal{0.0F, 0.0F, 0.0F}; // points into the volume
        core::F32 d = 0.0F;                // normal . p + d >= 0 is inside
    };

    std::array<Plane, 6> m_planes{};
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_FRUSTUM_HPP

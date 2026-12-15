#include "render/frustum.hpp"

#include "render/camera.hpp"

namespace ekrixi::render
{

using core::F32;

Frustum Frustum::fromCamera(const Camera& camera, F32 aspect)
{
    const bx::Vec3 pos = camera.position();
    const bx::Vec3 f = camera.forward();
    const bx::Vec3 r = camera.right();
    const bx::Vec3 u = bx::cross(f, r); // left-handed: up = forward x right

    const F32 tanY = bx::tan(bx::toRad(camera.fovY()) * 0.5F);
    const F32 tanX = tanY * aspect;

    Frustum result;
    const auto set = [&](std::size_t i, const bx::Vec3& n, F32 offset)
    {
        const F32 len = bx::length(n);
        const bx::Vec3 unit = bx::mul(n, 1.0F / len);
        result.m_planes.at(i) = {.normal = unit,
                                 .d = -bx::dot(unit, pos) - (offset / len)};
    };
    set(0, bx::add(bx::mul(f, tanX), r), 0.0F);                // left
    set(1, bx::sub(bx::mul(f, tanX), r), 0.0F);                // right
    set(2, bx::add(bx::mul(f, tanY), u), 0.0F);                // bottom
    set(3, bx::sub(bx::mul(f, tanY), u), 0.0F);                // top
    set(4, f, camera.nearPlane());                             // near
    set(5, bx::neg(f), -camera.farPlane());                    // far
    return result;
}

bool Frustum::intersectsBox(const bx::Vec3& min, const bx::Vec3& max,
                            F32 margin) const
{
    for (const Plane& plane : m_planes)
    {
        // The corner furthest along the normal is the last to leave.
        const bx::Vec3 p{
            plane.normal.x >= 0.0F ? max.x : min.x,
            plane.normal.y >= 0.0F ? max.y : min.y,
            plane.normal.z >= 0.0F ? max.z : min.z,
        };
        if (bx::dot(plane.normal, p) + plane.d + margin < 0.0F)
        {
            return false;
        }
    }
    return true;
}

} // namespace ekrixi::render

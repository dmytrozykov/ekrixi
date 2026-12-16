#include <catch2/catch_test_macros.hpp>

#include "render/camera.hpp"
#include "render/frustum.hpp"

using ekrixi::render::Camera;
using ekrixi::render::Frustum;

namespace
{

bool sees(const Frustum& frustum, float x, float z, float margin = 0.0F)
{
    return frustum.intersectsBox({x - 1.0F, -1.0F, z - 1.0F},
                                 {x + 1.0F, 1.0F, z + 1.0F}, margin);
}

} // namespace

TEST_CASE("a default frustum includes everything", "[frustum]")
{
    CHECK(sees(Frustum{}, 1000.0F, -1000.0F));
}

TEST_CASE("boxes outside the camera view are rejected", "[frustum]")
{
    // At (0, 0, -4), looking down +Z, far plane 100.
    const Frustum frustum = Frustum::fromCamera(Camera{}, 1.0F);

    CHECK(sees(frustum, 0.0F, 10.0F));
    CHECK_FALSE(sees(frustum, 0.0F, -20.0F));
    CHECK_FALSE(sees(frustum, 0.0F, 200.0F));
    CHECK_FALSE(sees(frustum, 30.0F, 10.0F));
    CHECK(sees(frustum, 30.0F, 10.0F, 30.0F));
}

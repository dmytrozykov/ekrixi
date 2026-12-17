#include <cstddef>
#include <vector>

#include <bx/math.h>
#include <catch2/catch_test_macros.hpp>

#include "render/camera.hpp"
#include "render/depth_pyramid.hpp"

using ekrixi::render::Camera;
using ekrixi::render::DepthConvention;
using ekrixi::render::DepthPyramid;
using ekrixi::render::Mat4;

namespace
{

// A camera at the origin looking down +Z, with a square view.
Mat4 viewProj(bool homogeneousDepth)
{
    Camera camera;
    camera.setPosition({0.0F, 0.0F, 0.0F});
    Mat4 view;
    Mat4 proj;
    camera.viewMatrix(view.m.data());
    camera.projMatrix(proj.m.data(), 1.0F, homogeneousDepth);
    Mat4 result;
    bx::mtxMul(result.m.data(), view.m.data(), proj.m.data());
    return result;
}

// The window depth of the plane at distance `z`.
float depthAt(float z, bool homogeneousDepth)
{
    const Mat4 m = viewProj(homogeneousDepth);
    const float ndc = ((z * m.m[10]) + m.m[14]) / ((z * m.m[11]) + m.m[15]);
    return homogeneousDepth ? (ndc * 0.5F) + 0.5F : ndc;
}

struct Image
{
    std::size_t width = 64;
    std::size_t height = 64;
    std::size_t stride = 64;
    std::vector<float> depth;

    // A wall across the whole view at distance `z`; the padding past `width`
    // is empty sky.
    Image(float z, DepthConvention convention, std::size_t w = 64,
          std::size_t h = 64, std::size_t s = 64)
        : width(w), height(h), stride(s), depth(s * h, 1.0F)
    {
        for (std::size_t y = 0; y < h; ++y)
        {
            for (std::size_t x = 0; x < w; ++x)
            {
                depth[(y * s) + x] = depthAt(z, convention.homogeneousDepth);
            }
        }
    }

    void hole(std::size_t x, std::size_t y) { depth[(y * stride) + x] = 1.0F; }

    [[nodiscard]] DepthPyramid pyramid(DepthConvention convention) const
    {
        DepthPyramid result;
        result.build(depth, static_cast<ekrixi::core::U32>(width),
                     static_cast<ekrixi::core::U32>(height),
                     static_cast<ekrixi::core::U32>(stride),
                     viewProj(convention.homogeneousDepth), convention);
        return result;
    }
};

// A cube of side 2 centred at (x, y, z).
bool hidden(const DepthPyramid& pyramid, float x, float y, float z)
{
    return pyramid.occluded({x - 1.0F, y - 1.0F, z - 1.0F},
                            {x + 1.0F, y + 1.0F, z + 1.0F});
}

} // namespace

TEST_CASE("an empty pyramid hides nothing", "[depth_pyramid]")
{
    CHECK(DepthPyramid{}.empty());
    CHECK_FALSE(hidden(DepthPyramid{}, 0.0F, 0.0F, 50.0F));

    DepthPyramid pyramid = Image(10.0F, {}).pyramid({});
    pyramid.clear();
    CHECK_FALSE(hidden(pyramid, 0.0F, 0.0F, 50.0F));
}

TEST_CASE("a wall hides what is behind it only", "[depth_pyramid]")
{
    for (const bool homogeneous : {false, true})
    {
        const DepthConvention convention{.homogeneousDepth = homogeneous};
        const DepthPyramid pyramid =
            Image(10.0F, convention).pyramid(convention);

        CHECK(hidden(pyramid, 0.0F, 0.0F, 20.0F));
        CHECK(hidden(pyramid, 5.0F, -5.0F, 40.0F));
        CHECK_FALSE(hidden(pyramid, 0.0F, 0.0F, 5.0F));
        // Its front face is the wall itself.
        CHECK_FALSE(hidden(pyramid, 0.0F, 0.0F, 11.0F));
    }
}

TEST_CASE("a box that can't be compared is never hidden", "[depth_pyramid]")
{
    const DepthPyramid pyramid = Image(2.0F, {}).pyramid({});

    // Around the camera, then across the near plane.
    CHECK_FALSE(hidden(pyramid, 0.0F, 0.0F, 0.0F));
    CHECK_FALSE(pyramid.occluded({-1.0F, -1.0F, 0.05F}, {1.0F, 1.0F, 30.0F}));
    // Partly, then fully outside the captured view.
    CHECK_FALSE(hidden(pyramid, 11.5F, 0.0F, 20.0F));
    CHECK_FALSE(hidden(pyramid, 0.0F, 40.0F, 20.0F));
}

TEST_CASE("a hole in the wall keeps what is behind it", "[depth_pyramid]")
{
    Image image(10.0F, {});
    image.hole(40, 32);
    const DepthPyramid pyramid = image.pyramid({});

    // Covers the whole middle of the view, so a coarse level is read.
    CHECK_FALSE(pyramid.occluded({-8.0F, -8.0F, 20.0F}, {8.0F, 8.0F, 22.0F}));
    // Left of the hole.
    CHECK(hidden(pyramid, -6.0F, 0.0F, 20.0F));
}

TEST_CASE("odd sizes keep their last row and column", "[depth_pyramid]")
{
    Image image(10.0F, {}, 7, 5, 9);
    const DepthPyramid solid = image.pyramid({});
    // The padding of the stride is sky, and must not be read.
    CHECK(solid.occluded({-9.0F, -9.0F, 20.0F}, {9.0F, 9.0F, 22.0F}));

    // The bottom right of the screen, with row 0 at the top.
    image.hole(6, 4);
    const DepthPyramid holed = image.pyramid({});
    CHECK_FALSE(holed.occluded({-9.0F, -9.0F, 20.0F}, {9.0F, 9.0F, 22.0F}));
    CHECK_FALSE(hidden(holed, 9.0F, -9.0F, 20.0F));
    CHECK(hidden(holed, -9.0F, 9.0F, 20.0F));
}

TEST_CASE("rows follow the origin of the texture", "[depth_pyramid]")
{
    for (const bool bottomLeft : {false, true})
    {
        const DepthConvention convention{.originBottomLeft = bottomLeft};
        Image image(10.0F, convention);
        // A hole in the top half of the screen.
        const std::size_t row = bottomLeft ? 48 : 16;
        for (std::size_t x = 0; x < image.width; ++x)
        {
            image.hole(x, row);
        }
        const DepthPyramid pyramid = image.pyramid(convention);

        CHECK_FALSE(hidden(pyramid, 0.0F, 6.0F, 20.0F));
        CHECK(hidden(pyramid, 0.0F, -6.0F, 20.0F));
    }
}

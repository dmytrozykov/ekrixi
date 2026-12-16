#include <algorithm>
#include <cmath>

#include <catch2/catch_test_macros.hpp>

#include "gameplay/camera_bob.hpp"

using ekrixi::gameplay::CameraBob;

TEST_CASE("The camera does not bob while standing still")
{
    CameraBob bob;
    for (int i = 0; i < 60; ++i)
    {
        const auto offset = bob.update(1.0F / 60.0F, 0.0F, true);
        CHECK(offset.up == 0.0F);
        CHECK(offset.right == 0.0F);
    }
}

TEST_CASE("Walking sways the camera by a small amount")
{
    CameraBob bob;
    float maxUp = 0.0F;
    float maxRight = 0.0F;
    for (int i = 0; i < 240; ++i)
    {
        const auto offset = bob.update(1.0F / 60.0F, 4.3F, true);
        maxUp = std::max(maxUp, std::abs(offset.up));
        maxRight = std::max(maxRight, std::abs(offset.right));
    }
    CHECK(maxUp > 0.02F);
    CHECK(maxUp <= 0.04F);
    CHECK(maxRight > 0.01F);
    CHECK(maxRight <= 0.03F);
}

TEST_CASE("The sway fades out when the player stops or leaves the ground")
{
    for (const bool grounded : {true, false})
    {
        CameraBob bob;
        for (int i = 0; i < 120; ++i)
        {
            bob.update(1.0F / 60.0F, 4.3F, true);
        }
        CameraBob::Offset offset;
        for (int i = 0; i < 120; ++i)
        {
            offset = bob.update(1.0F / 60.0F, grounded ? 0.0F : 4.3F, grounded);
        }
        CHECK(std::abs(offset.up) < 0.001F);
        CHECK(std::abs(offset.right) < 0.001F);
    }
}

#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "world/noise.hpp"

using namespace ekrixi::world;
using Catch::Matchers::WithinAbs;

TEST_CASE("SplitMix64 gives the reference sequence", "[noise]")
{
    SplitMix64 rng(0);
    CHECK(rng.next() == 0xE220A8397B1DCDAFULL);
    CHECK(rng.next() == 0x6E789E6AA1B965F4ULL);
    CHECK(mix64(0) == 0xE220A8397B1DCDAFULL);
}

TEST_CASE("column hashes separate x from z", "[noise]")
{
    CHECK(hashColumn(1, 2, 3) == hashColumn(1, 2, 3));
    CHECK(hashColumn(1, 2, 3) != hashColumn(1, 3, 2));
    CHECK(hashUnit(0) == 0.0);
    CHECK(hashUnit(~0ULL) < 1.0);
}

TEST_CASE("2D derivatives match finite differences", "[noise]")
{
    const PerlinNoise noise(42);
    constexpr double kStep = 1e-5;
    for (int i = 0; i < 20; ++i)
    {
        const double x = (i * 0.37) - 3.0;
        const double z = (i * 0.91) - 7.0;
        const NoiseGrad at = noise.sample(x, z);

        const double dx = (noise.sample(x + kStep, z).value -
                           noise.sample(x - kStep, z).value) /
                          (2.0 * kStep);
        const double dz = (noise.sample(x, z + kStep).value -
                           noise.sample(x, z - kStep).value) /
                          (2.0 * kStep);
        CHECK_THAT(at.dx, WithinAbs(dx, 1e-4));
        CHECK_THAT(at.dz, WithinAbs(dz, 1e-4));
    }
}

TEST_CASE("octave and gully noise stay in range", "[noise]")
{
    const OctaveNoise noise(42, 4, 64.0);
    for (int i = -50; i < 50; ++i)
    {
        const double x = i * 13.7;
        const double z = i * -5.3;
        CHECK(std::abs(noise.sample(x, z)) <= 1.0);
        CHECK(std::abs(noise.sample(x, 10.0, z)) <= 1.0);
        CHECK(std::abs(gullyNoise(42, x, z, 1.0, 0.0, 2.0).value) <= 1.0);
    }
}

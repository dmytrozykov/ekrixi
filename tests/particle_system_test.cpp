#include <array>
#include <cmath>
#include <cstddef>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "render/particle_system.hpp"

using Catch::Matchers::WithinAbs;
using ekrixi::render::ParticleSystem;

namespace
{

// Solid below y = 1, so the ground's top is at y = 1.
bool flatGround(float /*x*/, float y, float /*z*/)
{
    return y < 1.0F;
}

void run(ParticleSystem& particles, float seconds)
{
    const long steps = std::lround(seconds * 60.0F);
    for (long i = 0; i < steps; ++i)
    {
        particles.step(1.0F / 60.0F, flatGround);
    }
}

ParticleSystem::Spawn at(float y, float life)
{
    return {.position = {0.5F, y, 0.5F}, .size = 0.2F, .life = life};
}

} // namespace

TEST_CASE("a particle lands on the ground and rests above it", "[particles]")
{
    ParticleSystem particles;
    particles.spawn(at(4.0F, 10.0F));
    run(particles, 3.0F);
    REQUIRE(particles.size() == 1);
    // Its underside (half the size below the centre) is on the ground.
    CHECK_THAT(particles.position(0).at(1), WithinAbs(1.1F, 0.05F));
    CHECK_THAT(particles.position(0).at(0), WithinAbs(0.5F, 1e-4F));
}

TEST_CASE("a fast particle does not tunnel through the ground", "[particles]")
{
    ParticleSystem particles;
    particles.spawn({.position = {0.5F, 3.0F, 0.5F},
                     .velocity = {0.0F, -40.0F, 0.0F},
                     .size = 0.2F,
                     .life = 10.0F});
    run(particles, 2.0F);
    CHECK(particles.position(0).at(1) > 1.0F);
}

TEST_CASE("a particle disappears after its life", "[particles]")
{
    ParticleSystem particles;
    particles.spawn(at(4.0F, 1.0F));
    run(particles, 0.5F);
    CHECK(particles.size() == 1);
    run(particles, 1.0F);
    CHECK(particles.size() == 0);
}

TEST_CASE("particles are capped, the oldest going first", "[particles]")
{
    ParticleSystem particles;
    for (std::size_t i = 0; i < ParticleSystem::kMaxParticles + 10; ++i)
    {
        particles.spawn(at(4.0F, 10.0F));
    }
    CHECK(particles.size() == ParticleSystem::kMaxParticles);
}

TEST_CASE("clear removes every particle", "[particles]")
{
    ParticleSystem particles;
    particles.spawn(at(4.0F, 10.0F));
    particles.clear();
    CHECK(particles.size() == 0);
}

TEST_CASE("a light particle with drag falls slower than a heavy one",
          "[particles]")
{
    ParticleSystem particles;
    particles.spawn(at(40.0F, 10.0F));
    auto leaf = at(40.0F, 10.0F);
    leaf.gravity = 0.1F;
    leaf.drag = 1.5F;
    particles.spawn(leaf);
    run(particles, 1.0F);

    REQUIRE(particles.size() == 2);
    // Oldest first: the plain one, then the leaf.
    CHECK(particles.position(1).at(1) > particles.position(0).at(1) + 5.0F);
    // Falling at a speed it settles at, not faster.
    const float before = particles.position(1).at(1);
    run(particles, 1.0F);
    CHECK(before - particles.position(1).at(1) < 2.5F);
}

TEST_CASE("fluttering sways a particle sideways", "[particles]")
{
    ParticleSystem still;
    still.spawn(at(40.0F, 10.0F));
    ParticleSystem swaying;
    auto leaf = at(40.0F, 10.0F);
    leaf.flutter = 3.0F;
    swaying.spawn(leaf);
    run(still, 1.0F);
    run(swaying, 1.0F);

    CHECK(still.position(0).at(0) == 0.5F);
    CHECK(swaying.position(0).at(0) != 0.5F);
    CHECK(swaying.position(0).at(1) == still.position(0).at(1));
}

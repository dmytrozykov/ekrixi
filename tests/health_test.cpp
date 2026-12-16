#include <catch2/catch_test_macros.hpp>

#include "gameplay/health.hpp"

using ekrixi::gameplay::fallDamage;
using ekrixi::gameplay::Health;

TEST_CASE("Health starts full")
{
    const Health health;
    CHECK(health.current() == Health::kMax);
    CHECK(health.fraction() == 1.0F);
    CHECK_FALSE(health.dead());
}

TEST_CASE("Damage lowers health and stops at zero")
{
    Health health;
    health.damage(5);
    CHECK(health.current() == Health::kMax - 5);
    health.damage(1000);
    CHECK(health.current() == 0);
    CHECK(health.fraction() == 0.0F);
    CHECK(health.dead());
}

TEST_CASE("Damage of zero or less does nothing")
{
    Health health;
    const auto version = health.version();
    health.damage(0);
    health.damage(-4);
    CHECK(health.current() == Health::kMax);
    CHECK(health.version() == version);
}

TEST_CASE("Reset restores full health")
{
    Health health;
    health.damage(Health::kMax);
    health.reset();
    CHECK(health.current() == Health::kMax);
    CHECK_FALSE(health.dead());
}

TEST_CASE("The version changes only when health does")
{
    Health health;
    const auto start = health.version();
    health.reset();
    CHECK(health.version() == start);
    health.damage(2);
    CHECK(health.version() != start);
    const auto hurt = health.version();
    health.reset();
    CHECK(health.version() != hurt);
}

TEST_CASE("Falls up to three blocks are free")
{
    CHECK(fallDamage(0.0) == 0);
    CHECK(fallDamage(1.25) == 0);
    CHECK(fallDamage(3.0) == 0);
    CHECK(fallDamage(3.5) == 1);
    CHECK(fallDamage(10.0) == 7);
}

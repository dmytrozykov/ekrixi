#include <algorithm>
#include <array>
#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "gameplay/drop_world.hpp"

using namespace ekrixi::gameplay;
using Catch::Matchers::WithinAbs;

namespace
{

constexpr ekrixi::content::BlockId kDirt = 1;

// Solid ground up to and including y = 0 (so its top is at y = 1), loaded for
// -10 <= x, z <= 10.
Terrain flatGround(ekrixi::core::I32 x, ekrixi::core::I32 y,
                   ekrixi::core::I32 z)
{
    if (x < -10 || x > 10 || z < -10 || z > 10)
    {
        return Terrain::Unloaded;
    }
    return y <= 0 ? Terrain::Solid : Terrain::Open;
}

void run(DropWorld& drops, const TerrainQuery& terrain, float seconds)
{
    const long steps = std::lround(seconds * 60.0F);
    for (long i = 0; i < steps; ++i)
    {
        drops.step(1.0F / 60.0F, terrain);
    }
}

} // namespace

TEST_CASE("an item falls onto the ground and stays there", "[drops]")
{
    DropWorld drops;
    drops.spawnItem(kDirt, {0.5F, 5.0F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 3.0F);

    auto views = drops.views();
    REQUIRE(views.size() == 1);
    // Resting on the top face at y = 1, half an item (0.125) above it.
    CHECK_THAT(views[0].position[1], WithinAbs(1.125, 0.03));
    const float settled = views[0].position[1];

    run(drops, flatGround, 1.0F);
    views = drops.views();
    REQUIRE(views.size() == 1);
    CHECK_THAT(views[0].position[1], WithinAbs(settled, 1e-3));
    CHECK_THAT(views[0].position[0], WithinAbs(0.5, 0.05));
}

TEST_CASE("an item keeps its rotation about Y and has the item size", "[drops]")
{
    DropWorld drops;
    drops.spawnItem(kDirt, {0.5F, 1.2F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 1.0F);
    const auto view = drops.views().at(0);
    CHECK(view.block == kDirt);
    CHECK_THAT(view.scale, WithinAbs(0.25, 1e-6));
    // Only turning about the vertical axis: x and z parts of the quaternion
    // are zero.
    CHECK_THAT(view.rotation[0], WithinAbs(0.0, 1e-5));
    CHECK_THAT(view.rotation[2], WithinAbs(0.0, 1e-5));
    CHECK(std::abs(view.rotation[1]) > 0.0F);
}

TEST_CASE("breaking a block leaves one item", "[drops]")
{
    DropWorld drops;
    drops.spawnBreak(kDirt, {.x = 0, .y = 3, .z = 0});
    CHECK(drops.itemCount() == 1);
    CHECK(drops.views().size() == 1);
}

TEST_CASE("an item despawns after five minutes", "[drops]")
{
    DropWorld drops;
    drops.spawnItem(kDirt, {0.5F, 1.2F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 290.0F);
    CHECK(drops.itemCount() == 1);
    run(drops, flatGround, 15.0F);
    CHECK(drops.itemCount() == 0);
}

TEST_CASE("an item in unloaded terrain is discarded", "[drops]")
{
    DropWorld drops;
    drops.spawnItem(kDirt, {20.5F, 3.0F, 0.5F}, {0.0F, 0.0F, 0.0F});
    drops.step(1.0F / 60.0F, flatGround);
    CHECK(drops.itemCount() == 0);
}

TEST_CASE("an item falls when the ground under it is removed", "[drops]")
{
    DropWorld drops;
    drops.spawnItem(kDirt, {0.5F, 1.2F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 1.5F);
    REQUIRE_THAT(drops.views().at(0).position[1], WithinAbs(1.125, 0.03));

    // The block under it breaks; below is still solid.
    const TerrainQuery dug = [](auto x, auto y, auto z)
    {
        return (x == 0 && z == 0 && y == 0) ? Terrain::Open
                                            : flatGround(x, y, z);
    };
    run(drops, dug, 2.0F);
    CHECK_THAT(drops.views().at(0).position[1], WithinAbs(0.125, 0.05));
}

TEST_CASE("pickup needs time, range and room", "[drops]")
{
    DropWorld drops;
    Inventory inventory;
    drops.spawnItem(kDirt, {0.5F, 1.2F, 0.5F}, {0.0F, 0.0F, 0.0F});

    // Too early.
    drops.collect({0.5, 1.5, 0.5}, inventory);
    CHECK(inventory.slot(0).empty());

    run(drops, flatGround, 1.0F);
    // Too far.
    drops.collect({5.5, 1.5, 0.5}, inventory);
    CHECK(inventory.slot(0).empty());
    CHECK(drops.itemCount() == 1);

    drops.collect({1.5, 1.5, 0.5}, inventory);
    CHECK(inventory.slot(0).block == kDirt);
    CHECK(inventory.slot(0).count == 1);
    CHECK(drops.itemCount() == 0);
}

TEST_CASE("a full inventory leaves the item on the ground", "[drops]")
{
    DropWorld drops;
    Inventory inventory;
    inventory.add(2, Inventory::kSlots * Inventory::kMaxStack);
    drops.spawnItem(kDirt, {0.5F, 1.2F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 1.0F);
    drops.collect({0.5, 1.5, 0.5}, inventory);
    CHECK(drops.itemCount() == 1);

    // A stack of the same block with room still takes it.
    Inventory partial;
    partial.add(kDirt, 63);
    partial.add(2, (Inventory::kSlots - 1) * Inventory::kMaxStack);
    drops.collect({0.5, 1.5, 0.5}, partial);
    CHECK(drops.itemCount() == 0);
    CHECK(partial.slot(0).count == 64);
}

TEST_CASE("clear removes everything and the world can be used again", "[drops]")
{
    DropWorld drops;
    drops.spawnBreak(kDirt, {.x = 0, .y = 3, .z = 0});
    drops.step(1.0F / 60.0F, flatGround);
    drops.clear();
    CHECK(drops.views().empty());
    drops.spawnItem(kDirt, {0.5F, 3.0F, 0.5F}, {0.0F, 0.0F, 0.0F});
    run(drops, flatGround, 2.0F);
    CHECK(drops.itemCount() == 1);
}

TEST_CASE("items are capped, the oldest going first", "[drops]")
{
    DropWorld drops;
    for (std::size_t i = 0; i < DropWorld::kMaxDrops + 10; ++i)
    {
        drops.spawnItem(kDirt, {0.5F, 3.0F, 0.5F}, {0.0F, 0.0F, 0.0F});
    }
    CHECK(drops.itemCount() == DropWorld::kMaxDrops);
}

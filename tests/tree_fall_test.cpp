#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <random>
#include <tuple>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gameplay/tree_fall.hpp"

using namespace ekrixi::gameplay;
namespace core = ekrixi::core;
using Catch::Approx;

namespace
{

constexpr ekrixi::content::BlockId kLog = 3;
constexpr ekrixi::content::BlockId kLeaves = 4;
constexpr ekrixi::content::BlockId kStick = 5;

// A trunk of `height` logs standing on the cell (2, 10, 3).
Trunk standing(int height)
{
    return Trunk{
        .x = 2, .bottomY = 10, .z = 3, .height = height, .block = kLog};
}

BlockQuery column(int height)
{
    return [height](core::I32 x, core::I32 y, core::I32 z)
    {
        const bool in = x == 2 && z == 3 && y >= 10 && y < 10 + height;
        return in ? kLog : ekrixi::content::kAir;
    };
}

// Flat ground: everything below y = 10 is solid.
CellQuery ground()
{
    return [](core::I32, core::I32 y, core::I32)
    {
        return y < 10;
    };
}

ekrixi::world::TreeCrown crownWith(int blobs)
{
    ekrixi::world::TreeCrown crown;
    for (int i = 0; i < blobs; ++i)
    {
        crown.blobs.push_back(
            {.centre = {0.5F + (0.3F * static_cast<float>(i)), 4.0F, 0.5F}});
    }
    return crown;
}

void runUntilLanded(TreeFalls& falls, const CellQuery& solid,
                    std::vector<FallingTree>& landed)
{
    for (int i = 0; i < 60 * 20 && landed.empty(); ++i)
    {
        landed = falls.step(1.0F / 60.0F, solid);
    }
}

} // namespace

TEST_CASE("a trunk is the whole column, from any block of it", "[tree]")
{
    for (const int y : {10, 12, 14})
    {
        const auto trunk = findTrunk(column(5), {.x = 2, .y = y, .z = 3});
        REQUIRE(trunk.has_value());
        const auto found = trunk.value_or(Trunk{});
        CHECK(found.bottomY == 10);
        CHECK(found.height == 5);
        CHECK(found.block == kLog);
    }
    CHECK(!findTrunk(column(5), {.x = 2, .y = 15, .z = 3}).has_value());
    CHECK(!findTrunk(column(5), {.x = 0, .y = 12, .z = 3}).has_value());
}

TEST_CASE("a tree that is not touched by anything lies down along its "
          "direction",
          "[tree]")
{
    TreeFalls falls;
    falls.start(standing(6), crownWith(0), 0.0F, -2.0F);
    REQUIRE(falls.trees().size() == 1);

    std::vector<FallingTree> landed;
    runUntilLanded(falls, ground(), landed);
    REQUIRE(landed.size() == 1);
    CHECK(falls.trees().empty());
    CHECK(landed.front().angle == Approx(std::numbers::pi_v<float> / 2));

    // Its top is six blocks away towards -Z, at the height of the ground.
    const auto top = landed.front().toWorld({0.5F, 6.0F, 0.5F});
    CHECK(top.at(0) == Approx(2.5F).margin(1.0e-3F));
    CHECK(top.at(1) == Approx(10.5F).margin(1.0e-3F));
    CHECK(top.at(2) == Approx(3.5F - 6.0F).margin(1.0e-3F));
}

TEST_CASE("a tree falls faster and faster", "[tree]")
{
    TreeFalls falls;
    falls.start(standing(6), crownWith(0), 1.0F, 0.0F);
    const float first = falls.trees().front().angle;
    falls.step(0.2F, ground());
    const float early = falls.trees().front().angle;
    falls.step(0.2F, ground());
    const float later = falls.trees().front().angle;
    falls.step(0.2F, ground());
    const float last = falls.trees().front().angle;
    CHECK(later - early > early - first);
    CHECK(last - later > later - early);
}

TEST_CASE("a hill in the way stops a tree early", "[tree]")
{
    TreeFalls falls;
    falls.start(standing(6), crownWith(0), 1.0F, 0.0F);
    // A wall of rock three blocks away towards +X.
    const CellQuery wall = [](core::I32 x, core::I32 y, core::I32)
    {
        return y < 10 || (x >= 5 && y < 30);
    };
    std::vector<FallingTree> landed;
    runUntilLanded(falls, wall, landed);
    REQUIRE(landed.size() == 1);
    CHECK(landed.front().angle < (std::numbers::pi_v<float> / 2) - 0.1F);
}

TEST_CASE("a falling tree draws as its model matrix says", "[tree]")
{
    TreeFalls falls;
    falls.start(standing(4), crownWith(0), 0.0F, 1.0F);
    falls.step(0.3F, ground());
    const FallingTree& tree = falls.trees().front();
    const std::array<float, 16> model = tree.model();
    const std::array<float, 3> local{1.25F, 3.5F, -0.75F};
    const std::array<float, 3> direct = tree.toWorld(local);
    for (std::size_t row = 0; row < 3; ++row)
    {
        const float viaMatrix =
            (model.at(row) * local.at(0)) + (model.at(4 + row) * local.at(1)) +
            (model.at(8 + row) * local.at(2)) + model.at(12 + row);
        CHECK(viaMatrix == Approx(direct.at(row)).margin(1.0e-4F));
    }
}

TEST_CASE("a felled tree breaks into logs, leaves and sticks", "[tree]")
{
    TreeFalls falls;
    falls.start(standing(5), crownWith(20), 1.0F, 0.0F);
    std::vector<FallingTree> landed;
    runUntilLanded(falls, ground(), landed);
    REQUIRE(landed.size() == 1);

    std::mt19937 random(7);
    const auto drops = fellDrops(
        landed.front(), {.log = kLog, .leaves = kLeaves, .stick = kStick},
        ground(), random);
    std::map<ekrixi::content::BlockId, int> counts;
    for (const FellDrop& drop : drops)
    {
        ++counts[drop.block];
        CHECK(drop.position.at(1) >= 10.0F);
    }
    CHECK(counts[kLog] == 5);
    CHECK(counts[kLeaves] > 0);
    CHECK(counts[kLeaves] <= 20);
    CHECK(counts[kStick] > 0);
    CHECK(counts[kStick] <= 20);

    // Without a kind of item, there is none of it.
    const auto onlyLogs = fellDrops(landed.front(),
                                    {.log = kLog,
                                     .leaves = ekrixi::content::kAir,
                                     .stick = ekrixi::content::kAir},
                                    ground(), random);
    CHECK(onlyLogs.size() == 5);
}

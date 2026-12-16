#include <optional>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gameplay/break_progress.hpp"

using namespace ekrixi::gameplay;

namespace
{
constexpr Cell kA{.x = 1, .y = 2, .z = 3};
constexpr Cell kB{.x = 1, .y = 2, .z = 4};
} // namespace

TEST_CASE("a block breaks after kBreakSeconds of holding", "[break]")
{
    BreakProgress progress;
    CHECK_FALSE(progress.update(0.5F, kA, true));
    CHECK(progress.fraction() == 0.5F);
    CHECK_FALSE(progress.update(0.4F, kA, true));
    CHECK(progress.update(0.2F, kA, true));
    // Breaking clears the progress; the next block starts from zero.
    CHECK(progress.fraction() == 0.0F);
    CHECK_FALSE(progress.cell().has_value());
}

TEST_CASE("releasing the button starts over", "[break]")
{
    BreakProgress progress;
    progress.update(0.9F, kA, true);
    progress.update(0.1F, kA, false);
    CHECK(progress.fraction() == 0.0F);
    CHECK_FALSE(progress.update(0.2F, kA, true));
}

TEST_CASE("looking at another block starts over", "[break]")
{
    BreakProgress progress;
    progress.update(0.9F, kA, true);
    CHECK_FALSE(progress.update(0.2F, kB, true));
    CHECK(progress.cell() == kB);
    CHECK(progress.fraction() < 0.3F);
}

TEST_CASE("looking at nothing starts over", "[break]")
{
    BreakProgress progress;
    progress.update(0.9F, kA, true);
    progress.update(0.1F, std::nullopt, true);
    CHECK_FALSE(progress.cell().has_value());
    CHECK(progress.fraction() == 0.0F);
}

TEST_CASE("the crack stage follows progress", "[break]")
{
    BreakProgress progress;
    CHECK(progress.stage() == 0);
    progress.update(0.05F, kA, true);
    CHECK(progress.stage() == 0);
    progress.update(0.1F, kA, true);
    CHECK(progress.stage() == 1);
    progress.update(0.8F, kA, true);
    CHECK(progress.stage() == kCrackStages - 1);
}

TEST_CASE("a block with its own break time breaks in that time", "[gameplay]")
{
    ekrixi::gameplay::BreakProgress progress;
    const std::optional<ekrixi::gameplay::Cell> cell =
        ekrixi::gameplay::Cell{.x = 1, .y = 2, .z = 3};
    CHECK_FALSE(progress.update(0.04F, cell, true, 0.1F));
    CHECK(progress.fraction() == Catch::Approx(0.4F));
    CHECK(progress.update(0.07F, cell, true, 0.1F));
}

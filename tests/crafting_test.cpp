#include <catch2/catch_test_macros.hpp>

#include "gameplay/crafting.hpp"
#include "test_blocks.hpp"

using ekrixi::gameplay::canCraft;
using ekrixi::gameplay::craft;
using ekrixi::gameplay::Inventory;
using ekrixi::gameplay::Recipe;
using ekrixi::test::TestBlocks;

namespace
{

// Tools hold one to a slot, as in the game.
Inventory bag(const ekrixi::content::BlockRegistry& registry)
{
    return Inventory([&registry](ekrixi::content::BlockId id)
                     { return registry.maxStack(id); });
}

} // namespace

TEST_CASE("recipes lists the items that have one, in id order", "[crafting]")
{
    const TestBlocks blocks;
    const auto all = ekrixi::gameplay::recipes(blocks.registry);
    REQUIRE(all.size() == 2);
    CHECK(all[0].result == TestBlocks::kStoneAxe);
    CHECK(all[1].result == TestBlocks::kStoneKnife);
    CHECK(all[0].ingredients.size() == 2);
}

TEST_CASE("canCraft needs every ingredient in full", "[crafting]")
{
    const TestBlocks blocks;
    const Recipe axe = ekrixi::gameplay::recipes(blocks.registry).front();
    Inventory inv = bag(blocks.registry);
    CHECK_FALSE(canCraft(inv, axe));
    inv.add(TestBlocks::kPebble, 2);
    CHECK_FALSE(canCraft(inv, axe)); // no string
    inv.add(TestBlocks::kString, 1);
    CHECK(canCraft(inv, axe));
    inv.remove(TestBlocks::kPebble, 1);
    CHECK_FALSE(canCraft(inv, axe)); // one pebble short
}

TEST_CASE("craft takes the ingredients and gives the result", "[crafting]")
{
    const TestBlocks blocks;
    const Recipe axe = ekrixi::gameplay::recipes(blocks.registry).front();
    Inventory inv = bag(blocks.registry);
    inv.add(TestBlocks::kPebble, 5);
    inv.add(TestBlocks::kString, 2);

    REQUIRE(craft(inv, axe));
    CHECK(inv.count(TestBlocks::kPebble) == 3);
    CHECK(inv.count(TestBlocks::kString) == 1);
    CHECK(inv.count(TestBlocks::kStoneAxe) == 1);

    REQUIRE(craft(inv, axe));
    CHECK(inv.count(TestBlocks::kStoneAxe) == 2);
    CHECK(inv.count(TestBlocks::kString) == 0);
    CHECK_FALSE(craft(inv, axe));
    CHECK(inv.count(TestBlocks::kStoneAxe) == 2);
}

TEST_CASE("craft draws on ingredients spread over several stacks", "[crafting]")
{
    const TestBlocks blocks;
    const Recipe axe = ekrixi::gameplay::recipes(blocks.registry).front();
    Inventory inv = bag(blocks.registry);
    inv.add(TestBlocks::kPebble, 1);
    inv.add(TestBlocks::kString, 1);
    inv.add(TestBlocks::kPebble, 1);
    inv.move(0, 10); // one pebble far from the other
    REQUIRE(craft(inv, axe));
    CHECK(inv.count(TestBlocks::kPebble) == 0);
}

TEST_CASE("craft changes nothing when the result does not fit", "[crafting]")
{
    const TestBlocks blocks;
    const Recipe axe = ekrixi::gameplay::recipes(blocks.registry).front();
    Inventory inv = bag(blocks.registry);
    // Every slot holds a tool; the ingredients are among them only if they fit,
    // so fill with tools, then swap two slots for the ingredients.
    inv.add(TestBlocks::kStoneKnife, Inventory::kSlots - 2);
    inv.add(TestBlocks::kPebble, 2);
    inv.add(TestBlocks::kString, 1);
    // Full now: 34 knives + 1 pebble stack + 1 string stack.
    REQUIRE_FALSE(inv.canAccept(TestBlocks::kStoneAxe));
    const auto version = inv.version();
    CHECK(canCraft(inv, axe));
    // Taking the ingredients frees the pebble and string slots, so it fits.
    CHECK(craft(inv, axe));
    CHECK(inv.count(TestBlocks::kStoneAxe) == 1);
    CHECK(inv.version() != version);

    // With no slot freed by the recipe the result has nowhere to go.
    Inventory full = bag(blocks.registry);
    full.add(TestBlocks::kPebble, 64);
    full.add(TestBlocks::kString, 64);
    full.add(TestBlocks::kStoneKnife, Inventory::kSlots - 2);
    REQUIRE_FALSE(full.canAccept(TestBlocks::kStoneAxe));
    const auto before = full.version();
    CHECK_FALSE(craft(full, axe));
    CHECK(full.version() == before);
    CHECK(full.count(TestBlocks::kPebble) == 64);
    CHECK(full.count(TestBlocks::kString) == 64);
    CHECK(full.count(TestBlocks::kStoneAxe) == 0);
}

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_blocks.hpp"

using ekrixi::content::BlockRegistry;
using ekrixi::content::Face;
using ekrixi::content::kAir;
using ekrixi::test::TestBlocks;

namespace
{

std::string textureOf(const BlockRegistry& registry,
                      ekrixi::content::BlockId id, Face face)
{
    return registry.textureNames().at(registry.faceLayer(id, face) - 1U);
}

} // namespace

TEST_CASE("block ids follow file name order", "[registry]")
{
    const TestBlocks blocks;
    CHECK(blocks.registry.blockCount() == 12);
    CHECK(blocks.registry.find("dirt") == TestBlocks::kDirt);
    CHECK(blocks.registry.find("water") == TestBlocks::kWater);
    CHECK(blocks.registry.name(TestBlocks::kStone) == "stone");
    CHECK(blocks.registry.find("missing") == kAir);
}

TEST_CASE("the most specific face texture wins", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(textureOf(registry, TestBlocks::kStone, Face::PosY) == "stone_top");
    CHECK(textureOf(registry, TestBlocks::kStone, Face::PosX) == "stone_side");
    CHECK(textureOf(registry, TestBlocks::kStone, Face::NegY) == "stone");
}

TEST_CASE("blocks are opaque and solid unless they say otherwise", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.isOpaque(TestBlocks::kStone));
    CHECK(registry.isSolid(TestBlocks::kStone));
    CHECK(registry.isTranslucent(TestBlocks::kGlass));
    CHECK(registry.isSolid(TestBlocks::kGlass));
    CHECK_FALSE(registry.isSolid(TestBlocks::kWater));
    CHECK_FALSE(registry.isOpaque(kAir));
    CHECK_FALSE(registry.isSolid(kAir));
    CHECK_FALSE(registry.isTranslucent(kAir));
}

TEST_CASE("hexagonal blocks hide nothing and can be marked unbreakable",
          "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.shape(TestBlocks::kLog) ==
          ekrixi::content::BlockShape::HexPrism);
    CHECK(registry.shape(TestBlocks::kStone) ==
          ekrixi::content::BlockShape::Cube);
    CHECK_FALSE(registry.isOpaque(TestBlocks::kLog));
    // Not water-like: it is drawn with the opaque blocks and the player
    // can't walk through it.
    CHECK_FALSE(registry.isTranslucent(TestBlocks::kLog));
    CHECK(registry.isSolid(TestBlocks::kLog));
    CHECK_FALSE(registry.isHandBreakable(TestBlocks::kLog));
    CHECK(registry.isHandBreakable(TestBlocks::kStone));
    CHECK_FALSE(registry.isHandBreakable(kAir));
    CHECK(textureOf(registry, TestBlocks::kLog, Face::PosZ) == "log_side");
    CHECK(textureOf(registry, TestBlocks::kLog, Face::PosY) == "log_top");
}

TEST_CASE("a block can declare the textures of its crown", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    const auto crown = registry.crown(TestBlocks::kTreeLog);
    REQUIRE(crown.has_value());
    const auto layers = crown.value_or(BlockRegistry::CrownLayers{});
    CHECK(registry.textureNames().at(layers.bark - 1U) == "log_side");
    CHECK(registry.textureNames().at(layers.leaves - 1U) == "leaves");
    CHECK_FALSE(registry.crown(TestBlocks::kStone).has_value());
    CHECK_FALSE(registry.crown(kAir).has_value());
}

TEST_CASE("props have a shape, a hint label and pickup rules", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    using ekrixi::content::BlockShape;

    CHECK(registry.shape(TestBlocks::kPebble) == BlockShape::Pebble);
    CHECK(registry.shape(TestBlocks::kTallGrass) == BlockShape::Grass);
    CHECK(registry.isProp(TestBlocks::kPebble));
    CHECK_FALSE(registry.isProp(TestBlocks::kStone));
    CHECK_FALSE(registry.isOpaque(TestBlocks::kPebble));
    CHECK_FALSE(registry.isSolid(TestBlocks::kPebble));
    CHECK(registry.isSolid(TestBlocks::kStone));

    CHECK(registry.label(TestBlocks::kPebble) == "Stone");
    CHECK(registry.label(TestBlocks::kStone) == "stone");
    CHECK(registry.isPickup(TestBlocks::kPebble));
    CHECK_FALSE(registry.isPickup(TestBlocks::kTallGrass));
    CHECK_FALSE(registry.isPlaceable(TestBlocks::kPebble));
    CHECK(registry.isPlaceable(TestBlocks::kStone));
    CHECK_FALSE(registry.isPlaceable(kAir));
    CHECK(registry.isReplaceable(TestBlocks::kTallGrass));
    CHECK(registry.isReplaceable(kAir));
    CHECK_FALSE(registry.isReplaceable(TestBlocks::kStone));
    CHECK(registry.needsSupport(TestBlocks::kTallGrass));
    CHECK(registry.isSprite(TestBlocks::kString));
    CHECK_FALSE(registry.isSprite(TestBlocks::kStone));
}

TEST_CASE("icons default to the top face", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.iconLayer(TestBlocks::kStone) ==
          registry.faceLayer(TestBlocks::kStone, Face::PosY));
    CHECK(registry.textureNames().at(registry.iconLayer(TestBlocks::kPebble) -
                                     1U) == "pebble");
}

TEST_CASE("break time and drops come from the block file", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.breakSeconds(TestBlocks::kStone) == 1.0F);
    CHECK(registry.breakSeconds(TestBlocks::kTallGrass) == 0.05F);

    // A block drops itself by default, always.
    CHECK(registry.drop(TestBlocks::kStone, 0.99F) == TestBlocks::kStone);
    // Tall grass drops string when the roll is under the chance.
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.05F) == TestBlocks::kString);
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.5F) == kAir);
}

TEST_CASE("the right tool speeds breaking and unlocks unbreakable blocks",
          "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    // A trunk takes an axe.
    CHECK_FALSE(registry.breakSeconds(TestBlocks::kLog, kAir).has_value());
    CHECK_FALSE(registry.breakSeconds(TestBlocks::kLog, TestBlocks::kStoneKnife)
                    .has_value());
    CHECK(registry.breakSeconds(TestBlocks::kLog, TestBlocks::kStoneAxe) ==
          1.0F);
    // Other blocks break by hand, and the wrong tool changes nothing.
    CHECK(registry.breakSeconds(TestBlocks::kStone, kAir) == 1.0F);
    CHECK(registry.breakSeconds(TestBlocks::kStone, TestBlocks::kStoneAxe) ==
          1.0F);
    CHECK(registry.breakSeconds(TestBlocks::kTallGrass, kAir) == 0.05F);
}

TEST_CASE("a matching tool changes the drop chance", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.3F) == kAir);
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.3F, TestBlocks::kStoneAxe) ==
          kAir);
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.3F,
                        TestBlocks::kStoneKnife) == TestBlocks::kString);
    CHECK(registry.drop(TestBlocks::kTallGrass, 0.7F,
                        TestBlocks::kStoneKnife) == kAir);
}

TEST_CASE("stack limits and recipes come from the block file", "[registry]")
{
    const TestBlocks blocks;
    const auto& registry = blocks.registry;
    CHECK(registry.maxStack(TestBlocks::kStone) == 64);
    CHECK(registry.maxStack(TestBlocks::kStoneAxe) == 1);
    CHECK(registry.recipe(TestBlocks::kStone).empty());
    const auto recipe = registry.recipe(TestBlocks::kStoneAxe);
    REQUIRE(recipe.size() == 2);
    CHECK(recipe[0].item == TestBlocks::kPebble);
    CHECK(recipe[0].count == 2);
    CHECK(recipe[1].item == TestBlocks::kString);
    CHECK(recipe[1].count == 1);
}

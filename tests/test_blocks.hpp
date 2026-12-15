#ifndef EKRIXI_TESTS_TEST_BLOCKS_HPP
#define EKRIXI_TESTS_TEST_BLOCKS_HPP

#include <catch2/catch_test_macros.hpp>

#include "world/block_registry.hpp"

namespace ekrixi::test
{

// The blocks of tests/fixtures/blocks. Ids follow the file names.
struct TestBlocks
{
    TestBlocks() { REQUIRE(registry.load("fixtures/blocks") == 11); }

    world::BlockRegistry registry;
    static constexpr world::BlockId kDirt = 1;
    static constexpr world::BlockId kGlass = 2;
    static constexpr world::BlockId kLog = 3;
    static constexpr world::BlockId kPebble = 4;
    static constexpr world::BlockId kStone = 5;
    static constexpr world::BlockId kStoneAxe = 6;
    static constexpr world::BlockId kStoneKnife = 7;
    static constexpr world::BlockId kString = 8;
    static constexpr world::BlockId kTallGrass = 9;
    static constexpr world::BlockId kTreeLog = 10;
    static constexpr world::BlockId kWater = 11;
};

} // namespace ekrixi::test

#endif // EKRIXI_TESTS_TEST_BLOCKS_HPP

#ifndef EKRIXI_TESTS_TEST_BLOCKS_HPP
#define EKRIXI_TESTS_TEST_BLOCKS_HPP

#include <catch2/catch_test_macros.hpp>

#include "content/block_registry.hpp"

namespace ekrixi::test
{

// The blocks of tests/fixtures/blocks. Ids follow the file names.
struct TestBlocks
{
    TestBlocks() { REQUIRE(registry.load("fixtures/blocks") == 11); }

    content::BlockRegistry registry;
    static constexpr content::BlockId kDirt = 1;
    static constexpr content::BlockId kGlass = 2;
    static constexpr content::BlockId kLog = 3;
    static constexpr content::BlockId kPebble = 4;
    static constexpr content::BlockId kStone = 5;
    static constexpr content::BlockId kStoneAxe = 6;
    static constexpr content::BlockId kStoneKnife = 7;
    static constexpr content::BlockId kString = 8;
    static constexpr content::BlockId kTallGrass = 9;
    static constexpr content::BlockId kTreeLog = 10;
    static constexpr content::BlockId kWater = 11;
};

} // namespace ekrixi::test

#endif // EKRIXI_TESTS_TEST_BLOCKS_HPP

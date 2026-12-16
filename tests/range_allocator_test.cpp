#include <catch2/catch_test_macros.hpp>

#include "render/range_allocator.hpp"

using ekrixi::render::detail::RangeAllocator;

TEST_CASE("allocation fails when nothing is long enough", "[allocator]")
{
    RangeAllocator allocator(10);
    CHECK(allocator.allocate(11) == RangeAllocator::kFailed);
    CHECK(allocator.allocate(10) == 0);
    CHECK(allocator.allocate(1) == RangeAllocator::kFailed);
}

TEST_CASE("the smallest range that fits is used", "[allocator]")
{
    RangeAllocator allocator(10);
    REQUIRE(allocator.allocate(4) == 0);
    REQUIRE(allocator.allocate(1) == 4);
    REQUIRE(allocator.allocate(2) == 5);
    REQUIRE(allocator.allocate(3) == 7);
    allocator.free(0, 4);
    allocator.free(5, 2);

    CHECK(allocator.allocate(2) == 5);
}

TEST_CASE("freed neighbours merge back together", "[allocator]")
{
    RangeAllocator allocator(9);
    REQUIRE(allocator.allocate(3) == 0);
    REQUIRE(allocator.allocate(3) == 3);
    REQUIRE(allocator.allocate(3) == 6);
    CHECK_FALSE(allocator.unused());

    allocator.free(0, 3);
    allocator.free(6, 3);
    allocator.free(3, 3);
    CHECK(allocator.unused());
    CHECK(allocator.allocate(9) == 0);
}

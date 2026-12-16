#include <catch2/catch_test_macros.hpp>

#include "gameplay/inventory.hpp"

using ekrixi::gameplay::Inventory;

namespace
{
constexpr ekrixi::content::BlockId kDirt = 1;
constexpr ekrixi::content::BlockId kStone = 2;
} // namespace

TEST_CASE("a new inventory is empty", "[inventory]")
{
    const Inventory inv;
    for (std::size_t i = 0; i < Inventory::kSlots; ++i)
    {
        CHECK(inv.slot(i).empty());
    }
    CHECK(inv.current().empty());
}

TEST_CASE("add fills a stack, then the next slot", "[inventory]")
{
    Inventory inv;
    CHECK(inv.add(kDirt, 70) == 0);
    CHECK(inv.slot(0).count == 64);
    CHECK(inv.slot(1).count == 6);
    CHECK(inv.slot(1).block == kDirt);
}

TEST_CASE("add tops up a partial stack before using an empty slot",
          "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 10);
    inv.add(kStone, 1);
    inv.add(kDirt, 5);
    CHECK(inv.slot(0).count == 15);
    CHECK(inv.slot(1).block == kStone);
    CHECK(inv.slot(2).empty());
}

TEST_CASE("add returns what does not fit when full", "[inventory]")
{
    Inventory inv;
    CHECK(inv.add(kDirt, Inventory::kSlots * Inventory::kMaxStack) == 0);
    CHECK_FALSE(inv.canAccept(kDirt));
    CHECK_FALSE(inv.canAccept(kStone));
    CHECK(inv.add(kDirt, 3) == 3);
    CHECK(inv.takeOne(5));
    CHECK(inv.canAccept(kDirt));
    CHECK_FALSE(inv.canAccept(kStone));
    CHECK(inv.add(kDirt, 3) == 2);
}

TEST_CASE("air is never stored", "[inventory]")
{
    Inventory inv;
    CHECK(inv.add(0, 4) == 4);
    CHECK_FALSE(inv.canAccept(0));
}

TEST_CASE("takeOne empties the slot at zero", "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 2);
    CHECK(inv.takeOne(0));
    CHECK(inv.slot(0).count == 1);
    CHECK(inv.takeOne(0));
    CHECK(inv.slot(0).empty());
    CHECK(inv.slot(0).block == 0);
    CHECK_FALSE(inv.takeOne(0));
    CHECK_FALSE(inv.takeOne(Inventory::kSlots));
}

TEST_CASE("move: empty target, merge, swap", "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 60);
    inv.add(kStone, 1); // slot 1
    inv.move(0, 20);
    CHECK(inv.slot(0).empty());
    CHECK(inv.slot(20).count == 60);

    inv.add(kDirt, 10); // tops slot 20 up to 64, the other 6 go to slot 0
    CHECK(inv.slot(20).count == 64);
    CHECK(inv.slot(0).count == 6);

    inv.move(0, 20); // merge: 20 is full, nothing moves
    CHECK(inv.slot(0).count == 6);
    CHECK(inv.slot(20).count == 64);

    inv.move(0, 1); // different blocks swap
    CHECK(inv.slot(0).block == kStone);
    CHECK(inv.slot(1).block == kDirt);
    CHECK(inv.slot(1).count == 6);
}

TEST_CASE("move merges up to the stack limit", "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 64);
    inv.add(kDirt, 20); // slot 1
    inv.takeOne(0);     // 63 in slot 0
    inv.move(1, 0);
    CHECK(inv.slot(0).count == 64);
    CHECK(inv.slot(1).count == 19);
}

TEST_CASE("move ignores bad slots and empty sources", "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 1);
    const auto before = inv.version();
    inv.move(5, 6);
    inv.move(0, 0);
    inv.move(0, Inventory::kSlots);
    CHECK(inv.version() == before);
    CHECK(inv.slot(0).count == 1);
}

TEST_CASE("selection stays on the hotbar and wraps", "[inventory]")
{
    Inventory inv;
    inv.select(4);
    CHECK(inv.selected() == 4);
    inv.select(Inventory::kHotbar);
    CHECK(inv.selected() == 4);
    inv.scroll(-5);
    CHECK(inv.selected() == 8);
    inv.scroll(2);
    CHECK(inv.selected() == 1);
}

TEST_CASE("version changes with every edit", "[inventory]")
{
    Inventory inv;
    const auto v0 = inv.version();
    inv.add(kDirt, 1);
    const auto v1 = inv.version();
    CHECK(v1 != v0);
    inv.takeOne(0);
    CHECK(inv.version() != v1);
}

namespace
{
constexpr ekrixi::content::BlockId kTool = 3;

// Tools hold one to a slot; everything else the usual 64.
Inventory withTools()
{
    return Inventory(
        [](ekrixi::content::BlockId block)
        { return static_cast<ekrixi::core::U8>(block == kTool ? 1 : 64); });
}
} // namespace

TEST_CASE("a stack limit of one gives each item its own slot", "[inventory]")
{
    Inventory inv = withTools();
    CHECK(inv.add(kTool, 3) == 0);
    for (std::size_t i = 0; i < 3; ++i)
    {
        CHECK(inv.slot(i).count == 1);
    }
    CHECK(inv.slot(3).empty());
    inv.add(kDirt, 70);
    CHECK(inv.slot(3).count == 64);
    CHECK(inv.slot(4).count == 6);
}

TEST_CASE("a full bag takes no more tools", "[inventory]")
{
    Inventory inv = withTools();
    CHECK(inv.add(kTool, Inventory::kSlots) == 0);
    CHECK_FALSE(inv.canAccept(kTool));
    CHECK(inv.add(kTool, 1) == 1);
}

TEST_CASE("move does not merge past the stack limit", "[inventory]")
{
    Inventory inv = withTools();
    inv.add(kTool, 2);
    inv.move(0, 1);
    CHECK(inv.slot(0).count == 1);
    CHECK(inv.slot(1).count == 1);
}

TEST_CASE("count and remove work across slots", "[inventory]")
{
    Inventory inv;
    inv.add(kDirt, 70); // 64 + 6
    inv.add(kStone, 2);
    CHECK(inv.count(kDirt) == 70);
    CHECK(inv.count(kStone) == 2);
    CHECK(inv.count(9) == 0);

    CHECK_FALSE(inv.remove(kDirt, 71));
    CHECK(inv.count(kDirt) == 70);

    CHECK(inv.remove(kDirt, 10)); // the last slot goes first
    CHECK(inv.slot(0).count == 60);
    CHECK(inv.slot(1).empty());
    CHECK(inv.slot(1).block == 0);
    CHECK(inv.count(kDirt) == 60);
}

TEST_CASE("clear empties the bag and keeps the stack limit", "[inventory]")
{
    Inventory inv = withTools();
    inv.add(kTool, 2);
    inv.select(3);
    const auto before = inv.version();
    inv.clear();
    CHECK(inv.slot(0).empty());
    CHECK(inv.selected() == 0);
    CHECK(inv.version() != before);
    inv.add(kTool, 2);
    CHECK(inv.slot(0).count == 1);
}

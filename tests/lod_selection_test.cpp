#include <algorithm>
#include <map>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "world_renderer/lod_selection.hpp"

using namespace ekrixi::world;
using namespace ekrixi::world_renderer;
namespace core = ekrixi::core;

namespace
{

constexpr int kRange = 40;
constexpr LodSettings kLod{.levelEnd = {4, 8, 16, 32}};
constexpr ChunkPos kViewer{.x = 3, .y = 0, .z = -5};

int distanceSq(int x, int z)
{
    const int dx = x - kViewer.x;
    const int dz = z - kViewer.z;
    return (dx * dx) + (dz * dz);
}

// The level each column is drawn at, checking none is drawn twice.
std::map<std::pair<int, int>, int> levels(const LodDraw& draw)
{
    std::map<std::pair<int, int>, int> result;
    for (const ChunkPos& column : draw.columns)
    {
        CHECK(result.emplace(std::pair{column.x, column.z}, 0).second);
    }
    for (const LodTilePos& tile : draw.tiles)
    {
        if (tile.y != 0)
        {
            continue;
        }
        const int size = 1 << tile.level;
        for (int z = tile.z * size; z < (tile.z + 1) * size; ++z)
        {
            for (int x = tile.x * size; x < (tile.x + 1) * size; ++x)
            {
                CHECK(result.emplace(std::pair{x, z}, tile.level).second);
            }
        }
    }
    return result;
}

bool everything(int /*level*/, core::I32 /*x*/, core::I32 /*z*/)
{
    return true;
}

} // namespace

TEST_CASE("the levels cover the render distance once", "[lod]")
{
    const LodSelection selection = selectLod(kViewer, kRange, kLod, 0, 8);
    const LodDraw draw = planLodDraw(selection, everything);
    CHECK(draw.columns == selection.columns);
    CHECK(draw.tiles.size() == selection.tiles.size());

    const auto drawn = levels(draw);
    for (int z = -100; z <= 100; ++z)
    {
        for (int x = -100; x <= 100; ++x)
        {
            const auto found = drawn.find({x, z});
            if (distanceSq(x, z) <= kRange * kRange)
            {
                REQUIRE(found != drawn.end());
            }
            if (distanceSq(x, z) <= 4 * 4)
            {
                CHECK(found->second == 0);
            }
            if (distanceSq(x, z) > 6 * 6 && found != drawn.end())
            {
                CHECK(found->second > 0);
            }
        }
    }
    for (const ChunkPos& column : selection.columns)
    {
        CHECK(distanceSq(column.x, column.z) <=
              fullDetailRadius(kRange, kLod) * fullDetailRadius(kRange, kLod));
    }
}

TEST_CASE("the level never gets finer further away", "[lod]")
{
    const auto drawn =
        levels(planLodDraw(selectLod(kViewer, kRange, kLod, 0, 8), everything));
    for (int direction = 0; direction < 4; ++direction)
    {
        int last = 0;
        for (int step = 0; step <= kRange; ++step)
        {
            const int x = kViewer.x + (direction == 0   ? step
                                       : direction == 1 ? -step
                                                        : 0);
            const int z = kViewer.z + (direction == 2   ? step
                                       : direction == 3 ? -step
                                                        : 0);
            const int level = drawn.at({x, z});
            CHECK(level >= last);
            last = level;
        }
    }
}

TEST_CASE("tiles stack up to the height of the world", "[lod]")
{
    CHECK(lodRows(1, 0, 8).end == 4);
    CHECK(lodRows(4, 0, 8).end == 1);
    CHECK(lodRows(2, -1, 8).first == -1);
}

TEST_CASE("without terrain LOD everything is level 0", "[lod]")
{
    LodSettings lod = kLod;
    lod.terrainLod = false;
    const LodSelection selection = selectLod(kViewer, 64, lod, 0, 8);
    CHECK(selection.tiles.empty());
    CHECK(selection.renderDistance == kMaxFullDetailDistance);
}

TEST_CASE("the cover keeps the coarse mesh until the finer ones are there",
          "[lod]")
{
    const LodSelection selection = selectLod(kViewer, kRange, kLod, 0, 8);
    // The level 1 node around the viewer, which is split.
    const core::I32 px = kViewer.x >> 1;
    const core::I32 pz = kViewer.z >> 1;
    const ChunkPos missing{.x = px * 2, .y = 0, .z = pz * 2};
    const auto isMissing = [&](int level, core::I32 x, core::I32 z)
    {
        return level == 0 && x == missing.x && z == missing.z;
    };

    SECTION("a ready parent stands in for its children")
    {
        const LodDraw draw =
            planLodDraw(selection, [&](int level, core::I32 x, core::I32 z)
                        { return !isMissing(level, x, z); });
        const auto drawn = levels(draw);
        CHECK(drawn.at({missing.x, missing.z}) == 1);
        CHECK(drawn.at({missing.x + 1, missing.z + 1}) == 1);
    }

    SECTION("without one, the children that are there are drawn")
    {
        const LodDraw draw =
            planLodDraw(selection, [&](int level, core::I32 x, core::I32 z)
                        { return level == 0 && !isMissing(level, x, z); });
        CHECK(std::ranges::find(draw.columns,
                                ChunkPos{.x = missing.x + 1, .z = missing.z}) !=
              draw.columns.end());
    }
}

TEST_CASE("a leaf that is not ready is covered by finer held meshes", "[lod]")
{
    const LodSelection selection = selectLod(kViewer, kRange, kLod, 0, 8);
    const auto leaf =
        std::ranges::find_if(selection.tiles, [](const LodTilePos& tile)
                             { return tile.level == 1; });
    REQUIRE(leaf != selection.tiles.end());

    // Only the columns under the leaf are held.
    const LodDraw draw = planLodDraw(
        selection,
        [&](int level, core::I32 x, core::I32 z)
        {
            if (level == 0 && (x >> 1) == leaf->x && (z >> 1) == leaf->z)
            {
                return true;
            }
            return level != 1 || x != leaf->x || z != leaf->z;
        });
    const auto drawn = levels(draw);
    CHECK(drawn.at({leaf->x * 2, leaf->z * 2}) == 0);
    CHECK(drawn.at({(leaf->x * 2) + 1, (leaf->z * 2) + 1}) == 0);
}

TEST_CASE("skirts are wanted where the level changes", "[lod]")
{
    const LodDraw draw{
        .columns = {{.x = 0, .y = 0, .z = 0}, {.x = 1, .y = 0, .z = 0}},
        .tiles = {{.x = -1, .y = 0, .z = 0, .level = 1}}};
    const LodCover cover(draw);
    CHECK(cover.draws(0, 1, 0));
    CHECK(cover.draws(1, -1, 0));
    CHECK_FALSE(cover.draws(1, 0, 0));

    // +X (bit 0) has a column, the other sides don't.
    CHECK(cover.skirtFaces(0, 0, 0) == 0b110010);
    CHECK(cover.skirtFaces(1, -1, 0) == 0b110011);
}

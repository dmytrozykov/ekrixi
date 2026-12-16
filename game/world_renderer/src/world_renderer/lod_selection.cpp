#include "world_renderer/lod_selection.hpp"

#include <algorithm>

#include "content/block.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::world;

namespace
{

using core::I32;
using core::I64;

// Squared distance, in chunks, from the column (viewerX, viewerZ) to the
// nearest column of the node.
I64 distanceSq(I32 viewerX, I32 viewerZ, int level, I32 x, I32 z)
{
    const auto along = [level](I32 viewer, I32 node)
    {
        const I32 first = node * (1 << level);
        const I32 last = first + (1 << level) - 1;
        return static_cast<I64>(std::clamp(viewer, first, last)) - viewer;
    };
    const I64 dx = along(viewerX, x);
    const I64 dz = along(viewerZ, z);
    return (dx * dx) + (dz * dz);
}

I64 square(int value)
{
    return static_cast<I64>(value) * value;
}

class Builder
{
public:
    Builder(LodSelection& selection, const LodSettings& lod)
        : m_selection(&selection), m_lod(&lod)
    {
    }

    // The index of the node, or -1 when it is out of range.
    // NOLINTNEXTLINE(misc-no-recursion): at most kMaxLodLevel deep
    int add(int level, I32 x, I32 z)
    {
        LodSelection& selection = *m_selection;
        const I64 distance =
            distanceSq(selection.viewerX, selection.viewerZ, level, x, z);
        if (distance > square(selection.renderDistance))
        {
            return -1;
        }

        LodNode node{.x = x, .z = z, .level = level};
        node.split =
            level > 0 &&
            distance <=
                square(m_lod->levelEnd.at(static_cast<std::size_t>(level - 1)));
        if (node.split)
        {
            for (int i = 0; i < 4; ++i)
            {
                node.children.at(static_cast<std::size_t>(i)) =
                    add(level - 1, (x * 2) + (i % 2), (z * 2) + (i / 2));
            }
        }
        else if (level == 0)
        {
            selection.columns.push_back({.x = x, .y = 0, .z = z});
        }
        else
        {
            const LodRows rows =
                lodRows(level, selection.minChunkY, selection.maxChunkY);
            for (I32 y = rows.first; y < rows.end; ++y)
            {
                selection.tiles.push_back(
                    {.x = x, .y = y, .z = z, .level = level});
            }
        }
        selection.nodes.push_back(node);
        return static_cast<int>(selection.nodes.size()) - 1;
    }

private:
    LodSelection* m_selection;
    const LodSettings* m_lod;
};

class Planner
{
public:
    Planner(const LodSelection& selection, const LodReady& ready)
        : m_selection(&selection), m_ready(&ready)
    {
    }

    // Adds what draws the node's area; false when some of it is missing.
    // NOLINTNEXTLINE(misc-no-recursion): at most kMaxLodLevel deep
    bool cover(const LodNode& node, LodDraw& draw) const
    {
        if (!node.split)
        {
            if (isReady(node.level, node.x, node.z))
            {
                add(node.level, node.x, node.z, draw);
                return true;
            }
            if (node.level > 0 && finerHeld(node.level, node.x, node.z))
            {
                addFiner(node.level, node.x, node.z, draw);
                return true;
            }
            add(node.level, node.x, node.z, draw);
            return false;
        }

        const std::size_t columns = draw.columns.size();
        const std::size_t tiles = draw.tiles.size();
        bool complete = true;
        for (const int child : node.children)
        {
            if (child >= 0)
            {
                complete = cover(m_selection->nodes.at(
                                     static_cast<std::size_t>(child)),
                                 draw) &&
                           complete;
            }
        }
        if (complete || !isReady(node.level, node.x, node.z))
        {
            return complete;
        }
        // The coarser mesh stands in for all of them.
        draw.columns.resize(columns);
        draw.tiles.resize(tiles);
        add(node.level, node.x, node.z, draw);
        return true;
    }

private:
    [[nodiscard]] bool isReady(int level, I32 x, I32 z) const
    {
        return (*m_ready)(level, x, z);
    }

    [[nodiscard]] bool inRange(int level, I32 x, I32 z) const
    {
        return distanceSq(m_selection->viewerX, m_selection->viewerZ, level, x,
                          z) <= square(m_selection->renderDistance);
    }

    // Whether the finer meshes under the node cover all of it that is in range.
    // NOLINTNEXTLINE(misc-no-recursion): at most kMaxLodLevel deep
    [[nodiscard]] bool finerHeld(int level, I32 x, I32 z) const
    {
        for (int i = 0; i < 4; ++i)
        {
            const I32 cx = (x * 2) + (i % 2);
            const I32 cz = (z * 2) + (i / 2);
            if (inRange(level - 1, cx, cz) && !isReady(level - 1, cx, cz) &&
                (level == 1 || !finerHeld(level - 1, cx, cz)))
            {
                return false;
            }
        }
        return true;
    }

    // NOLINTNEXTLINE(misc-no-recursion): at most kMaxLodLevel deep
    void addFiner(int level, I32 x, I32 z, LodDraw& draw) const
    {
        for (int i = 0; i < 4; ++i)
        {
            const I32 cx = (x * 2) + (i % 2);
            const I32 cz = (z * 2) + (i / 2);
            if (!inRange(level - 1, cx, cz))
            {
                continue;
            }
            if (isReady(level - 1, cx, cz))
            {
                add(level - 1, cx, cz, draw);
            }
            else
            {
                addFiner(level - 1, cx, cz, draw);
            }
        }
    }

    void add(int level, I32 x, I32 z, LodDraw& draw) const
    {
        if (level == 0)
        {
            draw.columns.push_back({.x = x, .y = 0, .z = z});
            return;
        }
        const LodRows rows =
            lodRows(level, m_selection->minChunkY, m_selection->maxChunkY);
        for (I32 y = rows.first; y < rows.end; ++y)
        {
            draw.tiles.push_back({.x = x, .y = y, .z = z, .level = level});
        }
    }

    const LodSelection* m_selection;
    const LodReady* m_ready;
};

} // namespace

LodRows lodRows(int level, int minChunkY, int maxChunkY)
{
    // Arithmetic shifts round down, so this floors the bottom and ceils the top
    // below zero too.
    return {.first = static_cast<I32>(minChunkY) >> level,
            .end = ((static_cast<I32>(maxChunkY) - 1) >> level) + 1};
}

LodSelection selectLod(const ChunkPos& viewer, int renderDistance,
                       const LodSettings& lod, int minChunkY, int maxChunkY)
{
    LodSelection selection;
    selection.viewerX = viewer.x;
    selection.viewerZ = viewer.z;
    selection.renderDistance =
        lod.terrainLod ? renderDistance
                       : std::min(renderDistance, kMaxFullDetailDistance);
    selection.minChunkY = minChunkY;
    selection.maxChunkY = maxChunkY;

    const int level = lod.terrainLod ? kMaxLodLevel : 0;
    const I32 range = selection.renderDistance;
    Builder builder(selection, lod);
    for (I32 z = (viewer.z - range) >> level; z <= (viewer.z + range) >> level;
         ++z)
    {
        for (I32 x = (viewer.x - range) >> level;
             x <= (viewer.x + range) >> level; ++x)
        {
            const int root = builder.add(level, x, z);
            if (root >= 0)
            {
                selection.roots.push_back(root);
            }
        }
    }
    return selection;
}

LodDraw planLodDraw(const LodSelection& selection, const LodReady& ready)
{
    LodDraw draw;
    const Planner planner(selection, ready);
    for (const int root : selection.roots)
    {
        planner.cover(selection.nodes.at(static_cast<std::size_t>(root)), draw);
    }
    return draw;
}

LodCover::LodCover(const LodDraw& draw)
{
    for (const ChunkPos& column : draw.columns)
    {
        m_squares.insert({.x = column.x, .y = 0, .z = column.z, .level = 0});
    }
    for (const LodTilePos& tile : draw.tiles)
    {
        m_squares.insert(
            {.x = tile.x, .y = 0, .z = tile.z, .level = tile.level});
    }
}

bool LodCover::draws(int level, I32 x, I32 z) const
{
    return m_squares.contains({.x = x, .y = 0, .z = z, .level = level});
}

core::U8 LodCover::skirtFaces(int level, I32 x, I32 z) const
{
    core::U8 faces = 0;
    for (const content::Face face : content::kAllFaces)
    {
        const std::array<int, 3> step = content::offset(face);
        if (content::axis(face) != 1 &&
            !draws(level, x + step.at(0), z + step.at(2)))
        {
            faces = static_cast<core::U8>(faces |
                                          (1U << static_cast<unsigned>(face)));
        }
    }
    return faces;
}

} // namespace ekrixi::world_renderer

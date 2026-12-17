#ifndef EKRIXI_WORLD_RENDERER_LOD_SELECTION_HPP
#define EKRIXI_WORLD_RENDERER_LOD_SELECTION_HPP

#include <array>
#include <functional>
#include <unordered_set>
#include <vector>

#include "core/core.hpp"
#include "world/chunk.hpp"
#include "world/lod_tile.hpp"
#include "world_renderer/lod.hpp"

namespace ekrixi::world_renderer
{

// A square of chunk columns at one level of detail: 1 << level columns wide, at
// (x, z) in squares of that size. A level 0 node is one column.
struct LodNode
{
    core::I32 x = 0;
    core::I32 z = 0;
    int level = 0;
    // Split into its four children, the ones within range: indices into
    // LodSelection::nodes, -1 for the others. A leaf otherwise.
    bool split = false;
    std::array<int, 4> children{-1, -1, -1, -1};
};

// What should be drawn around a viewer: a quadtree over the chunk columns,
// whose leaves never overlap and together cover the render distance.
struct LodSelection
{
    std::vector<LodNode> nodes;
    std::vector<int> roots;
    // The wanted level 0 columns (y is 0), and the wanted tiles.
    std::vector<world::ChunkPos> columns;
    std::vector<world::LodTilePos> tiles;
    core::I32 viewerX = 0; // the viewer's column
    core::I32 viewerZ = 0;
    int renderDistance = 0;
    int minChunkY = 0;
    int maxChunkY = 0;
};

// The tiles of level `level` that stack up to cover the chunk rows
// [minChunkY, maxChunkY): [first, end).
struct LodRows
{
    core::I32 first = 0;
    core::I32 end = 0;
};

[[nodiscard]] LodRows lodRows(int level, int minChunkY, int maxChunkY);

// Distances are those of the World: in chunks between the viewer's column and
// the nearest column of a node. A node of level k > 0 splits when that is
// within lod.levelEnd[k - 1]. Without terrain LOD everything is level 0, out to
// kMaxFullDetailDistance.
[[nodiscard]] LodSelection selectLod(const world::ChunkPos& viewer,
                                     int renderDistance, const LodSettings& lod,
                                     int minChunkY, int maxChunkY);

// Whether every mesh of a node is there: the column's chunk meshes at level 0,
// else the node's tiles.
using LodReady = std::function<bool(int level, core::I32 x, core::I32 z)>;

struct LodDraw
{
    std::vector<world::ChunkPos> columns;
    std::vector<world::LodTilePos> tiles;
};

// What to draw this frame, so that there are no holes while the levels change.
// A node whose children are not all ready keeps drawing its own, coarser mesh.
// A leaf that is not ready is covered by finer meshes that are still held, when
// all of them are there. Leaves that nothing covers are listed anyway, to draw
// whatever they have.
[[nodiscard]] LodDraw planLodDraw(const LodSelection& selection,
                                  const LodReady& ready);

// Which squares a LodDraw draws, at which level.
class LodCover
{
public:
    LodCover() = default;
    explicit LodCover(const LodDraw& draw);

    [[nodiscard]] bool draws(int level, core::I32 x, core::I32 z) const;

    // The side faces (bit per content::Face) of the square across which the
    // area is not drawn at the same level: where its skirts are needed.
    [[nodiscard]] core::U8 skirtFaces(int level, core::I32 x,
                                      core::I32 z) const;

private:
    // Squares, as tiles with y = 0.
    std::unordered_set<world::LodTilePos, world::LodTilePosHash> m_squares;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_LOD_SELECTION_HPP

#ifndef EKRIXI_WORLD_LOD_TILE_HPP
#define EKRIXI_WORLD_LOD_TILE_HPP

#include <array>
#include <cstddef>
#include <functional>
#include <vector>

#include "content/block.hpp"
#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "world/chunk.hpp"

namespace ekrixi::world
{

// A tile of far terrain at level of detail `level` covers 1 << level chunks
// along each axis, as a grid of kChunkSize^3 cells of 1 << level blocks. The
// position is in tiles of that level.
struct LodTilePos
{
    core::I32 x = 0;
    core::I32 y = 0;
    core::I32 z = 0;
    int level = 1;

    [[nodiscard]] bool operator==(const LodTilePos&) const = default;
};

struct LodTilePosHash
{
    [[nodiscard]] std::size_t operator()(const LodTilePos& pos) const
    {
        return ChunkPosHash{}({.x = pos.x, .y = pos.y, .z = pos.z}) ^
               (static_cast<std::size_t>(pos.level) * 2654435761U);
    }
};

// A tree standing in a tile: the world block at the bottom of its trunk.
struct TreeSpot
{
    core::I32 x = 0;
    core::I32 y = 0;
    core::I32 z = 0;
    int height = 0; // blocks of trunk
    content::BlockId trunk = content::kAir;

    [[nodiscard]] bool operator==(const TreeSpot&) const = default;
};

struct LodTileData
{
    // The cells, in an ordinary chunk so the chunk mesher takes them as they
    // are. The neighbours hold the apron: the one layer of cells of the same
    // level that touches each face, so borders between such tiles are culled
    // exactly.
    ChunkSnapshot cells;
    // The trees whose trunk starts in this tile.
    std::vector<TreeSpot> trees;
};

// Picks the block that stands for a cell, from the blocks in it: a solid one
// when at least half are solid (opaque cubes), else water when at least half
// are translucent, else air. Other shapes count as air. The block is the last
// one added of its kind, so blocks added from the bottom up put the top of the
// ground, like grass, on the cell.
class CellBlock
{
public:
    // `registry` must outlive the cell.
    explicit CellBlock(const content::BlockRegistry& registry)
        : m_registry(&registry)
    {
    }

    void add(content::BlockId id, int count = 1);

    [[nodiscard]] content::BlockId block() const;

private:
    const content::BlockRegistry* m_registry;
    int m_total = 0;
    int m_solid = 0;
    int m_water = 0;
    content::BlockId m_solidBlock = content::kAir;
    content::BlockId m_waterBlock = content::kAir;
};

// The cells of a tile, from a function that gives the block of cell (i, j, k).
// With `apron` it is asked for the touching layer of cells outside too (one of
// the coordinates -1 or kChunkSize).
[[nodiscard]] ChunkSnapshot
makeLodCells(const LodTilePos& position, bool apron,
             const std::function<content::BlockId(int, int, int)>& cell);

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_LOD_TILE_HPP

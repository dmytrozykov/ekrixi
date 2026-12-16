#ifndef EKRIXI_WORLD_RENDERER_LOD_HPP
#define EKRIXI_WORLD_RENDERER_LOD_HPP

#include <algorithm>
#include <array>

namespace ekrixi::world_renderer
{

// The coarsest level of detail: cells of 1 << kMaxLodLevel = 16 blocks.
constexpr int kMaxLodLevel = 4;

// The farthest, in chunks, that terrain is drawn from full-resolution chunks
// when there are no LOD tiles.
constexpr int kMaxFullDetailDistance = 16;

// "Level of detail": the terrain, trees and items.
struct LodSettings
{
    // False draws full-resolution chunks only, out to kMaxFullDetailDistance.
    bool terrainLod = true;
    // Chunks: level k (cells of 1 << k blocks) is drawn up to levelEnd[k];
    // beyond the last one, level kMaxLodLevel.
    std::array<int, kMaxLodLevel> levelEnd{6, 12, 24, 48};
    // Blocks. Trees have full crowns up to the first, simple leaves up to the
    // second, and are sprites beyond it.
    float treeSimpleDistance = 48.0F;
    float treeSpriteDistance = 128.0F;
    // Blocks. Pebbles and sticks are simpler from the first, then fade out
    // between the other two.
    float itemLowDistance = 12.0F;
    float itemFadeStart = 24.0F;
    float itemFadeEnd = 32.0F;

    [[nodiscard]] bool operator==(const LodSettings&) const = default;
};

// "Vegetation": tall grass, like the item distances above.
struct VegetationLodSettings
{
    float lowDistance = 12.0F;
    float fadeStart = 24.0F;
    float fadeEnd = 40.0F;

    [[nodiscard]] bool operator==(const VegetationLodSettings&) const = default;
};

// The view radius of the World, whose full-resolution chunks are level 0. With
// terrain LOD on it is 2 chunks wider than level 0: a level 1 tile that splits
// yields all of its columns, some of which lie beyond levelEnd[0].
[[nodiscard]] constexpr int fullDetailRadius(int renderDistance,
                                             const LodSettings& lod)
{
    return std::min(renderDistance, lod.terrainLod ? lod.levelEnd[0] + 2
                                                   : kMaxFullDetailDistance);
}

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_LOD_HPP

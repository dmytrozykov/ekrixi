#ifndef EKRIXI_WORLD_RENDERER_LOD_HPP
#define EKRIXI_WORLD_RENDERER_LOD_HPP

#include <algorithm>
#include <array>

#include "world/chunk.hpp"

namespace ekrixi::world_renderer
{

// The coarsest level of detail: cells of 1 << kMaxLodLevel = 16 blocks.
constexpr int kMaxLodLevel = 4;

// The farthest, in chunks, that terrain is drawn from full-resolution chunks
// when there are no LOD tiles.
constexpr int kMaxFullDetailDistance = 16;

// "Level of detail": how far the world is drawn, and the terrain, trees and
// items in it.
struct LodSettings
{
    // False draws full-resolution chunks only, out to kMaxFullDetailDistance.
    bool terrainLod = true;
    // How far the world is drawn around the viewer, in chunks.
    int renderDistance = 32;
    // Chunks: level k (cells of 1 << k blocks) is drawn up to levelEnd[k];
    // beyond the last one, level kMaxLodLevel.
    std::array<int, kMaxLodLevel> levelEnd{8, 12, 24, 48};
    // Blocks. Trees have crowns in the chosen leaf style up to the first, then
    // at each distance something simpler (see CrownDetail): fewer leaves,
    // textured balls, balls of fewer triangles, simple ones without branches,
    // and sprites beyond the last. LOD tiles only have sprites.
    float treeSparseDistance = 56.0F;
    float treeTextureDistance = 72.0F;
    float treeMediumDistance = 92.0F;
    float treeSimpleDistance = 128.0F;
    float treeSpriteDistance = 256.0F;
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
    float lowDistance = 24.0F;
    float fadeStart = 48.0F;
    float fadeEnd = 80.0F;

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

// How far, in chunks, anything is drawn: LOD tiles out to renderDistance, or
// full-resolution chunks out to at most kMaxFullDetailDistance.
[[nodiscard]] constexpr int drawDistance(int renderDistance,
                                         const LodSettings& lod)
{
    return lod.terrainLod ? renderDistance
                          : std::min(renderDistance, kMaxFullDetailDistance);
}

// Blocks, horizontally from the camera: the distance fog starts at `start`
// and hides everything from `end` on.
struct FogRange
{
    float start = 0.0F;
    float end = 0.0F;
};

// Fog over the outer half of what is drawn. It ends a chunk inside the edge,
// as the drawn area is centred on the camera's chunk, not on the camera.
[[nodiscard]] constexpr FogRange fogRange(int renderDistance,
                                          const LodSettings& lod)
{
    const auto end = static_cast<float>(
        (std::max(drawDistance(renderDistance, lod), 1) - 1) *
        world::kChunkSize);
    return {.start = end * 0.5F, .end = end};
}

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_LOD_HPP

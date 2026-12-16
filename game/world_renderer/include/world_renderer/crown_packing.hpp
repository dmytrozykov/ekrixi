#ifndef EKRIXI_WORLD_RENDERER_CROWN_PACKING_HPP
#define EKRIXI_WORLD_RENDERER_CROWN_PACKING_HPP

#include <array>
#include <vector>

#include "core/core.hpp"
#include "world/tree_crown.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::world;

// How the leaves of a crown are drawn. The same records serve both, so it can
// change at any time without meshing again.
enum class LeafStyle : core::U8
{
    // Each blob is one lumpy ball with a leaf texture on it.
    Texture,
    // Each blob is a smaller ball dressed in kFoliageLeaves individual leaves,
    // each of them a small, nearly round piece of geometry.
    Mesh,
};

// Leaves per blob in the Mesh style. Keep in step with LEAVES in
// shaders/vs_foliage.sc.
constexpr core::U32 kFoliageLeaves = 72;

// ---- Packed form, read by shaders/vs_branch.sc and vs_leaves.sc -----------
//
// A point is one word: x, y and z in 10 bits each, in 1/16 blocks above
// -kCrownPackOrigin, so it covers -16 to just under 48 blocks. A mesh uses
// chunk-local coordinates, which puts the whole crown of a trunk in the chunk
// within range.
//
// Branch record (kBranchWords):
//   word 0  start point
//   word 1  end point
//   word 2  bits 0..7 start radius, 8..15 end radius (1/256 blocks),
//           16..31 texture layer
//   word 3  bits 0..15 twist (65536 = a full turn)
// Blob record (kBlobWords):
//   word 0  centre point
//   word 1  bits 0..7 radius (1/32 blocks), 8..15 squash (1/255),
//           16..31 seed
//   word 2  bits 0..15 texture layer, 16..23 shade (1/255)
constexpr core::U32 kBranchWords = 4;
constexpr core::U32 kBlobWords = 3;
constexpr core::F32 kCrownPackOrigin = 16.0F;

[[nodiscard]] core::U32 packCrownPoint(const std::array<core::F32, 3>& point);
[[nodiscard]] std::array<core::F32, 3> unpackCrownPoint(core::U32 word);

// Appends the records of `crown`; layers pick the textures of branches and
// leaves in the block texture array.
void packCrown(const TreeCrown& crown, core::U16 barkLayer, core::U16 leafLayer,
               std::vector<core::U32>& branchWords,
               std::vector<core::U32>& blobWords);

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_CROWN_PACKING_HPP

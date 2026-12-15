#ifndef EKRIXI_WORLD_TREE_CROWN_HPP
#define EKRIXI_WORLD_TREE_CROWN_HPP

#include <array>
#include <vector>

#include "core/core.hpp"

namespace ekrixi::world
{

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

// The branches and leaves that grow from the top of a tree trunk. They are not
// blocks: a crown is a handful of tapered branches (hexagonal tubes, like the
// trunk) ending in lumpy, nearly round blobs of leaves, grown from a seed.
//
// The branches follow the parametric model of Weber and Penn, "Creation and
// Rendering of Realistic Trees" (1995): level 1 branches leave the trunk at
// golden-angle steps (137.5 degrees) with a down angle that is steeper higher
// up, and level 2 branches leave the outer part of those. Radii follow the pipe
// model, r_child = r_parent * (length_child / length_parent)^1.5, and every
// branch bends a little towards the light.
struct TreeCrownParams
{
    core::F64 branchStart =
        0.45; // fraction of the trunk below the first branch
    core::F64 branchLength = 2.8;  // blocks, level 1
    core::F64 downAngleMin = 35.0; // degrees from straight up, at the top
    core::F64 downAngleMax = 70.0; // and at the lowest branch
    core::F64 childRatio = 0.55;   // level 2 length / level 1 length
    core::F64 blobRadius = 1.4;    // blocks
    core::F64 upwardCurve = 0.25;  // bend towards +Y per segment
    int minBranches = 3;
    int maxBranches = 6;
    int maxChildren = 2; // level 2 branches per level 1 branch
};

// How far from the trunk everything stays, in blocks: sideways, and above the
// top of the trunk. Meshes use it to know how far a crown reaches.
constexpr core::F32 kCrownReachSide = 6.0F;
constexpr core::F32 kCrownReachUp = 8.0F;

// One straight, tapered piece of branch. Positions are in the units of
// whatever the crown was grown in (chunk-local blocks for meshes).
struct BranchSegment
{
    std::array<core::F32, 3> start{};
    std::array<core::F32, 3> end{};
    core::F32 startRadius = 0.0F;
    core::F32 endRadius = 0.0F;
    core::U16 twist = 0; // turns the hexagon, so branches don't all line up
};

// A lumpy ball of leaves. The mesh is made by the vertex shader from these
// numbers (see shaders/vs_leaves.sc).
struct LeafBlob
{
    std::array<core::F32, 3> centre{};
    core::F32 radius = 0.0F;
    core::F32 squash = 1.0F; // height / width, 0.5 to 1
    core::F32 shade = 1.0F;  // 0 to 1: lower in the crown is darker
    core::U16 seed = 0;      // decides the lumps
};

struct TreeCrown
{
    std::vector<BranchSegment> branches;
    std::vector<LeafBlob> blobs;
};

// Grows the crown of a trunk whose lowest block's centre column is at (base[0],
// base[2]) and whose bottom is at base[1], `height` blocks tall. The same
// arguments always give the same crown.
[[nodiscard]] TreeCrown growCrown(core::U64 seed,
                                  const std::array<core::F32, 3>& base,
                                  int height, const TreeCrownParams& params);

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

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_TREE_CROWN_HPP

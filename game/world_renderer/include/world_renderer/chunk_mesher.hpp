#ifndef EKRIXI_WORLD_RENDERER_CHUNK_MESHER_HPP
#define EKRIXI_WORLD_RENDERER_CHUNK_MESHER_HPP

#include <array>
#include <vector>

#include "content/block.hpp"
#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "world/chunk.hpp"
#include "world/tree_crown.hpp"
#include "world_renderer/crown_packing.hpp"

namespace ekrixi::world_renderer
{

// A chunk is drawn from one packed record per quad, kQuadWords 32-bit words
// each, which the chunk vertex shader (shaders/vs_chunk.sc) expands into four
// corners. Keep the two in step. Coordinates are in the quad's face space: it
// lies in layer `slice` along the face normal and spans `width` x `height`
// blocks from (`col`, `row`) along the face's u and v axes (see FaceAxes in
// chunk_mesher.cpp).
//
//   word 0   bits  0..4   col
//            bits  5..9   row
//            bits 10..14  slice
//            bits 15..19  width - 1
//            bits 20..24  height - 1
//            bits 25..27  face (the Face enum)
//   word 1   bits  0..15  layer in the block texture array
//            bits 16..18  level of detail: every coordinate and size above is
//                         in cells of 1 << level blocks (see LodTilePos)
//
// The rest of the bits are free for per-quad data such as light.
constexpr core::U32 kQuadWords = 2;

// Blocks that are not cubes (hexagonal tree trunks, see BlockShape) skip the
// greedy mesher: each vertical run of one such block inside the chunk is a
// single record of kHexWords words, which the hex vertex shader
// (shaders/vs_hex.sc) expands into a prism standing in the cells of the run.
// Keep the two in step.
//
//   word 0   bits  0..4   x of the lowest block of the run
//            bits  5..9   y
//            bits 10..14  z
//            bits 15..19  blocks in the run - 1
//            bit  20      draw the top cap
//            bit  21      draw the bottom cap
//   word 1   bits  0..15  layer of the six sides (the block's east texture)
//            bits 16..31  layer of the top cap
//   word 2   bits  0..15  layer of the bottom cap
constexpr core::U32 kHexWords = 3;

// Props (pebbles, sticks, tall grass, see isProp) are one record of kPropWords
// words each, expanded by shaders/prop.sh into a small shape standing in the
// cell. Keep the two in step.
//
//   word 0   bits  0..4   x of the cell
//            bits  5..9   y
//            bits 10..14  z
//            bits 15..16  kind: 0 pebble, 1 stick, 2 grass
//            bits 17..31  variant: random bits that shape this one, from the
//                         position of the cell so a chunk meshed again looks
//                         the same
//   word 1   bits  0..15  layer of its texture (the block's east texture)
constexpr core::U32 kPropWords = 2;

// The chunks that touch this one, indexed by Face (byFace[PosX] is the chunk
// at +X). nullptr means "nothing loaded there", which is treated as air so the
// faces along that border are drawn.
struct ChunkNeighbours
{
    std::array<const world::Chunk*, content::kFaceCount> byFace{};
    // Faces whose missing neighbour is the closed edge of the world rather
    // than unloaded space (e.g. the underside of the lowest chunk): nothing
    // can ever be seen through them, so no faces are drawn along that border.
    std::array<bool, content::kFaceCount> sealed{};
};

struct ChunkMeshData
{
    // kQuadWords words per quad. The quads of one face direction are
    // contiguous, in Face order: faceQuads says how many each has.
    std::vector<core::U32> quadData;
    // Quads of quadData per Face.
    std::array<core::U32, content::kFaceCount> faceQuads{};
    // Skirts: opaque side faces hidden only by an opaque block of the
    // neighbouring chunk, laid out like quadData and faceQuads (the Y faces
    // have none). Drawn where the neighbour across a side is not drawn at the
    // same level of detail, to close the cracks between the two.
    std::vector<core::U32> skirtQuadData;
    std::array<core::U32, content::kFaceCount> skirtFaceQuads{};
    // The same for translucent blocks (water), drawn in a later pass.
    std::vector<core::U32> translucentQuadData;
    // kHexWords words per vertical run of a hexagonal block, drawn in the
    // opaque pass.
    std::vector<core::U32> hexData;
    // The same for the trunks of trees (blocks with a crown), which far away
    // are replaced by sprites.
    std::vector<core::U32> trunkHexData;
    // Runs in hexData and trunkHexData.
    core::U32 hexRuns = 0;
    // kPropWords words per pebble or stick, drawn in the opaque pass.
    std::vector<core::U32> propData;
    // Props in propData.
    core::U32 props = 0;
    // The same for tall grass.
    std::vector<core::U32> grassData;
    core::U32 grass = 0;
    // The branches and leaf blobs that grow from the top of tree trunks:
    // kBranchWords and kBlobWords words per record, see crown_packing.hpp.
    std::vector<core::U32> branchData;
    std::vector<core::U32> blobData;
    // Trunks that have a crown in this chunk.
    core::U32 crowns = 0;
    // kTreeWords words per crown: the whole tree as a sprite.
    std::vector<core::U32> treeData;
    // Block faces that are seen, before greedy merging.
    core::U32 visibleFaces = 0;
    // Quads emitted after greedy merging, of both lists.
    core::U32 quads = 0;
};

// The faces of the chunk at `position` that a viewer at (x, y, z) can see from
// outside it: bit `Face` is set unless the viewer is behind that face's plane,
// where it faces away. The viewer standing on a plane, or inside the chunk,
// sees both faces of that axis.
[[nodiscard]] core::U8 facesSeenFrom(const world::ChunkPos& position,
                                     core::F32 x, core::F32 y, core::F32 z);

// A stretch of consecutive quads of a chunk's quadData.
struct QuadRun
{
    core::U32 first = 0;
    core::U32 count = 0;
};

// The quads to draw to show the faces in `seen` (bit per Face, see
// facesSeenFrom), merged into as few runs as the layout allows: at most three.
struct QuadRuns
{
    std::array<QuadRun, content::kFaceCount / 2> runs{};
    core::U32 size = 0;
};

[[nodiscard]] QuadRuns
faceRuns(const std::array<core::U32, content::kFaceCount>& faceQuads,
         core::U8 seen);

// Builds the mesh of one chunk on the CPU (no bgfx calls, safe on any thread):
//
//   1. Culling: finds the block faces that touch a see-through cell (air or
//      water, see BlockRegistry::isOpaque), looking at those cells rather than
//      at every block, and at the neighbouring chunks along the borders. Faces
//      between two blocks of the same see-through type (water in water) are
//      culled as well. Buried faces never reach the mesh.
//   2. Greedy meshing: merges coplanar visible faces with the same texture into
//      the largest rectangles it can find.
//
// The top of a column of a block with a "crown" (see BlockRegistry) also
// produces the branches and leaves of its tree, grown from the position of the
// trunk, so a chunk meshed again gives the same crown. The crown belongs to the
// chunk that holds the top of the trunk and may reach into the ones around it,
// by up to kCrownReachSide and kCrownReachUp blocks.
//
// Blocks that aren't cubes never produce quads and don't hide the faces of
// their neighbours; they produce hexData (trunks) or propData and grassData
// (props) instead.
//
// `lod` is the level of detail of the chunk's cells, written into each quad.
//
// The quads wind so that the front face is clockwise seen from outside, so
// render with BGFX_STATE_CULL_CCW.
ChunkMeshData meshChunk(const world::Chunk& chunk,
                        const ChunkNeighbours& neighbours,
                        const content::BlockRegistry& registry,
                        const world::TreeCrownParams& crown = {}, int lod = 0);

// A clump of leaves, in world coordinates.
struct LeafSpot
{
    std::array<core::F32, 3> centre{};
    core::F32 radius = 0.0F;
};

// The clumps of leaves in the blobData of the mesh of the chunk at `position`.
[[nodiscard]] std::vector<LeafSpot> leafSpots(const ChunkMeshData& mesh,
                                              const world::ChunkPos& position);

// The mesh of a whole tree on its own: `height` blocks of `trunk` standing on
// the origin cell (0, 0, 0), plus `crown` (grown with its base at
// {0.5, 0, 0.5}) if the block has one. Drawn with any model matrix, this is a
// tree that has been cut loose from the world.
[[nodiscard]] ChunkMeshData meshTree(const content::BlockRegistry& registry,
                                     content::BlockId trunk, int height,
                                     const world::TreeCrown& crown);

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_CHUNK_MESHER_HPP

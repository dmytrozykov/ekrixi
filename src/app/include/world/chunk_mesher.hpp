#ifndef EKRIXI_WORLD_CHUNK_MESHER_HPP
#define EKRIXI_WORLD_CHUNK_MESHER_HPP

#include <array>
#include <vector>

#include "core/core.hpp"
#include "world/block.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/tree_crown.hpp"

namespace ekrixi::world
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
// words each, expanded by shaders/vs_prop.sc into a small shape standing in the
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
    std::array<const Chunk*, kFaceCount> byFace{};
    // Faces whose missing neighbour is the closed edge of the world rather
    // than unloaded space (e.g. the underside of the lowest chunk): nothing
    // can ever be seen through them, so no faces are drawn along that border.
    std::array<bool, kFaceCount> sealed{};
};

struct ChunkMeshData
{
    // kQuadWords words per quad.
    std::vector<core::U32> quadData;
    // The same for translucent blocks (water), drawn in a later pass.
    std::vector<core::U32> translucentQuadData;
    // kHexWords words per vertical run of a hexagonal block, drawn in the
    // opaque pass.
    std::vector<core::U32> hexData;
    // Runs in hexData.
    core::U32 hexRuns = 0;
    // kPropWords words per prop, drawn in the opaque pass.
    std::vector<core::U32> propData;
    // Props in propData.
    core::U32 props = 0;
    // The branches and leaf blobs that grow from the top of tree trunks:
    // kBranchWords and kBlobWords words per record, see tree_crown.hpp.
    std::vector<core::U32> branchData;
    std::vector<core::U32> blobData;
    // Trunks that have a crown in this chunk.
    core::U32 crowns = 0;
    // Block faces that are seen, before greedy merging.
    core::U32 visibleFaces = 0;
    // Quads emitted after greedy merging, of both lists.
    core::U32 quads = 0;
};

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
// their neighbours; they produce hexData (trunks) or propData (props) instead.
//
// The quads wind so that the front face is clockwise seen from outside, so
// render with BGFX_STATE_CULL_CCW.
ChunkMeshData meshChunk(const Chunk& chunk, const ChunkNeighbours& neighbours,
                        const BlockRegistry& registry,
                        const TreeCrownParams& crown = {});

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_MESHER_HPP

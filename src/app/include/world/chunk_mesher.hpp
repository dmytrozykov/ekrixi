#ifndef EKRIXI_WORLD_CHUNK_MESHER_HPP
#define EKRIXI_WORLD_CHUNK_MESHER_HPP

#include <array>
#include <vector>

#include "core/core.hpp"
#include "world/block.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"

namespace ekrixi::world
{

struct ChunkVertex
{
    // Chunk-local position, 0..kChunkSize.
    core::F32 x, y, z;
    // u, v tile once per block, so they run 0..width / 0..height of a merged
    // quad. layer indexes the block texture array.
    core::F32 u, v, layer;
    // Per-face shade, 0xAABBGGRR.
    core::U32 abgr;
};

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
    std::vector<ChunkVertex> vertices;
    std::vector<core::U32> indices;
    // Block faces that are seen, before greedy merging.
    core::U32 visibleFaces = 0;
    // Quads emitted after greedy merging.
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
// Triangles wind so that the front face is clockwise seen from outside, so
// render with BGFX_STATE_CULL_CCW.
ChunkMeshData meshChunk(const Chunk& chunk, const ChunkNeighbours& neighbours,
                        const BlockRegistry& registry);

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_MESHER_HPP

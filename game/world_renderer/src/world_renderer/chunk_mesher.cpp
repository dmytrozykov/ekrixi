#include "world_renderer/chunk_mesher.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <optional>

#include "world/noise.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::U16;
using core::U32;

constexpr int kN = kChunkSize;

// For each face, a bit per block: set when that face is seen. Indexed
// [face][slice][row], where slice is the coordinate along the face normal, row
// the coordinate along the face's v axis and bit the coordinate along its u
// axis (see FaceAxes). The greedy pass consumes bits as it emits quads.
using VisibleMasks =
    std::array<U32, static_cast<std::size_t>(kFaceCount) * kN * kN>;

// Which block coordinate (0 = x, 1 = y, 2 = z) plays which role for a face.
// "u" is the direction quads grow in first (a bit in the mask), "v" the second
// (a row in the mask). On side faces v is always Y, so textures can run
// top-to-bottom.
struct FaceAxes
{
    int n; // normal
    int u;
    int v;
};

constexpr FaceAxes axesFor(Face face)
{
    switch (axis(face))
    {
    case 0:
        return {.n = 0, .u = 2, .v = 1};
    case 1:
        return {.n = 1, .u = 0, .v = 2};
    default:
        return {.n = 2, .u = 0, .v = 1};
    }
}

std::size_t maskIndex(Face face, int slice, int row)
{
    return (((static_cast<std::size_t>(face) * kN) +
             static_cast<std::size_t>(slice)) *
            kN) +
           static_cast<std::size_t>(row);
}

void markVisible(VisibleMasks& visible, Face face,
                 const std::array<int, 3>& pos)
{
    const FaceAxes ax = axesFor(face);
    visible.at(maskIndex(face, pos.at(static_cast<std::size_t>(ax.n)),
                         pos.at(static_cast<std::size_t>(ax.v)))) |=
        1U << static_cast<unsigned>(pos.at(static_cast<std::size_t>(ax.u)));
}

// A block's face is seen when the cell it looks at is see-through and is not
// the same block (two water blocks hide the faces between them).
bool faceSeen(BlockId block, BlockId across, const BlockRegistry& registry)
{
    return block != kAir && registry.shape(block) == BlockShape::Cube &&
           across != block && !registry.isOpaque(across);
}

// Interior faces: look at the see-through cells only. A block with only opaque
// blocks around it is never visited, and every block that touches a
// see-through cell gets its face marked from that side.
void findInteriorFaces(const Chunk& chunk, const BlockRegistry& registry,
                       VisibleMasks& visible)
{
    for (int y = 0; y < kN; ++y)
    {
        for (int z = 0; z < kN; ++z)
        {
            for (int x = 0; x < kN; ++x)
            {
                const BlockId cell = chunk.get(x, y, z);
                if (registry.isOpaque(cell))
                {
                    continue;
                }

                for (const Face toward : kAllFaces)
                {
                    const std::array<int, 3> step = offset(toward);
                    const std::array<int, 3> nb = {
                        x + step.at(0), y + step.at(1), z + step.at(2)};
                    if (Chunk::inBounds(nb.at(0), nb.at(1), nb.at(2)) &&
                        faceSeen(chunk.get(nb.at(0), nb.at(1), nb.at(2)), cell,
                                 registry))
                    {
                        // The block's face that looks back at this cell.
                        markVisible(visible, opposite(toward), nb);
                    }
                }
            }
        }
    }
}

// Whether a side face is hidden only by the neighbouring chunk: an opaque block
// looks at an opaque one across the border.
bool skirtFace(Face face, BlockId block, BlockId beyond,
               const BlockRegistry& registry)
{
    return axis(face) != 1 && registry.isOpaque(block) &&
           registry.isOpaque(beyond);
}

// The block of `chunk` at `pos`, air if there is no chunk.
BlockId blockAt(const Chunk* chunk, const std::array<int, 3>& pos)
{
    return chunk == nullptr ? kAir
                            : chunk->get(pos.at(0), pos.at(1), pos.at(2));
}

// Border faces: a block on the edge of the chunk shows its outer face when the
// cell across the border (in the neighbour chunk) is see-through.
void findBorderFaces(const Chunk& chunk, const ChunkNeighbours& neighbours,
                     const BlockRegistry& registry, VisibleMasks& visible,
                     VisibleMasks& skirts)
{
    for (const Face face : kAllFaces)
    {
        const FaceAxes ax = axesFor(face);
        const Chunk* other =
            neighbours.byFace.at(static_cast<std::size_t>(face));
        const bool sealed =
            neighbours.sealed.at(static_cast<std::size_t>(face));
        if (other == nullptr && sealed)
        {
            continue;
        }
        const int inner = isPositive(face) ? kN - 1 : 0;
        const int outer = kN - 1 - inner;

        std::array<int, 3> pos{};
        std::array<int, 3> across{};
        pos.at(static_cast<std::size_t>(ax.n)) = inner;
        across.at(static_cast<std::size_t>(ax.n)) = outer;

        for (int row = 0; row < kN; ++row)
        {
            for (int bit = 0; bit < kN; ++bit)
            {
                pos.at(static_cast<std::size_t>(ax.u)) = bit;
                pos.at(static_cast<std::size_t>(ax.v)) = row;
                const BlockId block =
                    chunk.get(pos.at(0), pos.at(1), pos.at(2));
                if (block == kAir || registry.shape(block) != BlockShape::Cube)
                {
                    continue;
                }

                across.at(static_cast<std::size_t>(ax.u)) = bit;
                across.at(static_cast<std::size_t>(ax.v)) = row;
                const BlockId beyond = blockAt(other, across);
                if (other == nullptr || faceSeen(block, beyond, registry))
                {
                    markVisible(visible, face, pos);
                }
                else if (skirtFace(face, block, beyond, registry))
                {
                    markVisible(skirts, face, pos);
                }
            }
        }
    }
}

struct QuadSpec
{
    Face face;
    int slice; // block layer along the normal
    int col;   // first block along u
    int row;   // first block along v
    int width; // blocks along u
    int height;
    U16 layer;
};

// The record is described at kQuadWords. Its fields are 5 bits wide, enough
// for 32 blocks.
static_assert(kChunkSize == 32, "quad fields hold 5 bits of block coordinate");

// Where the quads of one pass of the greedy mesher go.
struct QuadOutput
{
    std::vector<U32>* opaque;
    std::array<U32, kFaceCount>* faceQuads;
    std::vector<U32>* translucent;
    U32* quads; // counted here
    int lod;
};

void emitQuad(const QuadOutput& output, const QuadSpec& quad, bool translucent)
{
    const auto field = [](int value, unsigned shift)
    {
        return static_cast<U32>(value) << shift;
    };

    std::vector<U32>& out = translucent ? *output.translucent : *output.opaque;
    out.push_back(field(quad.col, 0) | field(quad.row, 5) |
                  field(quad.slice, 10) | field(quad.width - 1, 15) |
                  field(quad.height - 1, 20) |
                  field(static_cast<int>(quad.face), 25));
    out.push_back(static_cast<U32>(quad.layer) | field(output.lod, 16));
    if (!translucent)
    {
        ++output.faceQuads->at(static_cast<std::size_t>(quad.face));
    }
    ++*output.quads;
}

// Greedy merge of one face direction: for each slice, repeatedly take the first
// set bit, grow it along u while the texture matches, then along v while the
// whole span matches, and emit the rectangle.
class FaceMesher
{
public:
    FaceMesher(const Chunk& chunk, const BlockRegistry& registry, Face face,
               VisibleMasks& visible, const QuadOutput& output)
        : m_chunk(&chunk),
          m_registry(&registry),
          m_face(face),
          m_axes(axesFor(face)),
          m_visible(&visible),
          m_output(output)
    {
    }

    void run()
    {
        for (int slice = 0; slice < kN; ++slice)
        {
            for (int row = 0; row < kN; ++row)
            {
                meshRow(slice, row);
            }
        }
    }

private:
    [[nodiscard]] U32& mask(int slice, int row)
    {
        return m_visible->at(maskIndex(m_face, slice, row));
    }

    [[nodiscard]] U16 layerAt(int slice, int col, int row) const
    {
        std::array<int, 3> pos{};
        pos.at(static_cast<std::size_t>(m_axes.n)) = slice;
        pos.at(static_cast<std::size_t>(m_axes.u)) = col;
        pos.at(static_cast<std::size_t>(m_axes.v)) = row;
        return m_registry->faceLayer(
            m_chunk->get(pos.at(0), pos.at(1), pos.at(2)), m_face);
    }

    // Blocks from `col` along u that are still visible and share `layer`.
    [[nodiscard]] int growWidth(int slice, int row, int col, U16 layer)
    {
        const U32 bits = mask(slice, row);
        int width = 1;
        while (col + width < kN &&
               (bits & (1U << static_cast<unsigned>(col + width))) != 0U &&
               layerAt(slice, col + width, row) == layer)
        {
            ++width;
        }
        return width;
    }

    // Rows below `row` that are visible and share `layer` across the span.
    [[nodiscard]] int growHeight(int slice, int row, int col, int width,
                                 U16 layer, U32 span)
    {
        int height = 1;
        while (row + height < kN &&
               (mask(slice, row + height) & span) == span &&
               rowMatches(slice, row + height, col, width, layer))
        {
            ++height;
        }
        return height;
    }

    [[nodiscard]] bool rowMatches(int slice, int row, int col, int width,
                                  U16 layer) const
    {
        for (int c = col; c < col + width; ++c)
        {
            if (layerAt(slice, c, row) != layer)
            {
                return false;
            }
        }
        return true;
    }

    void meshRow(int slice, int row)
    {
        while (mask(slice, row) != 0U)
        {
            const int col = std::countr_zero(mask(slice, row));
            const U16 layer = layerAt(slice, col, row);
            const int width = growWidth(slice, row, col, layer);

            // `width` consecutive bits starting at `col`.
            const U32 run =
                width == kN ? ~0U : (1U << static_cast<unsigned>(width)) - 1U;
            const U32 span = run << static_cast<unsigned>(col);

            const int height = growHeight(slice, row, col, width, layer, span);
            for (int r = row; r < row + height; ++r)
            {
                mask(slice, r) &= ~span;
            }

            // Opaque and translucent blocks never share a layer, so a merged
            // quad is all one kind.
            std::array<int, 3> pos{};
            pos.at(static_cast<std::size_t>(m_axes.n)) = slice;
            pos.at(static_cast<std::size_t>(m_axes.u)) = col;
            pos.at(static_cast<std::size_t>(m_axes.v)) = row;
            const bool translucent = m_registry->isTranslucent(
                m_chunk->get(pos.at(0), pos.at(1), pos.at(2)));

            emitQuad(m_output,
                     {.face = m_face,
                      .slice = slice,
                      .col = col,
                      .row = row,
                      .width = width,
                      .height = height,
                      .layer = layer},
                     translucent);
        }
    }

    const Chunk* m_chunk;
    const BlockRegistry* m_registry;
    Face m_face;
    FaceAxes m_axes;
    VisibleMasks* m_visible;
    QuadOutput m_output;
};

// ---- Hexagonal blocks -----------------------------------------------------

// A cap is seen unless the cell beyond it is an opaque cube or the same block
// (the prism goes on there).
bool capSeen(BlockId block, BlockId beyond, const BlockRegistry& registry)
{
    return beyond != block && !registry.isOpaque(beyond);
}

// Whether the cap of a run of `block` at column (x, z), whose lowest or highest
// block (for NegY or PosY) is at `y`, is seen.
bool capSeen(const Chunk& chunk, const ChunkNeighbours& neighbours,
             const BlockRegistry& registry, BlockId block,
             const std::array<int, 3>& end, Face face)
{
    const int beyond = end.at(1) + (face == Face::PosY ? 1 : -1);
    if (Chunk::inBounds(end.at(0), beyond, end.at(2)))
    {
        return capSeen(block, chunk.get(end.at(0), beyond, end.at(2)),
                       registry);
    }
    const Chunk* other = neighbours.byFace.at(static_cast<std::size_t>(face));
    if (other == nullptr)
    {
        return !neighbours.sealed.at(static_cast<std::size_t>(face));
    }
    const int across = face == Face::PosY ? 0 : kN - 1;
    return capSeen(block, other->get(end.at(0), across, end.at(2)), registry);
}

void emitHexRun(ChunkMeshData& mesh, std::vector<U32>& out,
                const BlockRegistry& registry, BlockId block,
                const std::array<int, 3>& first, int height, bool topCap,
                bool bottomCap)
{
    const auto field = [](int value, unsigned shift)
    {
        return static_cast<U32>(value) << shift;
    };
    out.push_back(field(first.at(0), 0) | field(first.at(1), 5) |
                  field(first.at(2), 10) | field(height - 1, 15) |
                  (topCap ? 1U << 20U : 0U) | (bottomCap ? 1U << 21U : 0U));
    out.push_back(
        static_cast<U32>(registry.faceLayer(block, Face::PosX)) |
        (static_cast<U32>(registry.faceLayer(block, Face::PosY)) << 16U));
    out.push_back(registry.faceLayer(block, Face::NegY));
    ++mesh.hexRuns;
}

// The block in the cell above or below `end`, air if that chunk isn't there.
BlockId cellBeyond(const Chunk& chunk, const ChunkNeighbours& neighbours,
                   const std::array<int, 3>& end, Face face)
{
    const int beyond = end.at(1) + (face == Face::PosY ? 1 : -1);
    if (Chunk::inBounds(end.at(0), beyond, end.at(2)))
    {
        return chunk.get(end.at(0), beyond, end.at(2));
    }
    const Chunk* other = neighbours.byFace.at(static_cast<std::size_t>(face));
    if (other == nullptr)
    {
        return kAir;
    }
    return other->get(end.at(0), face == Face::PosY ? 0 : kN - 1, end.at(2));
}

// Grows the crown of the trunk whose run of `block` in column (x, z) goes from
// `first` up to, not including, `end` in this chunk, if the trunk stops there.
void growTrunkCrown(ChunkMeshData& mesh, const Chunk& chunk,
                    const ChunkNeighbours& neighbours,
                    const BlockRegistry& registry,
                    const TreeCrownParams& params, BlockId block,
                    const std::array<int, 3>& first, int end)
{
    const std::optional<BlockRegistry::CrownLayers> layers =
        registry.crown(block);
    const int x = first.at(0);
    const int z = first.at(2);
    if (!layers ||
        cellBeyond(chunk, neighbours, {x, end - 1, z}, Face::PosY) == block)
    {
        return;
    }

    // The trunk may start in the chunk below.
    int below = 0;
    const Chunk* lower =
        neighbours.byFace.at(static_cast<std::size_t>(Face::NegY));
    if (first.at(1) == 0 && lower != nullptr)
    {
        while (below < kN && lower->get(x, kN - 1 - below, z) == block)
        {
            ++below;
        }
    }

    const ChunkPos& at = chunk.position();
    const core::U64 seed =
        crownSeed((at.x * kN) + x, (at.y * kN) + end - 1, (at.z * kN) + z);
    const TreeCrown crown =
        growCrown(seed,
                  {static_cast<core::F32>(x) + 0.5F,
                   static_cast<core::F32>(first.at(1) - below),
                   static_cast<core::F32>(z) + 0.5F},
                  (end - first.at(1)) + below, params);
    packCrown(crown, layers->bark, layers->leaves, mesh.branchData,
              mesh.blobData);
    packTreeSprite(crown, {x, first.at(1) - below, z},
                   (end - first.at(1)) + below, layers->bark, layers->leaves,
                   mesh.treeData);
    ++mesh.crowns;
}

// One record per vertical run of the same hexagonal block.
void findHexRuns(const Chunk& chunk, const ChunkNeighbours& neighbours,
                 const BlockRegistry& registry, const TreeCrownParams& crown,
                 ChunkMeshData& mesh)
{
    for (int z = 0; z < kN; ++z)
    {
        for (int x = 0; x < kN; ++x)
        {
            int y = 0;
            while (y < kN)
            {
                const BlockId block = chunk.get(x, y, z);
                if (registry.shape(block) != BlockShape::HexPrism)
                {
                    ++y;
                    continue;
                }
                const int first = y;
                while (y < kN && chunk.get(x, y, z) == block)
                {
                    ++y;
                }
                emitHexRun(mesh,
                           registry.crown(block) ? mesh.trunkHexData
                                                 : mesh.hexData,
                           registry, block, {x, first, z}, y - first,
                           capSeen(chunk, neighbours, registry, block,
                                   {x, y - 1, z}, Face::PosY),
                           capSeen(chunk, neighbours, registry, block,
                                   {x, first, z}, Face::NegY));
                growTrunkCrown(mesh, chunk, neighbours, registry, crown, block,
                               {x, first, z}, y);
            }
        }
    }
}

// ---- Props ----------------------------------------------------------------

constexpr core::U64 kPropSalt = 0x9A5E1D3C7B4F2E68ULL;

core::U32 propKind(BlockShape shape)
{
    switch (shape)
    {
    case BlockShape::Stick:
        return 1U;
    case BlockShape::Grass:
        return 2U;
    default:
        return 0U;
    }
}

void findProps(const Chunk& chunk, const BlockRegistry& registry,
               ChunkMeshData& mesh)
{
    const ChunkPos& at = chunk.position();
    for (int y = 0; y < kN; ++y)
    {
        for (int z = 0; z < kN; ++z)
        {
            for (int x = 0; x < kN; ++x)
            {
                const BlockId block = chunk.get(x, y, z);
                if (!registry.isProp(block))
                {
                    continue;
                }
                const core::U64 hash = hashColumn(
                    mix64(static_cast<core::U64>((at.y * kN) + y) ^ kPropSalt),
                    (at.x * kN) + x, (at.z * kN) + z);
                const auto variant = static_cast<U32>(hash >> 40U) & 0x7FFFU;
                const bool grass = registry.shape(block) == BlockShape::Grass;
                std::vector<U32>& out = grass ? mesh.grassData : mesh.propData;
                out.push_back(static_cast<U32>(x) |
                              (static_cast<U32>(y) << 5U) |
                              (static_cast<U32>(z) << 10U) |
                              (propKind(registry.shape(block)) << 15U) |
                              (variant << 17U));
                out.push_back(registry.faceLayer(block, Face::PosX));
                ++(grass ? mesh.grass : mesh.props);
            }
        }
    }
}

} // namespace

core::U8 facesSeenFrom(const ChunkPos& position, core::F32 x, core::F32 y,
                       core::F32 z)
{
    const std::array<core::F32, 3> viewer = {x, y, z};
    const std::array<core::I32, 3> cell = {position.x, position.y, position.z};
    core::U8 seen = 0;
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        const auto low = static_cast<core::F32>(cell.at(axis) * kChunkSize);
        const core::F32 high = low + static_cast<core::F32>(kChunkSize);
        // Face order is +axis, -axis for each axis, see Face.
        if (viewer.at(axis) >= low)
        {
            seen |= static_cast<core::U8>(1U << (axis * 2));
        }
        if (viewer.at(axis) <= high)
        {
            seen |= static_cast<core::U8>(1U << (axis * 2 + 1));
        }
    }
    return seen;
}

QuadRuns faceRuns(const std::array<core::U32, kFaceCount>& faceQuads,
                  core::U8 seen)
{
    QuadRuns result;
    core::U32 offset = 0;
    for (std::size_t face = 0; face < faceQuads.size(); ++face)
    {
        const core::U32 count = faceQuads.at(face);
        if ((seen & (1U << face)) != 0 && count != 0)
        {
            if (result.size != 0 &&
                result.runs.at(result.size - 1).first +
                        result.runs.at(result.size - 1).count ==
                    offset)
            {
                result.runs.at(result.size - 1).count += count;
            }
            else
            {
                result.runs.at(result.size++) = {.first = offset,
                                                 .count = count};
            }
        }
        offset += count;
    }
    return result;
}

ChunkMeshData meshChunk(const Chunk& chunk, const ChunkNeighbours& neighbours,
                        const BlockRegistry& registry,
                        const TreeCrownParams& crown, int lod)
{
    ChunkMeshData mesh;
    if (chunk.isEmpty())
    {
        return mesh;
    }

    // Nothing inside a single-block chunk is seen: its blocks only touch each
    // other.
    VisibleMasks visible{};
    if (!chunk.isUniform())
    {
        findInteriorFaces(chunk, registry, visible);
    }
    VisibleMasks skirts{};
    findBorderFaces(chunk, neighbours, registry, visible, skirts);

    for (const U32 bits : visible)
    {
        mesh.visibleFaces += static_cast<U32>(std::popcount(bits));
    }

    U32 skirtQuads = 0; // not counted in mesh.quads
    const QuadOutput faces{.opaque = &mesh.quadData,
                           .faceQuads = &mesh.faceQuads,
                           .translucent = &mesh.translucentQuadData,
                           .quads = &mesh.quads,
                           .lod = lod};
    const QuadOutput hidden{.opaque = &mesh.skirtQuadData,
                            .faceQuads = &mesh.skirtFaceQuads,
                            .translucent = &mesh.translucentQuadData,
                            .quads = &skirtQuads,
                            .lod = lod};
    for (const Face face : kAllFaces)
    {
        FaceMesher(chunk, registry, face, visible, faces).run();
        FaceMesher(chunk, registry, face, skirts, hidden).run();
    }

    if (!chunk.isUniform() ||
        registry.shape(chunk.get(0, 0, 0)) == BlockShape::HexPrism)
    {
        findHexRuns(chunk, neighbours, registry, crown, mesh);
    }
    if (!chunk.isUniform() || registry.isProp(chunk.get(0, 0, 0)))
    {
        findProps(chunk, registry, mesh);
    }
    return mesh;
}

std::vector<LeafSpot> leafSpots(const ChunkMeshData& mesh,
                                const ChunkPos& position)
{
    std::vector<LeafSpot> spots;
    spots.reserve(mesh.blobData.size() / kBlobWords);
    for (std::size_t i = 0; i + kBlobWords <= mesh.blobData.size();
         i += kBlobWords)
    {
        std::array<core::F32, 3> centre = unpackCrownPoint(mesh.blobData.at(i));
        centre.at(0) += static_cast<core::F32>(position.x * kN);
        centre.at(1) += static_cast<core::F32>(position.y * kN);
        centre.at(2) += static_cast<core::F32>(position.z * kN);
        spots.push_back(
            {.centre = centre,
             .radius = static_cast<core::F32>(mesh.blobData.at(i + 1) & 255U) /
                       32.0F});
    }
    return spots;
}

ChunkMeshData meshTree(const BlockRegistry& registry, BlockId trunk, int height,
                       const TreeCrown& crown)
{
    ChunkMeshData mesh;
    if (height < 1)
    {
        return mesh;
    }
    // A run record holds at most kN blocks.
    for (int first = 0; first < height; first += kN)
    {
        const int run = std::min(kN, height - first);
        emitHexRun(mesh, mesh.hexData, registry, trunk, {0, first, 0}, run,
                   first + run == height, first == 0);
    }
    if (const auto layers = registry.crown(trunk))
    {
        packCrown(crown, layers->bark, layers->leaves, mesh.branchData,
                  mesh.blobData);
        ++mesh.crowns;
    }
    return mesh;
}

} // namespace ekrixi::world_renderer

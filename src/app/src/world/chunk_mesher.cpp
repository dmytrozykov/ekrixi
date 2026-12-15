#include "world/chunk_mesher.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>

namespace ekrixi::world
{

namespace
{

using core::F32;
using core::U16;
using core::U32;
using core::U8;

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
    return block != kAir && across != block && !registry.isOpaque(across);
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

// Border faces: a block on the edge of the chunk shows its outer face when the
// cell across the border (in the neighbour chunk) is see-through.
void findBorderFaces(const Chunk& chunk, const ChunkNeighbours& neighbours,
                     const BlockRegistry& registry, VisibleMasks& visible)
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
                if (block == kAir)
                {
                    continue;
                }

                across.at(static_cast<std::size_t>(ax.u)) = bit;
                across.at(static_cast<std::size_t>(ax.v)) = row;
                if (other == nullptr ||
                    faceSeen(
                        block,
                        other->get(across.at(0), across.at(1), across.at(2)),
                        registry))
                {
                    markVisible(visible, face, pos);
                }
            }
        }
    }
}

// Shade baked into the vertices so faces read as 3D without a lighting pass.
U32 faceColor(Face face)
{
    U32 shade = 0;
    switch (axis(face))
    {
    case 0:
        shade = 204; // 0.8
        break;
    case 1:
        shade = isPositive(face) ? 255U : 128U;
        break;
    default:
        shade = 179; // 0.7
        break;
    }
    return 0xff000000U | (shade << 16U) | (shade << 8U) | shade;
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

void emitQuad(ChunkMeshData& mesh, const QuadSpec& quad)
{
    const FaceAxes ax = axesFor(quad.face);
    const bool positive = isPositive(quad.face);
    const auto base = static_cast<U32>(mesh.vertices.size());
    const U32 color = faceColor(quad.face);

    // Seen from outside with Y up, +Z and -X faces would have u running right
    // to left, so flip u there to keep the textures from being mirrored.
    const bool flipU = quad.face == Face::PosZ || quad.face == Face::NegX;
    const bool sideFace = ax.v == 1;

    // Corners in (u, v) order: (0,0) (1,0) (1,1) (0,1).
    constexpr std::array<std::array<int, 2>, 4> kCorners = {
        {{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
    for (const auto& corner : kCorners)
    {
        std::array<F32, 3> pos{};
        pos.at(static_cast<std::size_t>(ax.n)) =
            static_cast<F32>(quad.slice + (positive ? 1 : 0));
        pos.at(static_cast<std::size_t>(ax.u)) =
            static_cast<F32>(quad.col + (corner.at(0) * quad.width));
        pos.at(static_cast<std::size_t>(ax.v)) =
            static_cast<F32>(quad.row + (corner.at(1) * quad.height));

        const int uStep = flipU ? 1 - corner.at(0) : corner.at(0);
        const int vStep = sideFace ? 1 - corner.at(1) : corner.at(1);
        mesh.vertices.push_back(ChunkVertex{
            .x = pos.at(0),
            .y = pos.at(1),
            .z = pos.at(2),
            .u = static_cast<F32>(uStep * quad.width),
            .v = static_cast<F32>(vStep * quad.height),
            .layer = static_cast<F32>(quad.layer),
            .abgr = color,
        });
    }

    // The (u, v, n) axes form a right-handed triple when v follows u in x -> y
    // -> z order. The triangle (0, 1, 2) then has its cross-product normal
    // along +n, which is outward for positive faces; the other faces take the
    // opposite order.
    const bool rightHanded = ax.v == (ax.u + 1) % 3;
    constexpr std::array<U32, 6> kForward = {0, 1, 2, 0, 2, 3};
    constexpr std::array<U32, 6> kBackward = {0, 2, 1, 0, 3, 2};
    for (const U32 i : rightHanded == positive ? kForward : kBackward)
    {
        mesh.indices.push_back(base + i);
    }

    ++mesh.quads;
}

// Greedy merge of one face direction: for each slice, repeatedly take the first
// set bit, grow it along u while the texture matches, then along v while the
// whole span matches, and emit the rectangle.
class FaceMesher
{
public:
    FaceMesher(const Chunk& chunk, const BlockRegistry& registry, Face face,
               VisibleMasks& visible, ChunkMeshData& mesh)
        : m_chunk(&chunk),
          m_registry(&registry),
          m_face(face),
          m_axes(axesFor(face)),
          m_visible(&visible),
          m_mesh(&mesh)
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

            emitQuad(*m_mesh, {.face = m_face,
                               .slice = slice,
                               .col = col,
                               .row = row,
                               .width = width,
                               .height = height,
                               .layer = layer});
        }
    }

    const Chunk* m_chunk;
    const BlockRegistry* m_registry;
    Face m_face;
    FaceAxes m_axes;
    VisibleMasks* m_visible;
    ChunkMeshData* m_mesh;
};

} // namespace

ChunkMeshData meshChunk(const Chunk& chunk, const ChunkNeighbours& neighbours,
                        const BlockRegistry& registry)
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
    findBorderFaces(chunk, neighbours, registry, visible);

    for (const U32 bits : visible)
    {
        mesh.visibleFaces += static_cast<U32>(std::popcount(bits));
    }

    for (const Face face : kAllFaces)
    {
        FaceMesher(chunk, registry, face, visible, mesh).run();
    }
    return mesh;
}

} // namespace ekrixi::world

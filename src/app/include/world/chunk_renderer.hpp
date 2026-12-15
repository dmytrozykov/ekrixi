#ifndef EKRIXI_WORLD_CHUNK_RENDERER_HPP
#define EKRIXI_WORLD_CHUNK_RENDERER_HPP

#include <array>
#include <span>
#include <unordered_map>
#include <vector>

#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"

namespace ekrixi::world
{

// Draws chunks: keeps one range of packed quads per chunk, all in one shared
// BufferPool, plus the shader, block texture array and material they all
// share. The chunk shader pulls the corners of every quad from that buffer, so
// chunks have no vertex or index buffers. It is the world's side of the render
// module and the only place that knows how a chunk is drawn.
//
// Must be created after the render::Renderer and destroyed before it.
class ChunkRenderer
{
public:
    ChunkRenderer() = default;
    ~ChunkRenderer() = default;

    ChunkRenderer(const ChunkRenderer&) = delete;
    ChunkRenderer& operator=(const ChunkRenderer&) = delete;
    ChunkRenderer(ChunkRenderer&&) = delete;
    ChunkRenderer& operator=(ChunkRenderer&&) = delete;

    // Builds the chunk shader and the block texture array (layer 0 is the
    // "missing texture" checker, layer i + 1 is registry.textureNames()[i]).
    // Returns false, and logs why, if either can't be created or the device
    // can't run pulled draws.
    bool init(const BlockRegistry& registry);

    // Where the water is, for the tint of everything seen through it.
    struct WaterView
    {
        // Y of the water surface; water fills everything below it. A very low
        // value means no water.
        core::F32 level = kNoWater;
        bx::Vec3 camera{0.0F, 0.0F, 0.0F};
    };

    static constexpr core::F32 kNoWater = -1.0e9F;
    // How far water is drawn below the top of its block. Keep in step with
    // CHUNK_Y_OFFSET in shaders/vs_water.sc.
    static constexpr core::F32 kWaterSurfaceDrop = 0.125F;

    // Call once a frame before draw().
    void setWater(const WaterView& water);

    // How leaves are drawn from now on; takes effect at the next draw().
    void setLeafStyle(LeafStyle style) { m_leafStyle = style; }

    // Whether draw() skips the opaque quads that face away from the viewer
    // of each chunk (see facesSeenFrom). Takes effect at the next draw().
    void setFaceCulling(bool enabled) { m_faceCulling = enabled; }

    [[nodiscard]] LeafStyle leafStyle() const { return m_leafStyle; }

    // Replaces the GPU quads of the chunk at `position`. An empty mesh
    // removes them.
    void upload(const ChunkPos& position, const ChunkMeshData& data);

    void remove(const ChunkPos& position);

    // Drops every chunk's quads.
    void clear();

    // Submits the chunk meshes inside `frustum` to the renderer's current
    // frame: all the opaque quads, then the water of the chunks farthest from
    // `viewer` first, so it blends correctly. Returns how many chunks were
    // submitted.
    std::size_t draw(render::Renderer& renderer, const render::Frustum& frustum,
                     const bx::Vec3& viewer) const;

    // Draws a cube of block type `block`, `scale` blocks wide, centred on
    // `position` and turned by the unit quaternion `rotation` (x y z w), in
    // the renderer's current frame. Same shader and textures as the chunks. A
    // block with a "sprite" (see BlockRegistry) is its icon extruded into a
    // thick flat item instead: every opaque pixel of the picture is a little
    // box, so the sides are the colours of the picture's edge, carried back.
    // Does nothing for air or an unknown block. Call after draw().
    void drawCube(render::Renderer& renderer, BlockId block,
                  const std::array<core::F32, 3>& position,
                  const std::array<core::F32, 4>& rotation,
                  core::F32 scale) const;

    // Trees that have been cut loose and are falling: each is a mesh of its
    // own (see meshTree), drawn with a model matrix (column-major, 16 floats)
    // that moves it from where it stood. `id` is the caller's.
    void uploadTree(core::U32 id, const ChunkMeshData& data);
    void removeTree(core::U32 id);
    void clearTrees();
    // Call after draw(), in the same frame.
    void drawTree(render::Renderer& renderer, core::U32 id,
                  const std::array<core::F32, 16>& model) const;

    // Draws crack picture `stage` (0 to kCrackStages - 1, see
    // gameplay/break_progress.hpp) over the block at world block coordinates
    // (x, y, z), slightly larger than the block. Call after draw().
    void drawCrack(render::Renderer& renderer, core::I32 x, core::I32 y,
                   core::I32 z, int stage) const;

    // Number of crack pictures: assets/textures/blocks/crack_<stage>.png.
    static constexpr int kCrackStages = 10;

    // The pieces of broken blocks, for render::ParticleSystem::draw: a small
    // irregular shape that shows a patch of the block's texture rather than all
    // of it, unit-sized. `debrisMesh` picks the one for a block type and a
    // shape (any value; it counts around kDebrisShapes). Meshes of air are
    // empty and draw nothing.
    [[nodiscard]] std::span<const render::Mesh> debrisMeshes() const
    {
        return m_debris;
    }

    [[nodiscard]] const render::Material& debrisMaterial() const
    {
        return m_debrisMaterial;
    }

    [[nodiscard]] static core::U32 debrisMesh(BlockId block, core::U8 shape);

    // Different shapes of debris made per block.
    static constexpr std::size_t kDebrisShapes = 8;

    [[nodiscard]] std::size_t meshCount() const { return m_meshes.size(); }

private:
    struct ChunkMesh;
    // Fills the GPU buffers of `mesh` with `data`; false if one fails.
    bool uploadMesh(ChunkMesh& mesh, const ChunkMeshData& data);
    // Makes the debris meshes of every block type.
    bool buildDebris(const BlockRegistry& registry);
    // Makes the extruded pictures of the blocks with a "sprite".
    bool buildSprites(const BlockRegistry& registry);

    // Declared so that, destroyed in reverse order, the material goes before
    // the shader and texture it refers to, and the quads before their pool.
    render::Shader m_shader;
    render::Shader m_waterShader;
    render::Shader m_hexShader;
    render::Shader m_propShader;
    render::Shader m_branchShader;
    render::Shader m_leavesShader;
    render::Shader m_leafCoreShader;
    render::Shader m_foliageShader;
    render::Shader m_crackShader;
    render::Shader m_debrisShader;
    render::Texture m_textures;
    render::Material m_material;
    render::Material m_waterMaterial;
    render::Material m_hexMaterial;
    render::Material m_propMaterial;
    render::Material m_branchMaterial;
    render::Material m_leavesMaterial;
    render::Material m_leafCoreMaterial;
    render::Material m_foliageMaterial;
    render::Material m_crackMaterial;
    render::Material m_debrisMaterial;
    render::BufferPool m_pool;
    LeafStyle m_leafStyle = LeafStyle::Texture;
    bool m_faceCulling = true;

    struct ChunkMesh
    {
        render::PooledBuffer opaque;
        // Quads of `opaque` per Face, see ChunkMeshData::faceQuads.
        std::array<core::U32, kFaceCount> faceQuads{};
        render::PooledBuffer translucent;
        // Hexagonal blocks (kHexWords words per run).
        render::PooledBuffer hex;
        // Pebbles, sticks and tall grass (kPropWords words per prop).
        render::PooledBuffer props;
        // Branches and leaf blobs of tree crowns (kBranchWords and kBlobWords
        // words per record). Their crowns can reach out of the chunk.
        render::PooledBuffer branches;
        render::PooledBuffer blobs;
    };

    std::unordered_map<ChunkPos, ChunkMesh, ChunkPosHash> m_meshes;
    // Falling trees, by id.
    std::unordered_map<core::U32, ChunkMesh> m_trees;
    // The six faces of a one-block cube per block type, indexed by BlockId.
    std::vector<render::PooledBuffer> m_cubes;
    // Per BlockId: the extruded picture drawCube draws for a block with a
    // "sprite"; empty for the others.
    std::vector<render::Mesh> m_sprites;
    // One cube per crack picture.
    std::vector<render::PooledBuffer> m_crackCubes;
    // kDebrisShapes meshes per block type, at debrisMesh(block, shape).
    std::vector<render::Mesh> m_debris;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_CHUNK_RENDERER_HPP

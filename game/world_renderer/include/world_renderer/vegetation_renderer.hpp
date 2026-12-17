#ifndef EKRIXI_WORLD_RENDERER_VEGETATION_RENDERER_HPP
#define EKRIXI_WORLD_RENDERER_VEGETATION_RENDERER_HPP

#include <array>
#include <span>
#include <unordered_map>

#include "core/core.hpp"
#include "render/render.hpp"
#include "world_renderer/chunk_mesher.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// The crowns of one mesh to draw.
struct CrownDraw
{
    const render::PooledBuffer* branches = nullptr;
    const render::PooledBuffer* blobs = nullptr;
    render::Mat4 model;
};

// How much of a crown is drawn, from near to far.
enum class CrownDetail : core::U8
{
    // In the chosen LeafStyle.
    Full,
    // In the Mesh style, fewer and bigger leaves; otherwise as Full.
    Sparse,
    // As LeafStyle::Texture, whatever the chosen one.
    Textured,
    // Textured, with balls of fewer triangles.
    Medium,
    // No branches, and balls of few triangles.
    Simple,
};

constexpr std::size_t kCrownDetails = 5;

// The tree sprites of one mesh to draw.
struct SpriteDraw
{
    const render::PooledBuffer* trees = nullptr;
    render::Mat4 model;
};

// Draws tree crowns (branches and leaves), and keeps the meshes of the trees
// that have been cut loose and are falling.
class VegetationRenderer
{
public:
    // `resources` must outlive the renderer.
    explicit VegetationRenderer(WorldRenderResources& resources)
        : m_resources(&resources)
    {
    }

    ~VegetationRenderer() = default;

    VegetationRenderer(const VegetationRenderer&) = delete;
    VegetationRenderer& operator=(const VegetationRenderer&) = delete;
    VegetationRenderer(VegetationRenderer&&) = delete;
    VegetationRenderer& operator=(VegetationRenderer&&) = delete;

    bool init();

    // Call once a frame before drawing.
    void setWater(const WaterView& water);

    // How leaves are drawn from now on; takes effect at the next draw.
    void setLeafStyle(LeafStyle style) { m_leafStyle = style; }

    [[nodiscard]] LeafStyle leafStyle() const { return m_leafStyle; }

    // Submits all the branches, then all the leaves, so that the renderer keeps
    // its bindings between meshes.
    void drawCrowns(render::Renderer& renderer,
                    std::span<const CrownDraw> crowns,
                    CrownDetail detail = CrownDetail::Full) const;

    // Submits far trees, see packTreeSprite.
    void drawTreeSprites(render::Renderer& renderer,
                         std::span<const SpriteDraw> sprites) const;

    // Trees that have been cut loose and are falling: each is a mesh of its
    // own (see meshTree), drawn with a model matrix (column-major, 16 floats)
    // that moves it from where it stood. `id` is the caller's.
    void uploadTree(core::U32 id, const ChunkMeshData& data);
    void removeTree(core::U32 id);
    void clearTrees();
    // Call after ChunkRenderer::draw(), in the same frame.
    void drawTree(render::Renderer& renderer, core::U32 id,
                  const std::array<core::F32, 16>& model) const;

private:
    struct TreeMesh
    {
        render::PooledBuffer hex;
        render::PooledBuffer branches;
        render::PooledBuffer blobs;
    };

    WorldRenderResources* m_resources;

    // Declared so that the materials go before the shaders.
    render::Shader m_branchShader;
    render::Shader m_leavesShader;
    render::Shader m_leafCoreShader;
    render::Shader m_foliageShader;
    render::Shader m_sparseFoliageShader;
    render::Shader m_mediumLeavesShader;
    render::Shader m_simpleLeavesShader;
    render::Shader m_spriteShader;
    render::Material m_hexMaterial;
    render::Material m_branchMaterial;
    render::Material m_leavesMaterial;
    render::Material m_leafCoreMaterial;
    render::Material m_foliageMaterial;
    render::Material m_sparseFoliageMaterial;
    render::Material m_mediumLeavesMaterial;
    render::Material m_simpleLeavesMaterial;
    render::Material m_spriteMaterial;
    LeafStyle m_leafStyle = LeafStyle::Texture;

    // Falling trees, by id.
    std::unordered_map<core::U32, TreeMesh> m_trees;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_VEGETATION_RENDERER_HPP

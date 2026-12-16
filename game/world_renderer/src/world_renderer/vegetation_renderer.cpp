#include "world_renderer/vegetation_renderer.hpp"

#include <SDL3/SDL.h>

#include "world_renderer/world_shaders.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

namespace
{

using core::F32;
using core::U32;

// Must match shaders/vs_branch.sc (a prism like the hexagonal blocks) and
// shaders/vs_leaves.sc (72 triangles, or their 216 edges).
constexpr render::PullLayout kBranchLayout = {
    .wordsPerItem = kBranchWords, .triangleVertices = 60, .lineVertices = 120};
constexpr render::PullLayout kBlobLayout = {
    .wordsPerItem = kBlobWords, .triangleVertices = 216, .lineVertices = 432};
// shaders/vs_foliage.sc: the same records, as kFoliageLeaves hexagonal leaves
// of 4 triangles each, or their 12 edges.
constexpr render::PullLayout kFoliageLayout = {
    .wordsPerItem = kBlobWords,
    .triangleVertices = kFoliageLeaves * 12,
    .lineVertices = kFoliageLeaves * 24};
// shaders/vs_leaves_simple.sc (8 triangles) and vs_tree_sprite.sc (a quad).
constexpr render::PullLayout kSimpleBlobLayout = {
    .wordsPerItem = kBlobWords, .triangleVertices = 24, .lineVertices = 48};
constexpr render::PullLayout kTreeLayout = {
    .wordsPerItem = kTreeWords, .triangleVertices = 6, .lineVertices = 12};

} // namespace

bool VegetationRenderer::init()
{
    m_branchShader = render::Shader::load(worldShaders(), "branch");
    m_leavesShader = render::Shader::load(worldShaders(), "leaves");
    m_leafCoreShader = render::Shader::load(worldShaders(), "leafcore");
    m_foliageShader = render::Shader::load(worldShaders(), "foliage");
    m_simpleLeavesShader =
        render::Shader::load(worldShaders(), "leaves_simple");
    m_spriteShader = render::Shader::load(worldShaders(), "tree_sprite");
    if (!m_branchShader.valid() || !m_leavesShader.valid() ||
        !m_leafCoreShader.valid() || !m_foliageShader.valid() ||
        !m_simpleLeavesShader.valid() || !m_spriteShader.valid())
    {
        return false;
    }

    const render::Texture& textures = m_resources->textures();
    // The trunks, branches and leaves are closed, so they are seen from
    // outside.
    m_hexMaterial = render::Material(m_resources->hexShader());
    m_hexMaterial.setTexture("s_texColor", textures);
    m_hexMaterial.setState({.cull = render::CullMode::Back});
    m_branchMaterial = render::Material(m_branchShader);
    m_branchMaterial.setTexture("s_texColor", textures);
    m_branchMaterial.setState({.cull = render::CullMode::Back});
    m_leavesMaterial = render::Material(m_leavesShader);
    m_leavesMaterial.setTexture("s_texColor", textures);
    m_leavesMaterial.setState({.cull = render::CullMode::Back});
    m_leafCoreMaterial = render::Material(m_leafCoreShader);
    m_leafCoreMaterial.setTexture("s_texColor", textures);
    m_leafCoreMaterial.setState({.cull = render::CullMode::Back});
    // Single leaves are flat, and seen from both sides.
    m_foliageMaterial = render::Material(m_foliageShader);
    m_foliageMaterial.setTexture("s_texColor", textures);
    m_foliageMaterial.setState({.cull = render::CullMode::None});
    m_simpleLeavesMaterial = render::Material(m_simpleLeavesShader);
    m_simpleLeavesMaterial.setTexture("s_texColor", textures);
    m_simpleLeavesMaterial.setState({.cull = render::CullMode::Back});
    m_spriteMaterial = render::Material(m_spriteShader);
    m_spriteMaterial.setTexture("s_texColor", textures);
    m_spriteMaterial.setState({.cull = render::CullMode::None});
    return true;
}

void VegetationRenderer::setWater(const WaterView& water)
{
    const render::Vec4 value = waterUniform(water);
    m_hexMaterial.setVector("u_water", value);
    m_branchMaterial.setVector("u_water", value);
    m_leavesMaterial.setVector("u_water", value);
    m_leafCoreMaterial.setVector("u_water", value);
    m_foliageMaterial.setVector("u_water", value);
    m_simpleLeavesMaterial.setVector("u_water", value);
    m_spriteMaterial.setVector("u_water", value);
}

void VegetationRenderer::drawCrowns(render::Renderer& renderer,
                                    std::span<const CrownDraw> crowns,
                                    bool simple) const
{
    if (simple)
    {
        for (const CrownDraw& crown : crowns)
        {
            renderer.drawPulled(*crown.blobs, kSimpleBlobLayout,
                                m_simpleLeavesMaterial, crown.model);
        }
        return;
    }
    for (const CrownDraw& crown : crowns)
    {
        renderer.drawPulled(*crown.branches, kBranchLayout, m_branchMaterial,
                            crown.model);
    }
    const auto drawBlobs =
        [&](const render::PullLayout& layout, const render::Material& material)
    {
        for (const CrownDraw& crown : crowns)
        {
            renderer.drawPulled(*crown.blobs, layout, material, crown.model);
        }
    };
    if (m_leafStyle == LeafStyle::Mesh)
    {
        drawBlobs(kBlobLayout, m_leafCoreMaterial);
        drawBlobs(kFoliageLayout, m_foliageMaterial);
    }
    else
    {
        drawBlobs(kBlobLayout, m_leavesMaterial);
    }
}

void VegetationRenderer::drawTreeSprites(
    render::Renderer& renderer, std::span<const SpriteDraw> sprites) const
{
    for (const SpriteDraw& sprite : sprites)
    {
        renderer.drawPulled(*sprite.trees, kTreeLayout, m_spriteMaterial,
                            sprite.model);
    }
}

void VegetationRenderer::uploadTree(U32 id, const ChunkMeshData& data)
{
    TreeMesh& mesh = m_trees[id];
    render::BufferPool& pool = m_resources->pool();
    if (!pool.upload(mesh.hex, data.hexData) ||
        !pool.upload(mesh.branches, data.branchData) ||
        !pool.upload(mesh.blobs, data.blobData))
    {
        SDL_Log("Failed to upload the mesh of tree %u", id);
        removeTree(id);
    }
}

void VegetationRenderer::removeTree(U32 id)
{
    m_trees.erase(id);
}

void VegetationRenderer::clearTrees()
{
    m_trees.clear();
}

void VegetationRenderer::drawTree(render::Renderer& renderer, U32 id,
                                  const std::array<F32, 16>& model) const
{
    const auto found = m_trees.find(id);
    if (found == m_trees.end())
    {
        return;
    }
    const TreeMesh& mesh = found->second;
    const render::Mat4 matrix{.m = model};
    renderer.drawPulled(mesh.hex, kHexLayout, m_hexMaterial, matrix);
    const std::array<CrownDraw, 1> crown = {
        {{.branches = &mesh.branches, .blobs = &mesh.blobs, .model = matrix}}};
    drawCrowns(renderer, crown);
}

} // namespace ekrixi::world_renderer

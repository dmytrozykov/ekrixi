#ifndef EKRIXI_WORLD_RENDERER_BLOCK_RENDERER_HPP
#define EKRIXI_WORLD_RENDERER_BLOCK_RENDERER_HPP

#include <array>
#include <vector>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "render/render.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// Draws single blocks: the cube or sprite of a dropped item, and the cracks
// over a block being broken.
class BlockRenderer
{
public:
    // Both must outlive the renderer.
    BlockRenderer(const content::BlockRegistry& registry,
                  WorldRenderResources& resources)
        : m_registry(&registry), m_resources(&resources)
    {
    }

    ~BlockRenderer() = default;

    BlockRenderer(const BlockRenderer&) = delete;
    BlockRenderer& operator=(const BlockRenderer&) = delete;
    BlockRenderer(BlockRenderer&&) = delete;
    BlockRenderer& operator=(BlockRenderer&&) = delete;

    bool init();

    // Call once a frame before drawing.
    void setWater(const WaterView& water);

    // Draws a cube of block type `block`, `scale` blocks wide, centred on
    // `position` and turned by the unit quaternion `rotation` (x y z w), in
    // the renderer's current frame. Same shader and textures as the chunks. A
    // block with a "sprite" (see BlockRegistry) is its icon extruded into a
    // thick flat item instead: every opaque pixel of the picture is a little
    // box, so the sides are the colours of the picture's edge, carried back.
    // Does nothing for air or an unknown block. Call after
    // ChunkRenderer::draw().
    void drawCube(render::Renderer& renderer, content::BlockId block,
                  const std::array<core::F32, 3>& position,
                  const std::array<core::F32, 4>& rotation,
                  core::F32 scale) const;

    // Draws crack picture `stage` (0 to kCrackStages - 1, see
    // gameplay/break_progress.hpp) over the block at world block coordinates
    // (x, y, z), slightly larger than the block. Call after
    // ChunkRenderer::draw().
    void drawCrack(render::Renderer& renderer, core::I32 x, core::I32 y,
                   core::I32 z, int stage) const;

    static constexpr int kCrackStages = WorldRenderResources::kCrackStages;

private:
    // Makes the extruded pictures of the blocks with a "sprite".
    bool buildSprites();

    const content::BlockRegistry* m_registry;
    WorldRenderResources* m_resources;

    // Declared so that the materials go before the shader.
    render::Shader m_crackShader;
    render::Material m_cubeMaterial;
    render::Material m_spriteMaterial;
    render::Material m_crackMaterial;

    // The six faces of a one-block cube per block type, indexed by BlockId.
    std::vector<render::PooledBuffer> m_cubes;
    // Per BlockId: the extruded picture drawCube draws for a block with a
    // "sprite"; empty for the others.
    std::vector<render::Mesh> m_sprites;
    // One cube per crack picture.
    std::vector<render::PooledBuffer> m_crackCubes;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_BLOCK_RENDERER_HPP

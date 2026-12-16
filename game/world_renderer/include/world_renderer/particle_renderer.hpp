#ifndef EKRIXI_WORLD_RENDERER_PARTICLE_RENDERER_HPP
#define EKRIXI_WORLD_RENDERER_PARTICLE_RENDERER_HPP

#include <vector>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "render/render.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// Draws particles as the pieces of broken blocks: small irregular shapes that
// show a patch of a block's texture rather than all of it, unit-sized.
class ParticleRenderer
{
public:
    // Both must outlive the renderer.
    ParticleRenderer(const content::BlockRegistry& registry,
                     const WorldRenderResources& resources)
        : m_registry(&registry), m_resources(&resources)
    {
    }

    ~ParticleRenderer() = default;

    ParticleRenderer(const ParticleRenderer&) = delete;
    ParticleRenderer& operator=(const ParticleRenderer&) = delete;
    ParticleRenderer(ParticleRenderer&&) = delete;
    ParticleRenderer& operator=(ParticleRenderer&&) = delete;

    bool init();

    // Call once a frame before draw().
    void setWater(const WaterView& water);

    // Submits `particles`, whose meshes are numbers from debrisMesh(), to the
    // renderer's current frame.
    void draw(render::Renderer& renderer,
              const render::ParticleSystem& particles) const
    {
        particles.draw(renderer, m_debris, m_material);
    }

    // The mesh of a particle of `block` with a shape (any value; it counts
    // around kDebrisShapes). Meshes of air are empty and draw nothing.
    [[nodiscard]] static core::U32 debrisMesh(content::BlockId block,
                                              core::U8 shape);

    // Different shapes of debris made per block.
    static constexpr std::size_t kDebrisShapes = 8;

private:
    // Makes the debris meshes of every block type.
    bool buildDebris();

    const content::BlockRegistry* m_registry;
    const WorldRenderResources* m_resources;
    render::Material m_material;
    // kDebrisShapes meshes per block type, at debrisMesh(block, shape).
    std::vector<render::Mesh> m_debris;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_PARTICLE_RENDERER_HPP

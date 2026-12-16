#ifndef EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP
#define EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP

#include "content/block_registry.hpp"
#include "jobs/job_system.hpp"
#include "world_renderer/block_renderer.hpp"
#include "world_renderer/chunk_renderer.hpp"
#include "world_renderer/particle_renderer.hpp"
#include "world_renderer/terrain_lod_renderer.hpp"
#include "world_renderer/vegetation_renderer.hpp"
#include "world_renderer/world_render_resources.hpp"

namespace ekrixi::world_renderer
{

// Owns the renderers of the world and what they share. Drawing goes through
// the renderers themselves.
//
// Must be created after the render::Renderer and destroyed before it.
class WorldRenderSystem
{
public:
    // `jobs` must outlive the system, and `registry` the last job `jobs` runs.
    WorldRenderSystem(const content::BlockRegistry& registry,
                      jobs::JobSystem& jobs)
        : m_registry(&registry),
          m_vegetation(m_resources),
          m_chunks(registry, jobs, m_resources, m_vegetation),
          m_terrain(registry, jobs, m_resources, m_vegetation),
          m_blocks(registry, m_resources),
          m_particles(registry, m_resources)
    {
    }

    ~WorldRenderSystem() = default;

    WorldRenderSystem(const WorldRenderSystem&) = delete;
    WorldRenderSystem& operator=(const WorldRenderSystem&) = delete;
    WorldRenderSystem(WorldRenderSystem&&) = delete;
    WorldRenderSystem& operator=(WorldRenderSystem&&) = delete;

    // Initialises the shared resources and every renderer. Returns false, and
    // logs why, if one fails.
    bool init();

    // Drops everything of the current world, for a new one (or none) whose
    // trees grow with `crown`.
    void reset(const world::TreeCrownParams& crown = {});

    // Call once a frame before drawing.
    void setWater(const WaterView& water);

    [[nodiscard]] ChunkRenderer& chunks() { return m_chunks; }

    [[nodiscard]] TerrainLodRenderer& terrain() { return m_terrain; }

    [[nodiscard]] VegetationRenderer& vegetation() { return m_vegetation; }

    [[nodiscard]] BlockRenderer& blocks() { return m_blocks; }

    [[nodiscard]] ParticleRenderer& particles() { return m_particles; }

private:
    const content::BlockRegistry* m_registry;

    // Declared so that, destroyed in reverse order, every material and buffer
    // goes before the shaders, texture and pool it refers to.
    WorldRenderResources m_resources;
    VegetationRenderer m_vegetation;
    ChunkRenderer m_chunks;
    TerrainLodRenderer m_terrain;
    BlockRenderer m_blocks;
    ParticleRenderer m_particles;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_WORLD_RENDER_SYSTEM_HPP

#include "world_renderer/world_render_system.hpp"

namespace ekrixi::world_renderer
{

using namespace ekrixi::content;
using namespace ekrixi::world;

bool WorldRenderSystem::init()
{
    if (!m_resources.init(*m_registry) || !m_vegetation.init() ||
        !m_chunks.init() || !m_terrain.init() || !m_blocks.init() ||
        !m_particles.init())
    {
        return false;
    }
    setWater({});
    return true;
}

void WorldRenderSystem::reset(const TreeCrownParams& crown)
{
    m_chunks.reset(crown);
    m_terrain.reset(crown);
    m_vegetation.clearTrees();
}

void WorldRenderSystem::setWater(const WaterView& water)
{
    m_chunks.setWater(water);
    m_terrain.setWater(water);
    m_vegetation.setWater(water);
    m_blocks.setWater(water);
    m_particles.setWater(water);
}

} // namespace ekrixi::world_renderer

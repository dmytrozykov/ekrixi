#ifndef EKRIXI_WORLD_EFFECTS_HPP
#define EKRIXI_WORLD_EFFECTS_HPP

#include <random>
#include <utility>
#include <vector>

#include <bx/math.h>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "gameplay/drop_world.hpp"
#include "gameplay/inventory.hpp"
#include "gameplay/tree_fall.hpp"
#include "player/player.hpp"
#include "render/render.hpp"
#include "settings/settings.hpp"
#include "world/world.hpp"
#include "world/world_setup.hpp"
#include "world_renderer/world_render_system.hpp"

namespace ekrixi
{

// What moves in the world besides the player: dropped items, debris, drifting
// leaves and falling trees.
class WorldEffects
{
public:
    // All four must outlive the effects.
    WorldEffects(const content::BlockRegistry& blocks,
                 world_renderer::WorldRenderSystem& worldRender,
                 const ParticleQuality& quality,
                 const world::WorldSetup& setup);

    // Advances everything by `dt` seconds.
    void update(core::F32 dt, const world::World& world,
                const bx::Vec3& camera);
    // Picks up the dropped items the player touches.
    void collectDrops(const player::Player& player,
                      gameplay::Inventory& inventory);
    // Uploads the meshes of the trees felled since the last call. Call once a
    // frame before draw().
    void uploadPending();
    void draw(render::Renderer& renderer);
    void clear();

    // Throws out what breaking `block` with `held` gives, if the chance says
    // so.
    void spawnDrop(content::BlockId block, const gameplay::Cell& cell,
                   content::BlockId held);
    // Throws the pieces of the block that just broke in `cell` out of it.
    void spawnDebris(content::BlockId block, const gameplay::Cell& cell);
    // Tips over `trunk`, whose blocks the caller has removed, as one piece away
    // from `eye`. `cell` is where it was chopped.
    void fellTree(const gameplay::Trunk& trunk, const gameplay::Cell& cell,
                  const bx::Vec3& eye);

private:
    // A felled tree has come to rest: it breaks into logs, leaves and sticks.
    void landTree(const world::World& world, const gameplay::FallingTree& tree);
    // Leaves drifting down from the trees near the camera.
    void updateLeaves(core::F32 dt, const bx::Vec3& camera);

    const content::BlockRegistry* m_blocks;
    world_renderer::WorldRenderSystem* m_worldRender;
    const ParticleQuality* m_quality;
    const world::WorldSetup* m_setup;
    gameplay::DropWorld m_drops;
    render::ParticleSystem m_particles;
    // Leaves that drift down under trees, apart from the debris so that
    // neither crowds out the other.
    render::ParticleSystem m_leafParticles;
    gameplay::TreeFalls m_treeFalls;
    // Meshes of falling trees not uploaded yet, by tree id.
    std::vector<std::pair<core::U32, world_renderer::ChunkMeshData>>
        m_pendingTrees;
    std::mt19937 m_random{1};
};

} // namespace ekrixi

#endif // EKRIXI_WORLD_EFFECTS_HPP

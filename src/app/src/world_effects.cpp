#include "world_effects.hpp"

#include <array>
#include <cmath>
#include <utility>

namespace ekrixi
{

using core::F32;

WorldEffects::WorldEffects(const world::BlockRegistry& blocks,
                           world_renderer::WorldRenderSystem& worldRender,
                           const Settings& settings,
                           const world::WorldSetup& setup)
    : m_blocks(&blocks),
      m_worldRender(&worldRender),
      m_settings(&settings),
      m_setup(&setup)
{
}

void WorldEffects::update(F32 dt, const world::World& world,
                          const bx::Vec3& camera)
{
    m_drops.step(dt,
                 [&world](core::I32 x, core::I32 y, core::I32 z)
                 {
                     if (world.chunk({.x = world::chunkCoord(x),
                                      .y = world::chunkCoord(y),
                                      .z = world::chunkCoord(z)}) == nullptr)
                     {
                         return gameplay::Terrain::Unloaded;
                     }
                     return world.isSolid(x, y, z) ? gameplay::Terrain::Solid
                                                   : gameplay::Terrain::Open;
                 });
    const auto solidAt = [&world](F32 x, F32 y, F32 z)
    {
        return world.isSolid(static_cast<core::I32>(std::floor(x)),
                             static_cast<core::I32>(std::floor(y)),
                             static_cast<core::I32>(std::floor(z)));
    };
    m_particles.step(dt, solidAt);
    m_leafParticles.step(dt, solidAt);
    updateLeaves(dt, camera);
    for (const gameplay::FallingTree& tree :
         m_treeFalls.step(dt, [&world](core::I32 x, core::I32 y, core::I32 z)
                          { return world.isSolid(x, y, z); }))
    {
        landTree(world, tree);
    }
}

void WorldEffects::collectDrops(const player::Player& player,
                                gameplay::Inventory& inventory)
{
    // Picked up by the middle of the body.
    const auto& feet = player.position();
    m_drops.collect({feet[0], feet[1] + (player.eyeHeight() * 0.5), feet[2]},
                    inventory);
}

void WorldEffects::draw(render::Renderer& renderer)
{
    for (const gameplay::DropView& drop : m_drops.views())
    {
        m_worldRender->drawCube(renderer, drop.block, drop.position,
                                drop.rotation, drop.scale);
    }
    for (const gameplay::FallingTree& tree : m_treeFalls.trees())
    {
        m_worldRender->drawTree(renderer, tree.id, tree.model());
    }
    m_particles.draw(renderer, m_worldRender->debrisMeshes(),
                     m_worldRender->debrisMaterial());
    m_leafParticles.draw(renderer, m_worldRender->debrisMeshes(),
                         m_worldRender->debrisMaterial());
}

void WorldEffects::clear()
{
    m_drops.clear();
    m_particles.clear();
    m_leafParticles.clear();
    m_treeFalls.clear();
}

void WorldEffects::spawnDrop(world::BlockId block, const gameplay::Cell& cell,
                             world::BlockId held)
{
    const world::BlockId item = m_blocks->drop(
        block, std::uniform_real_distribution<F32>(0.0F, 1.0F)(m_random), held);
    if (item != world::kAir)
    {
        m_drops.spawnBreak(item, cell);
    }
}

void WorldEffects::spawnDebris(world::BlockId block, const gameplay::Cell& cell)
{
    int pieces = 6;
    F32 size = 0.2F;
    switch (m_settings->particleQuality)
    {
    case ParticleQuality::Low:
        break;
    case ParticleQuality::Medium:
        pieces = 12;
        size = 0.14F;
        break;
    case ParticleQuality::High:
        pieces = 20;
        size = 0.1F;
        break;
    }
    const auto uniform = [this](F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(m_random);
    };
    for (int i = 0; i < pieces; ++i)
    {
        m_particles.spawn(
            {.position =
                 {static_cast<F32>(cell.x) + 0.5F + uniform(-0.3F, 0.3F),
                  static_cast<F32>(cell.y) + 0.5F + uniform(-0.3F, 0.3F),
                  static_cast<F32>(cell.z) + 0.5F + uniform(-0.3F, 0.3F)},
             .velocity = {uniform(-2.5F, 2.5F), uniform(2.0F, 4.5F),
                          uniform(-2.5F, 2.5F)},
             .spinAxis = {uniform(-1.0F, 1.0F), uniform(-1.0F, 1.0F),
                          uniform(-1.0F, 1.0F)},
             .spinSpeed = uniform(4.0F, 12.0F),
             .size = size,
             .life = uniform(0.8F, 1.4F),
             .mesh = world_renderer::WorldRenderSystem::debrisMesh(
                 block, static_cast<core::U8>(m_random() & 0xFFU))});
    }
}

void WorldEffects::fellTree(world::World& world, const gameplay::Cell& cell,
                            const bx::Vec3& eye)
{
    const auto trunk =
        gameplay::findTrunk([&world](core::I32 x, core::I32 y, core::I32 z)
                            { return world.block(x, y, z); }, cell);
    if (!trunk)
    {
        return;
    }
    for (int i = 0; i < trunk->height; ++i)
    {
        world.setBlock(trunk->x, trunk->bottomY + i, trunk->z, world::kAir);
    }

    // The crown it had standing: grown from the same seed.
    world::TreeCrown crown = world::growCrown(
        world::crownSeed(trunk->x, trunk->bottomY + trunk->height - 1,
                         trunk->z),
        {0.5F, 0.0F, 0.5F}, trunk->height, m_setup->crown);
    const world_renderer::ChunkMeshData mesh =
        world_renderer::meshTree(*m_blocks, trunk->block, trunk->height, crown);

    // It falls away from the player.
    const core::U32 id = m_treeFalls.start(
        *trunk, std::move(crown), (static_cast<F32>(trunk->x) + 0.5F) - eye.x,
        (static_cast<F32>(trunk->z) + 0.5F) - eye.z);
    m_worldRender->uploadTree(id, mesh);
    spawnDebris(trunk->block, {.x = trunk->x, .y = cell.y, .z = trunk->z});
}

void WorldEffects::landTree(const world::World& world,
                            const gameplay::FallingTree& tree)
{
    m_worldRender->removeTree(tree.id);
    const auto uniform = [this](F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(m_random);
    };
    const gameplay::TreeItems items{.log =
                                        m_blocks->drop(tree.trunk.block, 0.0F),
                                    .leaves = m_blocks->find("leaves"),
                                    .stick = m_blocks->find("stick")};
    for (const gameplay::FellDrop& drop : gameplay::fellDrops(
             tree, items, [&world](core::I32 x, core::I32 y, core::I32 z)
             { return world.isSolid(x, y, z); }, m_random))
    {
        m_drops.spawnItem(
            drop.block, drop.position,
            {uniform(-0.6F, 0.6F), uniform(0.5F, 1.5F), uniform(-0.6F, 0.6F)});
    }

    // A shower of leaves where the crown hit the ground.
    if (items.leaves == world::kAir ||
        m_settings->particleQuality == ParticleQuality::Low)
    {
        return;
    }
    for (const world::LeafBlob& blob : tree.crown.blobs)
    {
        const std::array<F32, 3> at = tree.toWorld(blob.centre);
        for (int i = 0; i < 3; ++i)
        {
            m_leafParticles.spawn(
                {.position = {at.at(0) + uniform(-0.8F, 0.8F),
                              at.at(1) + uniform(0.0F, 0.8F),
                              at.at(2) + uniform(-0.8F, 0.8F)},
                 .velocity = {uniform(-2.0F, 2.0F), uniform(1.0F, 3.0F),
                              uniform(-2.0F, 2.0F)},
                 .spinAxis = {uniform(-1.0F, 1.0F), uniform(-1.0F, 1.0F),
                              uniform(-1.0F, 1.0F)},
                 .spinSpeed = uniform(2.0F, 8.0F),
                 .size = 0.14F,
                 .life = uniform(1.5F, 3.0F),
                 .mesh = world_renderer::WorldRenderSystem::debrisMesh(
                     items.leaves, static_cast<core::U8>(m_random() & 0xFFU)),
                 .gravity = 0.3F,
                 .drag = 1.0F,
                 .flutter = 3.0F});
        }
    }
}

void WorldEffects::updateLeaves(F32 dt, const bx::Vec3& camera)
{
    const world::BlockId leaves = m_blocks->find("leaves");
    const int distance = leafParticleDistance(m_settings->particleQuality);
    if (distance <= 0 || leaves == world::kAir)
    {
        return;
    }
    // Every clump of leaves lets go of a leaf now and then.
    constexpr F32 kLeavesPerSecond = 0.15F;
    const F32 chance = kLeavesPerSecond * dt;
    const auto uniform = [this](F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(m_random);
    };
    m_worldRender->forEachLeafSpot(
        camera, static_cast<F32>(distance),
        [&](const world_renderer::LeafSpot& spot)
        {
            if (uniform(0.0F, 1.0F) >= chance)
            {
                return;
            }
            const F32 r = spot.radius;
            m_leafParticles.spawn(
                {.position = {spot.centre.at(0) + (uniform(-r, r) * 0.8F),
                              spot.centre.at(1) - (r * 0.6F),
                              spot.centre.at(2) + (uniform(-r, r) * 0.8F)},
                 .velocity = {uniform(-0.3F, 0.3F), uniform(-0.5F, 0.0F),
                              uniform(-0.3F, 0.3F)},
                 .spinAxis = {uniform(-1.0F, 1.0F), uniform(-1.0F, 1.0F),
                              uniform(-1.0F, 1.0F)},
                 .spinSpeed = uniform(1.0F, 4.0F),
                 .size = 0.12F,
                 .life = uniform(6.0F, 9.0F),
                 .mesh = world_renderer::WorldRenderSystem::debrisMesh(
                     leaves, static_cast<core::U8>(m_random() & 0xFFU)),
                 .gravity = 0.1F,
                 .drag = 1.5F,
                 .flutter = 2.0F});
        });
}

} // namespace ekrixi

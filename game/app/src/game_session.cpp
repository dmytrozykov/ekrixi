#include "game_session.hpp"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

#include "world/basic_generator.hpp"
#include "world/flat_generator.hpp"

namespace ekrixi
{

using core::F64;

GameSession::GameSession(const content::BlockRegistry& blocks,
                         jobs::JobSystem& jobs, const world::WorldSetup& setup)
    : m_blocks(&blocks),
      m_jobs(&jobs),
      m_setup(&setup),
      m_inventory([&blocks](content::BlockId id)
                  { return blocks.maxStack(id); })
{
}

void GameSession::start(int renderDistance)
{
    m_inventory.clear();
    m_health.reset();

    std::unique_ptr<world::WorldGenerator> generator;
    if (m_setup->kind == world::GeneratorKind::Flat)
    {
        generator = std::make_unique<world::FlatGenerator>(
            std::vector<world::FlatLayer>{
                {.block = m_blocks->find("stone"),
                 .thickness = m_setup->flatStone},
                {.block = m_blocks->find("dirt"),
                 .thickness = m_setup->flatDirt},
                {.block = m_blocks->find("grass"), .thickness = 1}});
    }
    else
    {
        world::BasicGeneratorParams params = m_setup->basic;
        params.seed = m_setup->seed;
        generator = std::make_unique<world::BasicGenerator>(
            params, world::BasicBlocks::fromRegistry(*m_blocks));
    }
    m_world = std::make_unique<world::World>(
        *m_blocks, *m_jobs, std::move(generator),
        world::WorldConfig{.viewRadius = renderDistance});

    m_player.setPosition(findSpawn());
}

void GameSession::end()
{
    m_world.reset();
}

bool GameSession::takeFallDamage()
{
    m_health.damage(gameplay::fallDamage(m_player.takeLanding()));
    if (!m_health.dead())
    {
        return false;
    }
    m_health.reset();
    m_player.setPosition(findSpawn());
    return true;
}

std::array<F64, 3> GameSession::findSpawn() const
{
    // Probes the terrain height at the middle of block column (x, z), or
    // nothing when the generator has no terrain description.
    const auto heightAt = [this](core::I32 x, core::I32 z)
    {
        const auto terrain = m_world->generator().probe(x, z);
        return terrain ? std::optional<F64>(terrain->height) : std::nullopt;
    };

    // The sea can't be crossed yet (no swimming), so look outward from the
    // origin, in rings, for dry land and fall back to the origin.
    const bool hasSea = m_setup->kind == world::GeneratorKind::Basic;
    const auto sea = static_cast<F64>(m_setup->basic.seaLevel);
    constexpr int kRingStep = 8;
    constexpr int kMaxRings = 32;
    core::I32 bestX = 0;
    core::I32 bestZ = 0;
    for (int ring = 0; ring <= kMaxRings; ++ring)
    {
        bool found = false;
        for (int dx = -ring; dx <= ring && !found; ++dx)
        {
            for (int dz = -ring; dz <= ring && !found; ++dz)
            {
                if (std::max(std::abs(dx), std::abs(dz)) != ring)
                {
                    continue;
                }
                const core::I32 x = dx * kRingStep;
                const core::I32 z = dz * kRingStep;
                const auto height = heightAt(x, z);
                if (!hasSea || !height || *height > sea)
                {
                    bestX = x;
                    bestZ = z;
                    found = true;
                }
            }
        }
        if (found || !hasSea)
        {
            break;
        }
    }

    // Top of the ground (the flat world's is known from its layers) and, if
    // there is no dry land in reach, at least the sea.
    const F64 ground =
        hasSea ? std::max(heightAt(bestX, bestZ).value_or(sea), sea)
               : static_cast<F64>(m_setup->flatStone + m_setup->flatDirt + 1);
    return {static_cast<F64>(bestX) + 0.5, ground + 2.0,
            static_cast<F64>(bestZ) + 0.5};
}

} // namespace ekrixi

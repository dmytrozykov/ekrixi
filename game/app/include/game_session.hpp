#ifndef EKRIXI_GAME_SESSION_HPP
#define EKRIXI_GAME_SESSION_HPP

#include <array>
#include <memory>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "gameplay/health.hpp"
#include "gameplay/inventory.hpp"
#include "jobs/job_system.hpp"
#include "player/player.hpp"
#include "world/world.hpp"
#include "world/world_setup.hpp"

namespace ekrixi
{

// The active world and what the player has while in it.
class GameSession
{
public:
    // `blocks`, `jobs` and `setup` must outlive the session.
    GameSession(const content::BlockRegistry& blocks, jobs::JobSystem& jobs,
                const world::WorldSetup& setup);

    // Replaces the world with a new one from the setup, empties the inventory
    // and puts the player back above the spawn.
    void start(int renderDistance);
    // Throws the world away.
    void end();

    // Takes the damage of the landings since the last call. True if that killed
    // the player, who is then back at the spawn.
    [[nodiscard]] bool takeFallDamage();

    // Null when no world is active.
    [[nodiscard]] world::World* world() const { return m_world.get(); }

    [[nodiscard]] player::Player& player() { return m_player; }

    [[nodiscard]] gameplay::Inventory& inventory() { return m_inventory; }

    [[nodiscard]] gameplay::Health& health() { return m_health; }

private:
    // Where the player starts: feet position above the nearest dry land.
    [[nodiscard]] std::array<core::F64, 3> findSpawn() const;

    const content::BlockRegistry* m_blocks;
    jobs::JobSystem* m_jobs;
    const world::WorldSetup* m_setup;
    std::unique_ptr<world::World> m_world;
    player::Player m_player;
    gameplay::Inventory m_inventory;
    gameplay::Health m_health;
};

} // namespace ekrixi

#endif // EKRIXI_GAME_SESSION_HPP

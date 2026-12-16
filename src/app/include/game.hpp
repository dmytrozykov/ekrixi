#ifndef EKRIXI_GAME_HPP
#define EKRIXI_GAME_HPP

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>

#include "controls/free_fly_controller.hpp"
#include "controls/walk_controller.hpp"
#include "core/application.hpp"
#include "core/job_pool.hpp"
#include "debug/debug_overlay.hpp"
#include "gameplay/break_progress.hpp"
#include "gameplay/camera_bob.hpp"
#include "gameplay/drop_world.hpp"
#include "gameplay/health.hpp"
#include "gameplay/inventory.hpp"
#include "gameplay/tree_fall.hpp"
#include "player/player.hpp"
#include "render/render.hpp"
#include "settings.hpp"
#include "ui/hud.hpp"
#include "ui/menu.hpp"
#include "world/block_registry.hpp"
#include "world/raycast.hpp"
#include "world/world.hpp"
#include "world/world_setup.hpp"
#include "world_renderer/world_render_system.hpp"

namespace ekrixi
{

// Where the player is: in a menu with no world, in the world, or in the world
// with the pause menu open.
enum class GameState : std::uint8_t
{
    MainMenu,
    Playing,
    Paused,
};

// The game: starts at the main menu; Play drops you into an infinite world you
// walk around in (or fly, from the debug overlay).
class Game final : public core::Application
{
public:
    Game();
    explicit Game(const Settings& settings);

protected:
    bool onInit() override;
    void onEvent(const SDL_Event& event) override;
    void onUpdate(core::F32 dt) override;
    void onRender() override;
    void onShutdown() override;

private:
    // Escape: opens the pause menu, or goes back one menu.
    void handleEscape();
    // Opens or closes the inventory screen (the E key). Opening frees the
    // cursor.
    void setInventoryOpen(bool open);
    // Starts a world and plays in it.
    void startGame();
    void pauseGame();
    void resumeGame();
    // Throws the world away and shows the main menu.
    void enterMainMenu();
    // Does what the player chose in the menu, if anything.
    void applyMenuAction();
    // Replaces the world with a new one from m_setup and puts the player back
    // above its spawn.
    void generateWorld();
    // Where the player starts: feet position above the nearest dry land.
    [[nodiscard]] std::array<core::F64, 3> findSpawn() const;
    // Switches between walking and flying when the setting changed.
    void updateMode();
    // Walking: turns the view, moves the player and puts the camera at its
    // eyes.
    void updateWalk(core::F32 dt);
    // Walking: selects hotbar slots, finds the block looked at, breaks it
    // while the left button is held and places the selected block on a click
    // (a held right button repeats).
    void updateEdit(core::F32 dt);
    // Breaks the block in `cell`: its drop, its debris, and whatever stood on
    // it that needs it.
    void breakBlock(const gameplay::Cell& cell);
    // How many times longer chopping the block in `cell` takes for the tree it
    // is part of: 1 for anything but a trunk, more the taller the tree.
    [[nodiscard]] core::F32 chopFactor(const gameplay::Cell& cell) const;
    // Cuts down the whole tree that the trunk block in `cell` belongs to: it
    // stops being blocks and tips over as one piece.
    void fellTree(const gameplay::Cell& cell);
    // A felled tree has come to rest: it breaks into logs, leaves and sticks.
    void landTree(const gameplay::FallingTree& tree);
    // Leaves drifting down from the trees near the camera.
    void updateLeaves(core::F32 dt);
    // Throws out what breaking `block` gives, if the chance says so.
    void spawnDrop(world::BlockId block, const gameplay::Cell& cell);
    // Moves the items that dropped from broken blocks, and picks them up.
    void updateDrops(core::F32 dt);
    // Throws the pieces of the block that just broke in `cell` out of it.
    void spawnDebris(world::BlockId block, const gameplay::Cell& cell);
    // Flying: moves the camera directly.
    void updateFly(core::F32 dt);
    // The camera must see as far as the world is loaded.
    void updateClipPlanes();
    // Tells the world render system where the water is and clears to the water
    // colour while the camera is in it.
    void updateWater();
    // One refresh of the display the window is on.
    void updateFrameBudget();
    // Applies screen mode and resolution changes to the window.
    void applyScreenSettings();

    // GPU-holding members are pointers so onShutdown() can release them
    // before the window goes away, renderer last.
    std::unique_ptr<render::Renderer> m_renderer;
    std::unique_ptr<world_renderer::WorldRenderSystem> m_worldRender;

    Settings m_settings;
    GameState m_state = GameState::MainMenu;
    ui::Menu m_menu;
    Settings m_prevScreenSettings; // For detecting changes
    world::BlockRegistry m_blocks;
    // After m_blocks, which the jobs read.
    core::JobPool m_jobs;
    world::WorldSetup m_setup;
    // Null until the player generates one from the World tab.
    std::unique_ptr<world::World> m_world;
    debug::FrameTimings m_timings;
    render::Camera m_camera;
    std::unique_ptr<controls::FreeFlyController> m_controller;
    std::unique_ptr<controls::WalkController> m_walk;
    player::Player m_player;
    gameplay::Inventory m_inventory;
    gameplay::Health m_health;
    gameplay::CameraBob m_bob;
    gameplay::BreakProgress m_breaking;
    gameplay::DropWorld m_drops;
    render::ParticleSystem m_particles;
    // Leaves that drift down under trees, apart from the debris so that
    // neither crowds out the other.
    render::ParticleSystem m_leafParticles;
    gameplay::TreeFalls m_treeFalls;
    std::mt19937 m_debrisRandom{1};
    ui::Hud m_hud;
    // The block the crosshair is on, if it is within reach.
    std::optional<world::RayHit> m_target;
    // The prompt for m_target ("[RMB] Pick up Stone"), or empty.
    std::string m_hint;
    // Which faces of m_target no opaque block covers.
    world::FaceMask m_targetExposed{};
    // Seconds until a held mouse button places again, or breaks.
    core::F32 m_editCooldown = 0.0F;
    bool m_flying = false; // the mode last applied; see updateMode()
#if EKRIXI_DEBUG_OVERLAY
    debug::DebugOverlay m_debugOverlay;
    // Toggled with F2.
    bool m_showDebug = false;
#endif
};

} // namespace ekrixi

#endif // EKRIXI_GAME_HPP

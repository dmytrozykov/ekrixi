#ifndef EKRIXI_GAME_HPP
#define EKRIXI_GAME_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>

#include "content/block_registry.hpp"
#include "core/application.hpp"
#include "debug/debug_overlay.hpp"
#include "game_session.hpp"
#include "interaction_system.hpp"
#include "jobs/job_system.hpp"
#include "player/player_controller.hpp"
#include "render/render.hpp"
#include "settings/settings.hpp"
#include "ui/commands.hpp"
#include "ui/hud.hpp"
#include "ui/menu.hpp"
#include "world/world_setup.hpp"
#include "world_effects.hpp"
#include "world_renderer/lod_selection.hpp"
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
    void onKeyDown(const SDL_KeyboardEvent& key);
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
    // Applies what the player asked for through the UI. Leaving or entering the
    // world waits for applyNavigation().
    void applyUiCommands();
    // Starts, resumes or leaves the world, or quits, as the menu asked.
    void applyNavigation();
    // Replaces the world with a new one from m_setup and puts the player back
    // above its spawn.
    void generateWorld();
    // Moves the player. True if they walked, so can act on what they look at.
    bool updatePlayer(core::F32 dt);
    // Block interaction, then what else moves in the world.
    void updateGameplay(core::F32 dt, bool walked);
    // Streams the world around the camera and starts its generation and meshing
    // jobs.
    void updateStreaming();
    // Logs the background jobs that threw since the last frame.
    void logJobFailures();
    // Everything the draw calls need, GPU uploads included. Returns the
    // milliseconds spent uploading chunk meshes.
    core::F64 prepareRender();
    void renderWorld(const render::Frustum& frustum);
    void renderEffects();
    // Debug overlay, HUD and menu. True when the overlay asks for a new world.
    bool renderUi();
    // What the camera sees; everything when frustum culling is off.
    [[nodiscard]] render::Frustum viewFrustum() const;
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
    // Before m_menu and m_hud, which push to it.
    ui::CommandQueue m_uiCommands;
    using Navigation =
        std::variant<ui::CreateWorld, ui::Resume, ui::LeaveWorld, ui::Exit>;
    std::optional<Navigation> m_pendingNavigation;
    ui::Menu m_menu;
    Settings m_prevScreenSettings; // For detecting changes
    content::BlockRegistry m_blocks;
    // After m_blocks, which the jobs read.
    jobs::JobSystem m_jobs;
    world::WorldSetup m_setup;
    // After m_jobs and m_setup, which its world uses.
    GameSession m_session;
    debug::FrameTimings m_timings;
    // The levels of detail around the viewer, and what of them is drawn.
    world_renderer::LodSelection m_lodSelection;
    world_renderer::LodDraw m_lodDraw;
    // Null until onInit().
    std::unique_ptr<WorldEffects> m_effects;
    std::unique_ptr<InteractionSystem> m_interaction;
    std::unique_ptr<player::PlayerController> m_controller;
    ui::Hud m_hud;
#if EKRIXI_DEBUG_OVERLAY
    debug::DebugOverlay m_debugOverlay;
    // Toggled with F2.
    bool m_showDebug = false;
#endif
};

} // namespace ekrixi

#endif // EKRIXI_GAME_HPP

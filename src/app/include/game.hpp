#ifndef EKRIXI_GAME_HPP
#define EKRIXI_GAME_HPP

#include <memory>

#include "controls/free_fly_controller.hpp"
#include "core/application.hpp"
#include "debug/debug_overlay.hpp"
#include "render/render.hpp"
#include "settings.hpp"
#include "world/block_registry.hpp"
#include "world/chunk_renderer.hpp"
#include "world/world.hpp"
#include "world/world_setup.hpp"

namespace ekrixi
{

// The game: an infinite world you fly around in.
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
    // Replaces the world with a new one from m_setup and puts the camera back
    // above its spawn.
    void generateWorld();
    // The camera must see as far as the world is loaded.
    void updateClipPlanes();
    // Tells the chunk renderer where the water is and clears to the water
    // colour while the camera is in it.
    void updateWater();
    // One refresh of the display the window is on.
    void updateFrameBudget();
    // Applies screen mode and resolution changes to the window.
    void applyScreenSettings();

    // GPU-holding members are pointers so onShutdown() can release them
    // before the window goes away, renderer last.
    std::unique_ptr<render::Renderer> m_renderer;
    std::unique_ptr<world::ChunkRenderer> m_chunkRenderer;

    Settings m_settings;
    Settings m_prevScreenSettings; // For detecting changes
    world::BlockRegistry m_blocks;
    world::WorldSetup m_setup;
    // Null until the player generates one from the World tab.
    std::unique_ptr<world::World> m_world;
    debug::FrameTimings m_timings;
    render::Camera m_camera;
    std::unique_ptr<controls::FreeFlyController> m_controller;
#if EKRIXI_DEBUG_OVERLAY
    debug::DebugOverlay m_debugOverlay;
#endif
};

} // namespace ekrixi

#endif // EKRIXI_GAME_HPP

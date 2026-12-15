#ifndef EKRIXI_GAME_HPP
#define EKRIXI_GAME_HPP

#include <memory>

#include "controls/free_fly_controller.hpp"
#include "core/application.hpp"
#include "debug/debug_overlay.hpp"
#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_renderer.hpp"

namespace ekrixi
{

// The game: a demo chunk you fly around in.
class Game final : public core::Application
{
public:
    Game();

protected:
    bool onInit() override;
    void onEvent(const SDL_Event& event) override;
    void onUpdate(core::F32 dt) override;
    void onRender() override;
    void onShutdown() override;

private:
    // GPU-holding members are pointers so onShutdown() can release them
    // before the window goes away, renderer last.
    std::unique_ptr<render::Renderer> m_renderer;
    std::unique_ptr<world::ChunkRenderer> m_chunkRenderer;

    world::BlockRegistry m_blocks;
    world::Chunk m_chunk;
    debug::ChunkMeshStats m_meshStats;
    render::Camera m_camera;
    std::unique_ptr<controls::FreeFlyController> m_controller;
#if EKRIXI_DEBUG_OVERLAY
    debug::DebugOverlay m_debugOverlay;
#endif
};

} // namespace ekrixi

#endif // EKRIXI_GAME_HPP

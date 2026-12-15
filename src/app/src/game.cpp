#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <bx/math.h>

#include "world/basic_generator.hpp"
#include "world/flat_generator.hpp"

namespace ekrixi
{

namespace
{

using core::F32;
using core::F64;
using ekrixi::ScreenMode;

F64 msSince(core::U64 start)
{
    return 1000.0 * static_cast<F64>(SDL_GetPerformanceCounter() - start) /
           static_cast<F64>(SDL_GetPerformanceFrequency());
}

} // namespace

Game::Game()
    : Application([]() {
        Settings settings = Settings::load();
        return core::Application::Config{
            .title = "ekrixi",
            .width = settings.width,
            .height = settings.height,
        };
    }()),
      m_settings(Settings::load()),
      m_prevScreenSettings(m_settings)
{
}

bool Game::onInit()
{
    applyScreenSettings();

    m_renderer = std::make_unique<render::Renderer>();
    if (!m_renderer->init({.window = window(),
                           .vsync = m_settings.vsync,
                           .clearColor = render::Color::fromRgba(0x87ceebff)}))
    {
        return false;
    }

    // Blocks come from assets/blocks/*.json; their textures are stacked into
    // one array that the chunk shader indexes by layer.
    m_blocks.load("assets/blocks");

    m_chunkRenderer = std::make_unique<world::ChunkRenderer>();
    if (!m_chunkRenderer->init(*m_renderer, m_blocks))
    {
        SDL_Log("Failed to set up chunk rendering");
        return false;
    }

    m_controller = std::make_unique<controls::FreeFlyController>(window());
#if !EKRIXI_DEBUG_OVERLAY
    // Without the overlay there is no World tab to ask for a world from.
    generateWorld();
#endif
    updateFrameBudget();
    return true;
}

void Game::onEvent(const SDL_Event& event)
{
    m_renderer->processEvent(event);

    switch (event.type)
    {
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_ESCAPE)
        {
            quit();
        }
        else if (event.key.key == SDLK_V && !event.key.repeat)
        {
            m_settings.vsync = !m_settings.vsync;
        }
        else if (event.key.key == SDLK_F && !event.key.repeat)
        {
            m_renderer->setWireframe(!m_renderer->wireframe());
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        m_renderer->resize(event.window.data1, event.window.data2);
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        updateFrameBudget();
        break;
    default:
        break;
    }
}

void Game::updateFrameBudget()
{
    const SDL_DisplayMode* mode =
        SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window()));
    const F64 hz = mode != nullptr && mode->refresh_rate > 0.0F
                       ? static_cast<F64>(mode->refresh_rate)
                       : 60.0;
    m_timings.refreshHz = hz;
    m_timings.budgetMs = 1000.0 / hz;
}

void Game::onUpdate(F32 dt)
{
    const core::U64 start = SDL_GetPerformanceCounter();
    const controls::FlyMotion motion = m_controller->update(input(), dt);
    m_camera.rotate(motion.yaw, motion.pitch);

    const bx::Vec3 forward = m_camera.forward();
    const bx::Vec3 right = m_camera.right();
    const bx::Vec3 wish(
        (forward.x * motion.forward) + (right.x * motion.right),
        (forward.y * motion.forward) + (right.y * motion.right) + motion.up,
        (forward.z * motion.forward) + (right.z * motion.right));
    if (bx::length(wish) >= 1e-4F)
    {
        m_camera.translate(bx::mul(bx::normalize(wish), motion.distance));
    }
    m_timings.updateMs = msSince(start);
}

void Game::generateWorld()
{
    // The old world's meshes live in the renderer, which it doesn't clear.
    m_world.reset();
    m_chunkRenderer->clear();

    std::unique_ptr<world::WorldGenerator> generator;
    if (m_setup.kind == world::GeneratorKind::Flat)
    {
        generator = std::make_unique<world::FlatGenerator>(
            std::vector<world::FlatLayer>{
                {.block = m_blocks.find("stone"),
                 .thickness = m_setup.flatStone},
                {.block = m_blocks.find("dirt"), .thickness = m_setup.flatDirt},
                {.block = m_blocks.find("grass"), .thickness = 1}});
    }
    else
    {
        world::BasicGeneratorParams params = m_setup.basic;
        params.seed = m_setup.seed;
        generator = std::make_unique<world::BasicGenerator>(
            params, world::BasicBlocks::fromRegistry(m_blocks));
    }
    m_world = std::make_unique<world::World>(
        m_blocks, std::move(generator),
        world::WorldConfig{.viewRadius = m_settings.renderDistance});

    // Start above the surface (at least above the sea), looking slightly down.
    const auto terrain = m_world->generator().probe(0, 0);
    const F64 ground = terrain ? terrain->height : 64.0;
    m_camera = render::Camera();
    m_camera.setPosition(
        {0.0F, static_cast<F32>(std::max(ground, 64.0) + 20.0), 0.0F});
    m_camera.rotate(0.0F, -0.3F);
}

void Game::updateClipPlanes()
{
    // Use settings if far clip is set higher, otherwise calculate from render distance
    const F32 loaded =
        static_cast<F32>((m_settings.renderDistance + 1) * world::kChunkSize);
    const F32 autoFarClip = loaded * 1.5F;
    const F32 farClip = std::max(m_settings.farClip, autoFarClip);
    m_camera.setClipPlanes(m_settings.nearClip, farClip);
}

void Game::updateWater()
{
    constexpr render::Color kSky = render::Color::fromRgba(0x87ceebff);
    // Must match WATER_DEEP_COLOR in shaders/water_fog.sh (0.02, 0.12, 0.30).
    constexpr render::Color kDeepWater = render::Color::fromRgba(0x051f4cff);

    const bx::Vec3 eye = m_camera.position();
    bool submerged = false;
    if (m_world)
    {
        const world::BlockId water = m_blocks.find("water");
        const auto bx = static_cast<core::I32>(std::floor(eye.x));
        const auto by = static_cast<core::I32>(std::floor(eye.y));
        const auto bz = static_cast<core::I32>(std::floor(eye.z));
        submerged = water != world::kAir && m_world->block(bx, by, bz) == water;
        // The top water block's surface is drawn a little below its top.
        if (submerged && m_world->block(bx, by + 1, bz) != water)
        {
            submerged = eye.y < static_cast<F32>(by + 1) -
                                    world::ChunkRenderer::kWaterSurfaceDrop;
        }
    }

    // The sea is the only water the generator makes, and it fills up to the
    // sea level. Below that level but out of the water (a cave), nothing is
    // seen through water, so there is nothing to tint.
    F32 level = world::ChunkRenderer::kNoWater;
    if (m_setup.kind == world::GeneratorKind::Basic &&
        (submerged || eye.y >= static_cast<F32>(m_setup.basic.seaLevel) -
                        world::ChunkRenderer::kWaterSurfaceDrop))
    {
        level = static_cast<F32>(m_setup.basic.seaLevel) -
                world::ChunkRenderer::kWaterSurfaceDrop;
    }
    m_chunkRenderer->setWater({.level = level, .camera = eye});
    m_renderer->setClearColor(submerged ? kDeepWater : kSky);
}

void Game::applyScreenSettings()
{
    SDL_Window* win = window();
    const int width = m_settings.width;
    const int height = m_settings.height;

    switch (m_settings.screenMode)
    {
    case ScreenMode::Windowed:
        SDL_SetWindowFullscreen(win, false);
        SDL_SetWindowSize(win, width, height);
        break;
    case ScreenMode::FullscreenWindowed:
        // No mode set means borderless at the desktop resolution.
        SDL_SetWindowFullscreenMode(win, nullptr);
        SDL_SetWindowFullscreen(win, true);
        break;
    case ScreenMode::Fullscreen:
    {
        SDL_DisplayMode mode;
        if (SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(win),
                                                width, height, 0.0F, true,
                                                &mode))
        {
            SDL_SetWindowFullscreenMode(win, &mode);
        }
        SDL_SetWindowFullscreen(win, true);
        break;
    }
    }
    SDL_SyncWindow(win);

    m_prevScreenSettings = m_settings;
}

void Game::onRender()
{
    const core::U64 start = SDL_GetPerformanceCounter();
    updateClipPlanes();
    updateWater();
    m_renderer->beginFrame(m_camera);

    const core::U64 worldStart = SDL_GetPerformanceCounter();
    // A default Frustum contains everything.
    const render::Frustum frustum =
        m_settings.frustumCulling
            ? render::Frustum::fromCamera(m_camera, m_renderer->aspect())
            : render::Frustum();
    m_timings.worldMs = 0.0;
    if (m_world)
    {
        m_world->setViewRadius(m_settings.renderDistance);
        m_world->update(m_camera.position(), frustum, *m_chunkRenderer);
        m_timings.worldMs = msSince(worldStart);
        m_world->setDrawnMeshes(m_chunkRenderer->draw(*m_renderer, frustum,
                                                     m_camera.position()));
    }

    bool generate = false;
#if EKRIXI_DEBUG_OVERLAY
    generate = m_debugOverlay.draw(*m_renderer, m_camera, m_world.get(),
                                   m_settings, m_setup, m_timings);
#endif

    // Everything but the world, up to handing the frame to bgfx; bgfx's own
    // submit is in its stats, and the wait for vsync is not work.
    m_timings.renderMs = msSince(start) - m_timings.worldMs;
    m_renderer->endFrame();

    if (m_settings.vsync != m_renderer->vsync())
    {
        m_renderer->setVsync(m_settings.vsync);
    }

    // After the frame is submitted, so nothing it drew is freed.
    if (generate)
    {
        generateWorld();
    }

    if (m_settings.screenMode != m_prevScreenSettings.screenMode ||
        m_settings.width != m_prevScreenSettings.width ||
        m_settings.height != m_prevScreenSettings.height)
    {
        applyScreenSettings();
    }
}

void Game::onShutdown()
{
    m_settings.save();
    m_controller.reset(); // releases the mouse grab while the window exists
    m_world.reset();
    m_chunkRenderer.reset();
    m_renderer.reset();
}

} // namespace ekrixi

namespace ekrixi::core
{

std::unique_ptr<Application> createApplication()
{
    return std::make_unique<Game>();
}

} // namespace ekrixi::core

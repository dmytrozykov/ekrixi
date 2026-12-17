#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <variant>

#include <bx/math.h>
#include <imgui.h>
#include <tracy/Tracy.hpp>

namespace ekrixi
{

namespace
{

using core::F32;
using core::F64;

using core::msSince;

template <class... Ts>
struct Overloaded : Ts...
{
    using Ts::operator()...;
};
// Not needed by the standard, but not every compiler deduces it yet.
template <class... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

static_assert(gameplay::kCrackStages ==
                  world_renderer::BlockRenderer::kCrackStages,
              "BreakProgress and the crack textures must agree");

} // namespace

Game::Game() : Game(Settings::load()) {}

Game::Game(const Settings& settings)
    : Application(core::Application::Config{
          .title = "ekrixi",
          .width = settings.width,
          .height = settings.height,
      }),
      m_settings(settings),
      m_prevScreenSettings(m_settings),
      m_jobs({.workerThreads = settings.workerThreads}),
      m_session(m_blocks, m_jobs, m_setup)
{
}

bool Game::onInit()
{
    ZoneScopedN("Game::onInit");
    applyScreenSettings();

    m_renderer = std::make_unique<render::Renderer>();
    if (!m_renderer->init({.window = window(),
                           .vsync = m_settings.vsync,
                           .clearColor = render::Color::fromRgba(0x87ceebff),
                           .api = m_settings.graphicsApi,
                           .gpu = m_settings.gpu}))
    {
        return false;
    }

    // Blocks come from assets/blocks/*.json; their textures are stacked into
    // one array that the chunk shader indexes by layer.
    m_blocks.load("assets/blocks");

    m_worldRender =
        std::make_unique<world_renderer::WorldRenderSystem>(m_blocks, m_jobs);
    if (!m_worldRender->init())
    {
        SDL_Log("Failed to set up chunk rendering");
        return false;
    }

    m_effects = std::make_unique<WorldEffects>(
        m_blocks, *m_worldRender, m_settings.particleQuality, m_setup);
    m_interaction =
        std::make_unique<InteractionSystem>(m_blocks, m_session, *m_effects);
    m_controller = std::make_unique<player::PlayerController>(window());

    // The world is made when the player presses Play.
    if (!m_menu.init(window(), *m_renderer, m_settings, m_setup, m_uiCommands))
    {
        return false;
    }
    // The HUD borrows the menu's RmlUi setup.
    if (!m_hud.init(window(), *m_renderer, m_blocks, m_session.inventory(),
                    m_session.health(), m_uiCommands))
    {
        return false;
    }
    m_menu.show(ui::Menu::Screen::Main);
    updateFrameBudget();
    return true;
}

void Game::onEvent(const SDL_Event& event)
{
    // While the mouse is captured it drives the view, not the UI, so a click
    // must not land on a widget under the hidden cursor.
    const bool mouseEvent = event.type >= SDL_EVENT_MOUSE_MOTION &&
                            event.type <= SDL_EVENT_MOUSE_WHEEL;
    if (!(mouseEvent && m_controller->captured()))
    {
        m_renderer->processEvent(event);
    }

    // The controls tab is waiting for a key: it gets every key press.
    if (m_menu.capturingKey() &&
        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP))
    {
        m_menu.processEvent(event);
        return;
    }

    // The menu gets what the debug overlay, which is drawn over it, doesn't
    // want. Escape and F2 are handled below, not by the menu.
    if (m_menu.visible())
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool keyEvent = event.type == SDL_EVENT_KEY_DOWN ||
                              event.type == SDL_EVENT_KEY_UP ||
                              event.type == SDL_EVENT_TEXT_INPUT;
        const bool isHotkey =
            event.type == SDL_EVENT_KEY_DOWN &&
            (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_F2);
        if (!(mouseEvent && io.WantCaptureMouse) &&
            !(keyEvent && io.WantCaptureKeyboard) && !isHotkey)
        {
            m_menu.processEvent(event);
        }
    }

    // The inventory screen takes the mouse (the cursor is free while it is
    // open), unless the debug overlay, drawn over it, wants it.
    if (m_hud.inventoryOpen() &&
        !(mouseEvent && ImGui::GetIO().WantCaptureMouse))
    {
        m_hud.processEvent(event);
    }

    switch (event.type)
    {
    case SDL_EVENT_KEY_DOWN:
        onKeyDown(event.key);
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        m_renderer->resize(event.window.data1, event.window.data2);
        m_menu.resize();
        m_hud.resize();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        m_menu.resize();
        m_hud.resize();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        updateFrameBudget();
        break;
    default:
        break;
    }
}

void Game::onKeyDown(const SDL_KeyboardEvent& key)
{
    if (key.repeat)
    {
        return;
    }
    if (key.key == SDLK_ESCAPE)
    {
        handleEscape();
    }
    else if (key.scancode == m_settings.keys[KeyAction::Inventory] &&
             m_state == GameState::Playing && m_session.world() != nullptr &&
             !m_controller->flying())
    {
        setInventoryOpen(!m_hud.inventoryOpen());
    }
#if EKRIXI_DEBUG_OVERLAY
    else if (key.key == SDLK_F2)
    {
        m_showDebug = !m_showDebug;
    }
#endif
    else if (key.key == SDLK_V)
    {
        m_settings.vsync = !m_settings.vsync;
    }
    else if (key.key == SDLK_F)
    {
        m_renderer->setWireframe(!m_renderer->wireframe());
    }
}

void Game::setInventoryOpen(bool open)
{
    if (open == m_hud.inventoryOpen())
    {
        return;
    }
    m_hud.setInventoryOpen(open);
    m_interaction->cancelBreaking();
    // The cursor is for the inventory screen while it is open.
    m_controller->setCaptured(!open && !m_controller->flying() &&
                              m_state == GameState::Playing);
    // The click that closed it must not also break a block.
    m_interaction->holdOff();
}

void Game::handleEscape()
{
    if (m_hud.inventoryOpen())
    {
        setInventoryOpen(false);
    }
    else if (m_menu.screen() == ui::Menu::Screen::Settings ||
             m_menu.screen() == ui::Menu::Screen::NewWorld)
    {
        m_menu.back();
    }
    else if (m_state == GameState::Playing)
    {
        pauseGame();
    }
    else if (m_state == GameState::Paused)
    {
        resumeGame();
    }
}

void Game::startGame()
{
    generateWorld();
    m_state = GameState::Playing;
    m_menu.show(ui::Menu::Screen::None);
}

void Game::pauseGame()
{
    m_state = GameState::Paused;
    m_controller->pause();
    m_menu.show(ui::Menu::Screen::Pause);
}

void Game::resumeGame()
{
    m_state = GameState::Playing;
    m_menu.show(ui::Menu::Screen::None);
    m_controller->resume();
    // The click on Continue must not also break the block under the crosshair.
    m_interaction->holdOff();
}

void Game::enterMainMenu()
{
    m_hud.setInventoryOpen(false);
    m_session.end();
    (*m_worldRender).reset();
    m_effects->clear();
    m_interaction->clearTarget();
    m_state = GameState::MainMenu;
    m_controller->setCaptured(false);
    m_menu.show(ui::Menu::Screen::Main);
}

void Game::applyUiCommands()
{
    ZoneScopedN("Game::applyUiCommands");
    const auto navigate = [this](const Navigation& command)
    {
        m_pendingNavigation = command;
    };
    const Overloaded apply{
        [this](const ui::SetParticleQuality& c)
        { m_settings.particleQuality = c.quality; },
        [this](const ui::SetLodQuality& c)
        { m_settings.setLodQuality(c.quality); },
        [this](const ui::SetVegetationQuality& c)
        { m_settings.setVegetationQuality(c.quality); },
        [this](const ui::SetVsync& c) { m_settings.vsync = c.enabled; },
        [this](const ui::SetLeafStyle& c) { m_settings.leafStyle = c.style; },
        [this](const ui::SetScreenMode& c) { m_settings.screenMode = c.mode; },
        [this](const ui::SetResolution& c)
        {
            m_settings.width = c.width;
            m_settings.height = c.height;
        },
        [this](const ui::SetMonitor& c) { m_settings.monitor = c.name; },
        [this](const ui::SetGraphicsApi& c) { m_settings.graphicsApi = c.api; },
        [this](const ui::SetGpu& c) { m_settings.gpu = c.gpu; },
        [this](const ui::RebindKey& c)
        { m_settings.keys.rebind(c.action, c.key); },
        [this](const ui::ResetKeys&) { m_settings.keys = KeyBindings{}; },
        [this](const ui::ResetGraphics&)
        {
            const Settings defaults;
            m_settings.leafStyle = defaults.leafStyle;
            m_settings.particleQuality = defaults.particleQuality;
            m_settings.setLodQuality(defaults.lodQuality);
            m_settings.setVegetationQuality(defaults.vegetationQuality);
            m_settings.graphicsApi = defaults.graphicsApi;
            m_settings.gpu = defaults.gpu;
        },
        [this](const ui::ResetDisplay&)
        {
            const Settings defaults;
            m_settings.monitor = defaults.monitor;
            m_settings.screenMode = defaults.screenMode;
            m_settings.width = defaults.width;
            m_settings.height = defaults.height;
            m_settings.vsync = defaults.vsync;
        },
        [this](const ui::SaveSettings&) { m_settings.save(); },
        [this](const ui::SetGenerator& c) { m_setup.kind = c.kind; },
        [this](const ui::MoveStack& c)
        { m_session.inventory().move(c.from, c.to); },
        [this](const ui::Craft& c)
        { gameplay::craft(m_session.inventory(), c.recipe); },
        [&navigate](const ui::CreateWorld& c) { navigate(c); },
        [&navigate](const ui::Resume& c) { navigate(c); },
        [&navigate](const ui::LeaveWorld& c) { navigate(c); },
        [&navigate](const ui::Exit& c) { navigate(c); },
    };
    for (const ui::Command& command : m_uiCommands.take())
    {
        std::visit(apply, command);
    }
}

void Game::applyNavigation()
{
    ZoneScopedN("Game::applyNavigation");
    if (!m_pendingNavigation)
    {
        return;
    }
    const Navigation navigation = *m_pendingNavigation;
    m_pendingNavigation.reset();
    std::visit(Overloaded{[this](const ui::CreateWorld& c)
                          {
                              m_setup.seed = c.seed;
                              startGame();
                          },
                          [this](const ui::Resume&) { resumeGame(); },
                          [this](const ui::LeaveWorld&) { enterMainMenu(); },
                          [this](const ui::Exit&) { quit(); }},
               navigation);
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
    applyUiCommands();
    if (m_state == GameState::Playing)
    {
        const bool walked = updatePlayer(dt);
        updateGameplay(dt, walked);
    }
    else
    {
        // Menus: the world, if there is one, stands still.
        m_interaction->clearTarget();
    }
    m_timings.updateMs = msSince(start);

    // Menus or not, the world keeps loading.
    const core::U64 streamStart = SDL_GetPerformanceCounter();
    updateStreaming();
    m_timings.worldMs = msSince(streamStart);
    logJobFailures();
}

void Game::logJobFailures()
{
    for (const jobs::JobFailure& failure : m_jobs.takeFailures())
    {
        SDL_Log("Job '%s' failed: %s", failure.job.c_str(),
                failure.error.c_str());
    }
}

bool Game::updatePlayer(F32 dt)
{
    ZoneScopedN("Game::updatePlayer");
    player::Player& player = m_session.player();
    m_controller->updateMode(m_settings.flyMode, player);
    if (m_controller->flying())
    {
        m_controller->fly(dt, input(), m_settings.keys);
        return false;
    }
    if (!m_controller->walk(dt, input(), m_settings.keys, m_hud.inventoryOpen(),
                            m_session.world(), player))
    {
        return false;
    }
    if (m_session.takeFallDamage())
    {
        m_controller->resetBob();
        m_interaction->cancelBreaking();
    }
    m_controller->placeCamera(player);
    return true;
}

void Game::updateGameplay(F32 dt, bool walked)
{
    ZoneScopedN("Game::updateGameplay");
    const player::Player& player = m_session.player();
    if (walked)
    {
        // Aims from the real eye position.
        m_interaction->update(dt, input(), m_controller->captured(),
                              m_controller->camera());
        // Sway the view after aiming; the next frame starts from the real eye
        // again.
        m_controller->sway(dt, player);
    }
    if (const world::World* world = m_session.world())
    {
        m_effects->update(dt, *world, m_controller->camera().position());
        if (!m_controller->flying())
        {
            m_effects->collectDrops(player, m_session.inventory());
        }
    }
}

void Game::updateStreaming()
{
    ZoneScopedN("Game::updateStreaming");
    world::World* world = m_session.world();
    if (world == nullptr)
    {
        return;
    }
    // Before the frustum, which depends on the far plane.
    updateClipPlanes();
    world->setViewRadius(world_renderer::fullDetailRadius(
        m_settings.lod.renderDistance, m_settings.lod));
    const bx::Vec3 eye = m_controller->camera().position();
    const world::ColumnPriority priority =
        world_renderer::viewPriority(*world, eye, viewFrustum());
    world->update(eye, priority);
    m_worldRender->chunks().schedule(*world, eye, priority);
    m_lodSelection = world_renderer::selectLod(
        world::chunkContaining(eye), m_settings.lod.renderDistance,
        m_settings.lod, world->config().minChunkY, world->config().maxChunkY);
    m_worldRender->terrain().schedule(*world, m_lodSelection, eye,
                                      viewFrustum());
}

render::Frustum Game::viewFrustum() const
{
    // A default Frustum contains everything.
    return m_settings.frustumCulling
               ? render::Frustum::fromCamera(m_controller->camera(),
                                             m_renderer->aspect())
               : render::Frustum();
}

void Game::generateWorld()
{
    ZoneScopedN("Game::generateWorld");
    // The old world's meshes live in the render system.
    m_session.end();
    m_worldRender->reset(m_setup.crown);
    m_hud.setInventoryOpen(false);
    m_interaction->cancelBreaking();
    m_effects->clear();
    m_session.start(world_renderer::fullDetailRadius(
        m_settings.lod.renderDistance, m_settings.lod));
    m_controller->spawn(m_session.player());
}

void Game::updateClipPlanes()
{
    // Use settings if far clip is set higher, otherwise calculate from render
    // distance
    const F32 loaded = static_cast<F32>((m_settings.lod.renderDistance + 1) *
                                        world::kChunkSize);
    const F32 autoFarClip = loaded * 1.5F;
    const F32 farClip = std::max(m_settings.farClip, autoFarClip);
    m_controller->camera().setClipPlanes(m_settings.nearClip, farClip);
}

void Game::updateWater()
{
    // Must match SKY_COLOR in shaders/fog.sh (0.529, 0.808, 0.922).
    constexpr render::Color kSky = render::Color::fromRgba(0x87ceebff);
    // Must match WATER_DEEP_COLOR in shaders/fog.sh (0.02, 0.12, 0.30).
    constexpr render::Color kDeepWater = render::Color::fromRgba(0x051f4cff);

    const bx::Vec3 eye = m_controller->camera().position();
    const world::World* world = m_session.world();
    bool submerged = false;
    if (world != nullptr)
    {
        const content::BlockId water = m_blocks.find("water");
        const auto bxCell = static_cast<core::I32>(std::floor(eye.x));
        const auto by = static_cast<core::I32>(std::floor(eye.y));
        const auto bz = static_cast<core::I32>(std::floor(eye.z));
        submerged =
            water != content::kAir && world->block(bxCell, by, bz) == water;
        // The top water block's surface is drawn a little below its top.
        if (submerged && world->block(bxCell, by + 1, bz) != water)
        {
            submerged = eye.y < static_cast<F32>(by + 1) -
                                    world_renderer::kWaterSurfaceDrop;
        }
    }

    // The sea is the only water the generator makes, and it fills up to the
    // sea level. Below that level but out of the water (a cave), nothing is
    // seen through water, so there is nothing to tint.
    F32 level = world_renderer::kNoWater;
    if (m_setup.kind == world::GeneratorKind::Basic &&
        (submerged || eye.y >= static_cast<F32>(m_setup.basic.seaLevel) -
                                   world_renderer::kWaterSurfaceDrop))
    {
        level = static_cast<F32>(m_setup.basic.seaLevel) -
                world_renderer::kWaterSurfaceDrop;
    }
    // Under water, the water fades everything into the clear colour already.
    world_renderer::WaterView view{.level = level, .camera = eye};
    if (!submerged)
    {
        const world_renderer::FogRange fog = world_renderer::fogRange(
            m_settings.lod.renderDistance, m_settings.lod);
        view.fogStart = fog.start;
        view.fogEnd = fog.end;
    }
    m_worldRender->setWater(view);
    render::Renderer::setClearColor(submerged ? kDeepWater : kSky);
}

void Game::applyScreenSettings()
{
    ZoneScopedN("Game::applyScreenSettings");
    SDL_Window* win = window();
    const int width = m_settings.width;
    const int height = m_settings.height;
    const SDL_DisplayID display = m_settings.displayId();

    // Borderless fullscreen covers the display the window is on, so it moves
    // there first.
    if (SDL_GetDisplayForWindow(win) != display)
    {
        SDL_SetWindowFullscreen(win, false);
        SDL_SyncWindow(win);
        const auto centered =
            static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(display));
        SDL_SetWindowPosition(win, centered, centered);
        SDL_SyncWindow(win);
    }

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
        if (SDL_GetClosestFullscreenDisplayMode(display, width, height, 0.0F,
                                                true, &mode))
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

core::F64 Game::prepareRender()
{
    ZoneScopedN("Game::prepareRender");
    updateWater();
    m_renderer->setOcclusionCulling(m_settings.occlusionCulling);
    m_renderer->setOcclusionFrozen(m_settings.freezeOcclusion);
    m_worldRender->vegetation().setLeafStyle(m_settings.leafStyle);
    m_worldRender->chunks().setFaceCulling(m_settings.faceCulling);
    m_worldRender->chunks().setLod(m_settings.lod, m_settings.vegetation);
    const world::World* world = m_session.world();
    if (world == nullptr)
    {
        return 0.0;
    }
    const core::U64 start = SDL_GetPerformanceCounter();
    world_renderer::ChunkRenderer& chunks = m_worldRender->chunks();
    world_renderer::TerrainLodRenderer& terrain = m_worldRender->terrain();
    chunks.uploadFinished(*world);
    // Far tiles get what is left of the stream budget.
    const F64 left = std::max(chunks.streamBudgetMs() -
                                  world->stats().generateMs - msSince(start),
                              0.0);
    terrain.uploadFinished(
        SDL_GetPerformanceCounter() +
        static_cast<core::U64>(
            left * static_cast<F64>(SDL_GetPerformanceFrequency()) / 1000.0));
    terrain.setFaceCulling(m_settings.faceCulling);
    m_lodDraw = world_renderer::planLodDraw(
        m_lodSelection,
        [&](int level, core::I32 x, core::I32 z)
        {
            return level == 0 ? chunks.columnReady(*world, x, z)
                              : terrain.ready(level, x, z, m_lodSelection);
        });
    terrain.keep(m_lodSelection, m_lodDraw);
    const F64 uploadMs = msSince(start);
    m_effects->uploadPending();
    return uploadMs;
}

void Game::renderWorld(const render::Frustum& frustum)
{
    ZoneScopedN("Game::renderWorld");
    const bx::Vec3 eye = m_controller->camera().position();
    const world_renderer::LodCover cover(m_lodDraw);
    world_renderer::ChunkRenderer& chunks = m_worldRender->chunks();
    world_renderer::TerrainLodRenderer& terrain = m_worldRender->terrain();
    const render::DepthPyramid& occlusion = m_renderer->occlusion();
    chunks.drawOpaque(*m_renderer, frustum, occlusion, eye, cover);
    terrain.drawOpaque(*m_renderer, frustum, occlusion, eye, m_lodDraw, cover);
    // Tiles are farther away than chunks, so their water goes first.
    terrain.drawWater(*m_renderer);
    chunks.drawWater(*m_renderer);
    const gameplay::BreakProgress& breaking = m_interaction->breaking();
    if (breaking.cell())
    {
        const gameplay::Cell& at = *breaking.cell();
        m_worldRender->blocks().drawCrack(*m_renderer, at.x, at.y, at.z,
                                          breaking.stage());
    }
}

void Game::renderEffects()
{
    ZoneScopedN("Game::renderEffects");
    m_effects->draw(*m_renderer);
}

bool Game::renderUi()
{
    ZoneScopedN("Game::renderUi");
    const render::Camera& camera = m_controller->camera();
    world::World* world = m_session.world();
    bool generate = false;
#if EKRIXI_DEBUG_OVERLAY
    if (m_showDebug)
    {
        generate = m_debugOverlay.draw(*m_renderer, camera, world,
                                       m_worldRender->chunks(),
                                       m_worldRender->terrain().stats(), m_jobs,
                                       m_settings, m_setup, m_timings);
    }
#endif

    // Under the menu, so it only shows while playing.
    if (world != nullptr && m_state == GameState::Playing)
    {
        m_hud.draw(*m_renderer, m_interaction->target(),
                   m_interaction->targetExposed(), camera, m_renderer->aspect(),
                   !m_controller->flying() && m_controller->captured(),
                   m_interaction->hint());
    }
    m_menu.render(*m_renderer);
    return generate;
}

void Game::onRender()
{
    const core::U64 start = SDL_GetPerformanceCounter();
    const F64 uploadMs = prepareRender();
    // Uploading meshes counts as the world's time, not rendering's.
    m_timings.worldMs += uploadMs;

    m_renderer->beginFrame(m_controller->camera());
    if (m_session.world() != nullptr)
    {
        renderWorld(viewFrustum());
        renderEffects();
    }
    const bool generate = renderUi();

    // Everything but the world, up to handing the frame to bgfx; bgfx's own
    // submit is in its stats, and the wait for vsync is not work.
    m_timings.renderMs = msSince(start) - uploadMs;
    {
        ZoneNamedN(presentZone, "present", true);
        m_renderer->endFrame();
    }

    if (m_settings.vsync != m_renderer->vsync())
    {
        m_renderer->setVsync(m_settings.vsync);
    }

    // After the frame is submitted, so nothing it drew is freed.
    if (generate)
    {
        m_pendingNavigation = ui::CreateWorld{m_setup.seed};
    }
    applyNavigation();

    if (m_settings.screenMode != m_prevScreenSettings.screenMode ||
        m_settings.monitor != m_prevScreenSettings.monitor ||
        m_settings.width != m_prevScreenSettings.width ||
        m_settings.height != m_prevScreenSettings.height)
    {
        applyScreenSettings();
    }
}

void Game::onShutdown()
{
    m_settings.save();
    // The menu draws through the renderer, so it goes first.
    m_menu.shutdown();
    // Release the mouse grab while the window exists.
    m_controller.reset();
    m_hud.reset();
    m_session.end();
    m_interaction.reset();
    m_effects.reset();
    m_worldRender = nullptr;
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

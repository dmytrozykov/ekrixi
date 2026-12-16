#include "game.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include <bx/math.h>
#include <imgui.h>

#include "world/basic_generator.hpp"
#include "world/flat_generator.hpp"

namespace ekrixi
{

namespace
{

using core::F32;
using core::F64;

using core::msSince;

// How far the player reaches, in blocks.
constexpr F32 kReach = 5.0F;
// Delay between blocks placed while the button is held, in seconds.
constexpr F32 kEditRepeat = 0.2F;

static_assert(gameplay::kCrackStages ==
                  world_renderer::WorldRenderSystem::kCrackStages,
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
    m_inventory = gameplay::Inventory([this](world::BlockId id)
                                      { return m_blocks.maxStack(id); });

    m_worldRender =
        std::make_unique<world_renderer::WorldRenderSystem>(m_blocks, m_jobs);
    if (!m_worldRender->init())
    {
        SDL_Log("Failed to set up chunk rendering");
        return false;
    }

    m_controller = std::make_unique<controls::FreeFlyController>(window());
    m_walk = std::make_unique<controls::WalkController>(window());

    // The world is made when the player presses Play.
    if (!m_menu.init(window(), *m_renderer, m_settings, m_setup))
    {
        return false;
    }
    // The HUD borrows the menu's RmlUi setup.
    if (!m_hud.init(window(), *m_renderer, m_blocks, m_inventory, m_health))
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
    if (!(mouseEvent && m_walk->captured()))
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
        if (event.key.key == SDLK_ESCAPE && !event.key.repeat)
        {
            handleEscape();
        }
        else if (event.key.scancode ==
                     m_settings.keys[controls::KeyAction::Inventory] &&
                 !event.key.repeat && m_state == GameState::Playing &&
                 m_world && !m_flying)
        {
            setInventoryOpen(!m_hud.inventoryOpen());
        }
#if EKRIXI_DEBUG_OVERLAY
        else if (event.key.key == SDLK_F2 && !event.key.repeat)
        {
            m_showDebug = !m_showDebug;
        }
#endif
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

void Game::setInventoryOpen(bool open)
{
    if (open == m_hud.inventoryOpen())
    {
        return;
    }
    m_hud.setInventoryOpen(open);
    m_breaking.reset();
    // The cursor is for the inventory screen while it is open.
    m_walk->setCaptured(!open && !m_flying && m_state == GameState::Playing);
    // The click that closed it must not also break a block.
    m_editCooldown = kEditRepeat;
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
    // A fly-look in progress holds the mouse too.
    m_controller->release();
    m_walk->setCaptured(false);
    m_menu.show(ui::Menu::Screen::Pause);
}

void Game::resumeGame()
{
    m_state = GameState::Playing;
    m_menu.show(ui::Menu::Screen::None);
    if (!m_flying)
    {
        m_walk->setCaptured(true);
    }
    // The click on Continue must not also break the block under the crosshair.
    m_editCooldown = kEditRepeat;
}

void Game::enterMainMenu()
{
    m_hud.setInventoryOpen(false);
    m_world.reset();
    m_worldRender->reset();
    m_drops.clear();
    m_particles.clear();
    m_leafParticles.clear();
    m_treeFalls.clear();
    m_target.reset();
    m_state = GameState::MainMenu;
    m_walk->setCaptured(false);
    m_menu.show(ui::Menu::Screen::Main);
}

void Game::applyMenuAction()
{
    switch (m_menu.takeAction())
    {
    case ui::Menu::Action::Play:
        startGame();
        break;
    case ui::Menu::Action::Resume:
        resumeGame();
        break;
    case ui::Menu::Action::MainMenu:
        enterMainMenu();
        break;
    case ui::Menu::Action::Exit:
        quit();
        break;
    case ui::Menu::Action::None:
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
    if (m_state != GameState::Playing)
    {
        // Menus: the world, if there is one, stands still.
        m_target.reset();
        m_timings.updateMs = msSince(start);
        return;
    }
    updateMode();
    if (m_flying)
    {
        updateFly(dt);
    }
    else
    {
        updateWalk(dt);
    }
    updateDrops(dt);
    m_timings.updateMs = msSince(start);
}

void Game::updateDrops(F32 dt)
{
    if (!m_world)
    {
        return;
    }
    const world::World& world = *m_world;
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
    updateLeaves(dt);
    for (const gameplay::FallingTree& tree :
         m_treeFalls.step(dt, [&world](core::I32 x, core::I32 y, core::I32 z)
                          { return world.isSolid(x, y, z); }))
    {
        landTree(tree);
    }
    if (!m_flying)
    {
        // Picked up by the middle of the body.
        const auto& feet = m_player.position();
        m_drops.collect(
            {feet[0], feet[1] + (m_player.eyeHeight() * 0.5), feet[2]},
            m_inventory);
    }
}

void Game::updateLeaves(F32 dt)
{
    const world::BlockId leaves = m_blocks.find("leaves");
    const int distance = leafParticleDistance(m_settings.particleQuality);
    if (distance <= 0 || leaves == world::kAir)
    {
        return;
    }
    // Every clump of leaves lets go of a leaf now and then.
    constexpr F32 kLeavesPerSecond = 0.15F;
    const F32 chance = kLeavesPerSecond * dt;
    const auto uniform = [this](F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(m_debrisRandom);
    };
    m_worldRender->forEachLeafSpot(
        m_camera.position(), static_cast<F32>(distance),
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
                     leaves, static_cast<core::U8>(m_debrisRandom() & 0xFFU)),
                 .gravity = 0.1F,
                 .drag = 1.5F,
                 .flutter = 2.0F});
        });
}

F32 Game::chopFactor(const gameplay::Cell& cell) const
{
    // A tree of this many blocks takes the block's own time to chop.
    constexpr F32 kUsualHeight = 4.0F;
    const world::World& world = *m_world;
    if (!m_blocks.crown(world.block(cell.x, cell.y, cell.z)))
    {
        return 1.0F;
    }
    const auto trunk =
        gameplay::findTrunk([&world](core::I32 x, core::I32 y, core::I32 z)
                            { return world.block(x, y, z); }, cell);
    return trunk ? static_cast<F32>(trunk->height) / kUsualHeight : 1.0F;
}

void Game::fellTree(const gameplay::Cell& cell)
{
    const world::World& world = *m_world;
    const auto trunk =
        gameplay::findTrunk([&world](core::I32 x, core::I32 y, core::I32 z)
                            { return world.block(x, y, z); }, cell);
    if (!trunk)
    {
        return;
    }
    for (int i = 0; i < trunk->height; ++i)
    {
        m_world->setBlock(trunk->x, trunk->bottomY + i, trunk->z, world::kAir);
    }

    // The crown it had standing: grown from the same seed.
    world::TreeCrown crown = world::growCrown(
        world::crownSeed(trunk->x, trunk->bottomY + trunk->height - 1,
                         trunk->z),
        {0.5F, 0.0F, 0.5F}, trunk->height, m_setup.crown);
    const world_renderer::ChunkMeshData mesh =
        world_renderer::meshTree(m_blocks, trunk->block, trunk->height, crown);

    // It falls away from the player.
    const bx::Vec3 eye = m_camera.position();
    const core::U32 id = m_treeFalls.start(
        *trunk, std::move(crown), (static_cast<F32>(trunk->x) + 0.5F) - eye.x,
        (static_cast<F32>(trunk->z) + 0.5F) - eye.z);
    m_worldRender->uploadTree(id, mesh);
    spawnDebris(trunk->block, {.x = trunk->x, .y = cell.y, .z = trunk->z});
}

void Game::landTree(const gameplay::FallingTree& tree)
{
    m_worldRender->removeTree(tree.id);
    const world::World& world = *m_world;
    const auto uniform = [this](F32 low, F32 high)
    {
        return std::uniform_real_distribution<F32>(low, high)(m_debrisRandom);
    };
    const gameplay::TreeItems items{.log =
                                        m_blocks.drop(tree.trunk.block, 0.0F),
                                    .leaves = m_blocks.find("leaves"),
                                    .stick = m_blocks.find("stick")};
    for (const gameplay::FellDrop& drop : gameplay::fellDrops(
             tree, items, [&world](core::I32 x, core::I32 y, core::I32 z)
             { return world.isSolid(x, y, z); }, m_debrisRandom))
    {
        m_drops.spawnItem(
            drop.block, drop.position,
            {uniform(-0.6F, 0.6F), uniform(0.5F, 1.5F), uniform(-0.6F, 0.6F)});
    }

    // A shower of leaves where the crown hit the ground.
    if (items.leaves == world::kAir ||
        m_settings.particleQuality == ParticleQuality::Low)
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
                     items.leaves,
                     static_cast<core::U8>(m_debrisRandom() & 0xFFU)),
                 .gravity = 0.3F,
                 .drag = 1.0F,
                 .flutter = 3.0F});
        }
    }
}

void Game::spawnDebris(world::BlockId block, const gameplay::Cell& cell)
{
    int pieces = 6;
    F32 size = 0.2F;
    switch (m_settings.particleQuality)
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
        return std::uniform_real_distribution<F32>(low, high)(m_debrisRandom);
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
                 block, static_cast<core::U8>(m_debrisRandom() & 0xFFU))});
    }
}

void Game::updateMode()
{
    if (m_settings.flyMode == m_flying)
    {
        return;
    }
    m_flying = m_settings.flyMode;
    if (m_flying)
    {
        m_walk->setCaptured(
            false); // flying looks while the right button is held
        return;
    }
    // Land where the camera is: its eyes are the player's eyes.
    const bx::Vec3 eye = m_camera.position();
    m_player.setPosition({eye.x, eye.y - m_player.eyeHeight(), eye.z});
    m_controller->release();
    m_walk->setCaptured(true);
}

void Game::updateWalk(F32 dt)
{
    const controls::WalkMotion motion =
        m_walk->update(input(), m_settings.keys);
    if (m_hud.inventoryOpen() && m_walk->captured())
    {
        m_walk->setCaptured(false); // Tab must not take the cursor back
    }
    m_camera.rotate(motion.yaw, motion.pitch);
    if (!m_world)
    {
        return;
    }

    const world::World& world = *m_world;
    m_player.update(dt, motion, m_camera.yaw(),
                    [&world](core::I32 x, core::I32 y, core::I32 z)
                    { return world.isSolid(x, y, z); });
    m_health.damage(gameplay::fallDamage(m_player.takeLanding()));
    if (m_health.dead())
    {
        m_health.reset();
        m_bob = {};
        m_breaking.reset();
        m_player.setPosition(findSpawn());
    }
    const auto& feet = m_player.position();
    m_camera.setPosition({static_cast<F32>(feet[0]),
                          static_cast<F32>(feet[1] + m_player.eyeHeight()),
                          static_cast<F32>(feet[2])});
    updateEdit(dt); // aims from the real eye position

    // Sway the view after aiming; the next frame starts from the real eye
    // again.
    const auto& vel = m_player.velocity();
    const auto bob = m_bob.update(
        dt, static_cast<F32>(std::hypot(vel[0], vel[2])), m_player.onGround());
    m_camera.translate(bx::add(bx::mul(m_camera.right(), bob.right),
                               bx::Vec3{0.0F, bob.up, 0.0F}));
}

void Game::updateEdit(F32 dt)
{
    m_target.reset();
    m_hint.clear();
    if (!m_walk->captured())
    {
        m_breaking.reset();
        return;
    }

    const controls::InputState& in = input();
    for (std::size_t i = 0; i < gameplay::Inventory::kHotbar; ++i)
    {
        if (in.wasKeyPressed(static_cast<SDL_Scancode>(SDL_SCANCODE_1 + i)))
        {
            m_inventory.select(i);
        }
    }
    // Scrolling down (negative) moves to the next slot.
    m_inventory.scroll(-static_cast<int>(std::lround(in.mouseWheel())));

    m_target = world::raycast(*m_world, m_blocks, m_camera.position(),
                              m_camera.forward(), kReach);
    m_targetExposed = {};
    if (m_target)
    {
        for (const world::Face face : world::kAllFaces)
        {
            const std::array<int, 3> n = world::offset(face);
            m_targetExposed.at(static_cast<std::size_t>(face)) =
                !m_blocks.isOpaque(m_world->block(m_target->x + n.at(0),
                                                  m_target->y + n.at(1),
                                                  m_target->z + n.at(2)));
        }
        if (m_blocks.isProp(m_target->block))
        {
            m_targetExposed.fill(true);
        }
        if (m_blocks.isPickup(m_target->block))
        {
            const std::string& label = m_blocks.label(m_target->block);
            m_hint = m_inventory.canAccept(m_target->block)
                         ? "[RMB] Pick up " + label
                         : label + " (inventory full)";
        }
    }

    m_editCooldown = std::max(0.0F, m_editCooldown - dt);
    const bool breakHeld =
        in.isMouseButtonDown(SDL_BUTTON_LEFT) && m_editCooldown <= 0.0F;
    // Some blocks (trunks) can't be broken without the right tool: aiming at
    // one is like aiming at nothing, so no cracks show and no progress builds.
    const world::BlockId held = m_inventory.current().block;
    std::optional<gameplay::Cell> cell;
    std::optional<F32> seconds;
    if (m_target)
    {
        seconds = m_blocks.breakSeconds(
            m_world->block(m_target->x, m_target->y, m_target->z), held);
        if (seconds)
        {
            cell = gameplay::Cell{
                .x = m_target->x, .y = m_target->y, .z = m_target->z};
            *seconds *= chopFactor(*cell);
        }
    }
    const bool broke = m_breaking.update(
        dt, cell, breakHeld, seconds.value_or(gameplay::kBreakSeconds));
    if (broke && cell)
    {
        breakBlock(*cell);
        return;
    }

    const bool placeNow =
        in.wasMousePressed(SDL_BUTTON_RIGHT) ||
        (in.isMouseButtonDown(SDL_BUTTON_RIGHT) && m_editCooldown <= 0.0F);
    if (!m_target || !placeNow)
    {
        return;
    }

    const world::RayHit& hit = *m_target;
    const world::BlockId targeted = m_world->block(hit.x, hit.y, hit.z);
    // Small things on the ground go straight into the bag.
    if (m_blocks.isPickup(targeted))
    {
        if (m_inventory.canAccept(targeted))
        {
            m_inventory.add(targeted, 1);
            m_world->setBlock(hit.x, hit.y, hit.z, world::kAir);
            m_editCooldown = kEditRepeat;
        }
        return;
    }

    const world::BlockId block = m_inventory.current().block;
    // Aiming at tall grass (or the like) puts the block in its cell.
    const std::array<int, 3> step = m_blocks.isReplaceable(targeted)
                                        ? std::array<int, 3>{0, 0, 0}
                                        : world::offset(hit.face);
    const core::I32 px = hit.x + step.at(0);
    const core::I32 py = hit.y + step.at(1);
    const core::I32 pz = hit.z + step.at(2);
    const world::BlockId there = m_world->block(px, py, pz);
    const bool replaceable =
        m_blocks.isReplaceable(there) || m_blocks.isTranslucent(there);
    if (block != world::kAir && m_blocks.isPlaceable(block) && replaceable &&
        !(m_blocks.isSolid(block) && m_player.intersectsCell(px, py, pz)))
    {
        m_world->setBlock(px, py, pz, block);
        m_inventory.takeOne(m_inventory.selected());
        m_editCooldown = kEditRepeat;
    }
}

void Game::breakBlock(const gameplay::Cell& cell)
{
    const world::BlockId broken = m_world->block(cell.x, cell.y, cell.z);
    // A trunk takes the whole tree with it.
    if (m_blocks.crown(broken))
    {
        fellTree(cell);
        return;
    }
    m_world->setBlock(cell.x, cell.y, cell.z, world::kAir);
    spawnDrop(broken, cell);
    spawnDebris(broken, cell);

    // A pebble or tuft on top of it has nothing to stand on now.
    const gameplay::Cell above{.x = cell.x, .y = cell.y + 1, .z = cell.z};
    const world::BlockId onTop = m_world->block(above.x, above.y, above.z);
    if (m_blocks.needsSupport(onTop))
    {
        m_world->setBlock(above.x, above.y, above.z, world::kAir);
        spawnDrop(onTop, above);
    }
}

void Game::spawnDrop(world::BlockId block, const gameplay::Cell& cell)
{
    const world::BlockId item = m_blocks.drop(
        block, std::uniform_real_distribution<F32>(0.0F, 1.0F)(m_debrisRandom),
        m_inventory.current().block);
    if (item != world::kAir)
    {
        m_drops.spawnBreak(item, cell);
    }
}

void Game::updateFly(F32 dt)
{
    const controls::FlyMotion motion =
        m_controller->update(input(), m_settings.keys, dt);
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
}

void Game::generateWorld()
{
    // The old world's meshes live in the render system.
    m_world.reset();
    m_worldRender->reset(m_setup.crown);
    m_hud.setInventoryOpen(false);
    m_inventory.clear();
    m_health.reset();
    m_breaking.reset();
    m_drops.clear();
    m_particles.clear();
    m_leafParticles.clear();
    m_treeFalls.clear();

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
        m_blocks, m_jobs, std::move(generator),
        world::WorldConfig{.viewRadius = m_settings.renderDistance});

    // Start above the surface, looking slightly down, and drop in.
    const std::array<F64, 3> spawn = findSpawn();
    m_player.setPosition(spawn);
    m_camera = render::Camera();
    m_camera.setPosition({static_cast<F32>(spawn[0]),
                          static_cast<F32>(spawn[1] + m_player.eyeHeight()),
                          static_cast<F32>(spawn[2])});
    m_camera.rotate(0.0F, -0.3F);
    if (!m_flying)
    {
        m_walk->setCaptured(true);
    }
}

std::array<F64, 3> Game::findSpawn() const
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
    const bool hasSea = m_setup.kind == world::GeneratorKind::Basic;
    const auto sea = static_cast<F64>(m_setup.basic.seaLevel);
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
               : static_cast<F64>(m_setup.flatStone + m_setup.flatDirt + 1);
    return {static_cast<F64>(bestX) + 0.5, ground + 2.0,
            static_cast<F64>(bestZ) + 0.5};
}

void Game::updateClipPlanes()
{
    // Use settings if far clip is set higher, otherwise calculate from render
    // distance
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
        const auto bxCell = static_cast<core::I32>(std::floor(eye.x));
        const auto by = static_cast<core::I32>(std::floor(eye.y));
        const auto bz = static_cast<core::I32>(std::floor(eye.z));
        submerged =
            water != world::kAir && m_world->block(bxCell, by, bz) == water;
        // The top water block's surface is drawn a little below its top.
        if (submerged && m_world->block(bxCell, by + 1, bz) != water)
        {
            submerged =
                eye.y <
                static_cast<F32>(by + 1) -
                    world_renderer::WorldRenderSystem::kWaterSurfaceDrop;
        }
    }

    // The sea is the only water the generator makes, and it fills up to the
    // sea level. Below that level but out of the water (a cave), nothing is
    // seen through water, so there is nothing to tint.
    F32 level = world_renderer::WorldRenderSystem::kNoWater;
    if (m_setup.kind == world::GeneratorKind::Basic &&
        (submerged ||
         eye.y >= static_cast<F32>(m_setup.basic.seaLevel) -
                      world_renderer::WorldRenderSystem::kWaterSurfaceDrop))
    {
        level = static_cast<F32>(m_setup.basic.seaLevel) -
                world_renderer::WorldRenderSystem::kWaterSurfaceDrop;
    }
    m_worldRender->setWater({.level = level, .camera = eye});
    render::Renderer::setClearColor(submerged ? kDeepWater : kSky);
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
        if (SDL_GetClosestFullscreenDisplayMode(
                SDL_GetDisplayForWindow(win), width, height, 0.0F, true, &mode))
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
    m_worldRender->setLeafStyle(m_settings.leafStyle);
    m_worldRender->setFaceCulling(m_settings.faceCulling);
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
        const world::ColumnPriority priority = world_renderer::viewPriority(
            *m_world, m_camera.position(), frustum);
        m_world->update(m_camera.position(), priority);
        m_worldRender->update(*m_world, m_camera.position(), priority);
        m_timings.worldMs = msSince(worldStart);
        m_worldRender->draw(*m_renderer, frustum, m_camera.position());
        if (m_breaking.cell())
        {
            const gameplay::Cell& at = *m_breaking.cell();
            m_worldRender->drawCrack(*m_renderer, at.x, at.y, at.z,
                                     m_breaking.stage());
        }
        for (const gameplay::DropView& drop : m_drops.views())
        {
            m_worldRender->drawCube(*m_renderer, drop.block, drop.position,
                                    drop.rotation, drop.scale);
        }
        for (const gameplay::FallingTree& tree : m_treeFalls.trees())
        {
            m_worldRender->drawTree(*m_renderer, tree.id, tree.model());
        }
        m_particles.draw(*m_renderer, m_worldRender->debrisMeshes(),
                         m_worldRender->debrisMaterial());
        m_leafParticles.draw(*m_renderer, m_worldRender->debrisMeshes(),
                             m_worldRender->debrisMaterial());
    }

    bool generate = false;
#if EKRIXI_DEBUG_OVERLAY
    if (m_showDebug)
    {
        generate =
            m_debugOverlay.draw(*m_renderer, m_camera, m_world.get(),
                                *m_worldRender, m_settings, m_setup, m_timings);
    }
#endif

    // Under the menu, so it only shows while playing.
    if (m_world && m_state == GameState::Playing)
    {
        m_hud.draw(*m_renderer, m_target, m_targetExposed, m_camera,
                   m_renderer->aspect(), !m_flying && m_walk->captured(),
                   m_hint);
    }
    m_menu.render(*m_renderer);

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
        startGame();
    }
    else
    {
        applyMenuAction();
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
    // The menu draws through the renderer, so it goes first.
    m_menu.shutdown();
    // Release the mouse grab while the window exists.
    m_controller.reset();
    m_walk.reset();
    m_hud.reset();
    m_world.reset();
    m_worldRender.reset();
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

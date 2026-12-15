#include "game.hpp"

#include <cmath>

#include <bx/math.h>

namespace ekrixi
{

namespace
{

using core::F32;
using core::F64;
using core::U64;

// Rolling hills of grass over dirt over stone, with a tunnel and a cave cut
// through so there are faces buried deep inside the chunk and faces lining
// hollows.
void fillDemoTerrain(ekrixi::world::Chunk& chunk,
                     const ekrixi::world::BlockRegistry& registry)
{
    using namespace ekrixi::world;

    const BlockId grass = registry.find("grass");
    const BlockId dirt = registry.find("dirt");
    const BlockId stone = registry.find("stone");

    for (int z = 0; z < kChunkSize; ++z)
    {
        for (int x = 0; x < kChunkSize; ++x)
        {
            const auto fx = static_cast<F32>(x);
            const auto fz = static_cast<F32>(z);
            const F32 hillHeight = 15.0F + (4.0F * std::sin(fx * 0.25F)) +
                                   (3.0F * std::cos(fz * 0.2F)) +
                                   (2.0F * std::sin((fx + fz) * 0.3F));
            const int height = static_cast<int>(hillHeight);

            for (int y = 0; y <= height && y < kChunkSize; ++y)
            {
                BlockId block = stone;
                if (y == height)
                {
                    block = grass;
                }
                else if (y >= height - 3)
                {
                    block = dirt;
                }
                chunk.set(x, y, z, block);
            }
        }
    }

    for (int y = 0; y < kChunkSize; ++y)
    {
        for (int z = 0; z < kChunkSize; ++z)
        {
            for (int x = 0; x < kChunkSize; ++x)
            {
                const auto dy = static_cast<F32>(y - 8);
                const auto dz = static_cast<F32>(z - 16);
                const bool tunnel = (dy * dy) + (dz * dz) < 3.5F * 3.5F;

                const auto cx = static_cast<F32>(x - 22);
                const auto cy = static_cast<F32>(y - 12);
                const auto cz = static_cast<F32>(z - 10);
                const bool cave =
                    (cx * cx) + (cy * cy) + (cz * cz) < 6.0F * 6.0F;

                if (tunnel || cave)
                {
                    chunk.set(x, y, z, kAir);
                }
            }
        }
    }
}

using debug::ChunkMeshStats;

// Meshes the chunk (it has no neighbours yet) and uploads the result, if it
// changed since the last time. Otherwise returns `previous` untouched.
ChunkMeshStats remeshIfDirty(world::Chunk& chunk,
                             const world::BlockRegistry& blocks,
                             world::ChunkRenderer& chunkRenderer,
                             const ChunkMeshStats& previous)
{
    if (!chunk.isDirty())
    {
        return previous;
    }

    const U64 start = SDL_GetPerformanceCounter();
    const world::ChunkMeshData mesh = world::meshChunk(chunk, {}, blocks);
    const F64 ms = 1000.0 *
                   static_cast<F64>(SDL_GetPerformanceCounter() - start) /
                   static_cast<F64>(SDL_GetPerformanceFrequency());

    chunkRenderer.upload(chunk.position(), mesh);
    chunk.clearDirty();
    return {.faces = mesh.visibleFaces,
            .quads = mesh.quads,
            .verts = mesh.vertices.size(),
            .ms = ms};
}

} // namespace

Game::Game() : Application({.title = "ekrixi", .width = 1280, .height = 720}) {}

bool Game::onInit()
{
    m_renderer = std::make_unique<render::Renderer>();
    if (!m_renderer->init({.window = window(),
                           .vsync = true,
                           .clearColor = render::Color::fromRgba(0x303030ff)}))
    {
        return false;
    }

    // Blocks come from assets/blocks/*.json; their textures are stacked into
    // one array that the chunk shader indexes by layer.
    m_blocks.load("assets/blocks");

    m_chunkRenderer = std::make_unique<world::ChunkRenderer>();
    if (!m_chunkRenderer->init(m_blocks))
    {
        SDL_Log("Failed to set up chunk rendering");
        return false;
    }

    fillDemoTerrain(m_chunk, m_blocks);

    // Start outside the chunk, looking down at it.
    m_camera.setPosition({16.0F, 45.0F, -30.0F});
    m_camera.rotate(0.0F, -0.6F);
    m_controller = std::make_unique<controls::FreeFlyController>(window());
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
            m_renderer->setVsync(!m_renderer->vsync());
        }
        else if (event.key.key == SDLK_F && !event.key.repeat)
        {
            m_renderer->setWireframe(!m_renderer->wireframe());
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        m_renderer->resize(event.window.data1, event.window.data2);
        break;
    default:
        break;
    }
}

void Game::onUpdate(F32 dt)
{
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
}

void Game::onRender()
{
    m_renderer->beginFrame(m_camera);

    m_meshStats =
        remeshIfDirty(m_chunk, m_blocks, *m_chunkRenderer, m_meshStats);
    m_chunkRenderer->draw(*m_renderer);

#if EKRIXI_DEBUG_OVERLAY
    m_debugOverlay.draw(*m_renderer, m_camera, m_meshStats);
#endif

    m_renderer->endFrame();
}

void Game::onShutdown()
{
    m_controller.reset(); // releases the mouse grab while the window exists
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

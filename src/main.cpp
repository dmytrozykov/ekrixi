#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "controls/free_fly_controller.hpp"
#include "controls/input_state.hpp"
#include "core/core.hpp"
#include "render/render.hpp"
#include "world/block_registry.hpp"
#include "world/chunk.hpp"
#include "world/chunk_mesher.hpp"
#include "world/chunk_renderer.hpp"

namespace
{

using ekrixi::core::U32;
using ekrixi::core::U64;

using ekrixi::core::F32;
using ekrixi::core::F64;

constexpr int kWidth = 1280;
constexpr int kHeight = 720;

// Prints the version right-aligned on the top text row.
void drawVersion(ekrixi::render::Renderer& renderer)
{
    constexpr const char* kVersion = "v" EKRIXI_VERSION;
    constexpr int kMargin = 1;

    const int columns = renderer.stats().textColumns;
    const int x =
        columns - static_cast<int>(std::string_view(kVersion).size()) - kMargin;
    renderer.debugText(std::max(x, 0), 1, "{}", kVersion);
}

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

// What the overlay shows about the last mesh built.
struct MeshStats
{
    U32 faces = 0;
    U32 quads = 0;
    std::size_t verts = 0;
    F64 ms = 0.0;
};

// Meshes the chunk (it has no neighbours yet) and uploads the result, if it
// changed since the last time. Otherwise returns `previous` untouched.
MeshStats remeshIfDirty(ekrixi::world::Chunk& chunk,
                        const ekrixi::world::BlockRegistry& blocks,
                        ekrixi::world::ChunkRenderer& chunkRenderer,
                        const MeshStats& previous)
{
    if (!chunk.isDirty())
    {
        return previous;
    }

    const U64 start = SDL_GetPerformanceCounter();
    const ekrixi::world::ChunkMeshData mesh =
        ekrixi::world::meshChunk(chunk, {}, blocks);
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

int run(SDL_Window* window)
{
    // Declared first so it is destroyed last, after everything that holds GPU
    // resources.
    ekrixi::render::Renderer renderer;
    if (!renderer.init(
            {.window = window,
             .vsync = true,
             .clearColor = ekrixi::render::Color::fromRgba(0x303030ff)}))
    {
        return 1;
    }

    // Blocks come from assets/blocks/*.json; their textures are stacked into
    // one array that the chunk shader indexes by layer.
    ekrixi::world::BlockRegistry blocks;
    blocks.load("assets/blocks");

    ekrixi::world::ChunkRenderer chunkRenderer;
    if (!chunkRenderer.init(blocks))
    {
        SDL_Log("Failed to set up chunk rendering");
        return 1;
    }

    bool running = true;

    const auto freq = static_cast<F64>(SDL_GetPerformanceFrequency());
    U64 lastTicks = SDL_GetPerformanceCounter();

    F64 cpuMs = 0.0; // smoothed so the readout stays legible

    ekrixi::world::Chunk chunk;
    fillDemoTerrain(chunk, blocks);
    MeshStats meshStats;

    // Start outside the chunk, looking down at it.
    ekrixi::render::Camera camera;
    camera.setPosition({16.0F, 45.0F, -30.0F});
    camera.rotate(0.0F, -0.6F);
    ekrixi::controls::InputState input;
    ekrixi::controls::FreeFlyController controller(window);

    while (running)
    {
        input.beginFrame();

        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            input.handleEvent(event);

            switch (event.type)
            {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE)
                {
                    running = false;
                }
                else if (event.key.key == SDLK_V && !event.key.repeat)
                {
                    renderer.setVsync(!renderer.vsync());
                    cpuMs = 0.0; // restart smoothing at the new frame rate
                }
                else if (event.key.key == SDLK_F && !event.key.repeat)
                {
                    renderer.setWireframe(!renderer.wireframe());
                }
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                renderer.resize(event.window.data1, event.window.data2);
                break;
            default:
                break;
            }
        }

        const U64 nowTicks = SDL_GetPerformanceCounter();
        // Clamped so a stall (window drag, breakpoint) doesn't teleport the
        // camera.
        const auto dt = static_cast<F32>(
            std::min(static_cast<F64>(nowTicks - lastTicks) / freq, 0.1));
        lastTicks = nowTicks;

        controller.update(input, camera, dt);
        renderer.beginFrame(camera);

        meshStats = remeshIfDirty(chunk, blocks, chunkRenderer, meshStats);
        chunkRenderer.draw(renderer);

        const F64 frameMs = renderer.stats().cpuFrameMs;
        cpuMs = cpuMs == 0.0 ? frameMs : cpuMs + ((frameMs - cpuMs) * 0.05);

        const ekrixi::render::RendererInfo info = renderer.info();
        renderer.debugText(1, 1, "API: {}", info.apiName);
        renderer.debugText(1, 2, "GPU: {} (device 0x{:04x})", info.gpuVendor,
                           info.deviceId);
        renderer.debugText(1, 5, "FPS: {:.1f} ({:.2f} ms) vsync {} [V]",
                           cpuMs > 0.0 ? 1000.0 / cpuMs : 0.0, cpuMs,
                           renderer.vsync() ? "on" : "off");
        const bx::Vec3& camPos = camera.position();
        renderer.debugText(
            1, 6, "Cam: ({:.1f}, {:.1f}, {:.1f}) yaw {:.0f} pitch {:.0f}",
            camPos.x, camPos.y, camPos.z, bx::toDeg(camera.yaw()),
            bx::toDeg(camera.pitch()));
        renderer.debugText(
            1, 7, "[RMB] look  WASD/QE move  Shift fast  [F] wireframe");
        renderer.debugText(
            1, 8, "Chunk: {} faces -> {} quads, {} verts, mesh {:.2f} ms",
            meshStats.faces, meshStats.quads, meshStats.verts, meshStats.ms);
        drawVersion(renderer);

        renderer.endFrame();
    }

    return 0;
}

} // namespace

int main(int /*argc*/, char** /*argv*/)
{
#ifdef __linux__
    // Prefer native Wayland: XWayland can't lock the pointer, so mouse look
    // would stop at the screen edge. The catch is that Wayland Vulkan surfaces
    // lack the IMMEDIATE present mode, so vsync can't be turned off there; run
    // with SDL_VIDEODRIVER=x11 for that. SDL_VIDEODRIVER still wins.
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "wayland,x11",
                            SDL_HINT_DEFAULT);
#endif

    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window =
        SDL_CreateWindow("ekrixi", kWidth, kHeight,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);

    if (window == nullptr)
    {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    const int result = run(window);

    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

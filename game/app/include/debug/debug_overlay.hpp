#ifndef EKRIXI_DEBUG_DEBUG_OVERLAY_HPP
#define EKRIXI_DEBUG_DEBUG_OVERLAY_HPP

#include <array>
#include <cstddef>
#include <utility>
#include <vector>

#include "core/core.hpp"

namespace ekrixi::render
{
class Camera;
class Renderer;
} // namespace ekrixi::render

namespace ekrixi
{
struct Settings;
} // namespace ekrixi

namespace ekrixi::jobs
{
class JobSystem;
} // namespace ekrixi::jobs

namespace ekrixi::world
{
class World;
struct WorldSetup;
} // namespace ekrixi::world

namespace ekrixi::world_renderer
{
class ChunkRenderer;
struct TerrainLodStats;
} // namespace ekrixi::world_renderer

namespace ekrixi::debug
{

// Where the main thread's time went, measured by the game loop. The budget is
// one display refresh: with vsync on, a frame that needs more than that waits
// for the next refresh and shows as a dip.
struct FrameTimings
{
    core::F64 refreshHz = 60.0;
    core::F64 budgetMs = 1000.0 / 60.0;
    core::F64 updateMs = 0.0; // onUpdate without streaming (player, gameplay)
    core::F64 worldMs = 0.0;  // streaming in onUpdate, plus mesh uploads
    core::F64 renderMs = 0.0; // the rest of onRender (draw calls, UI)
};

// A collapsible ImGui window with renderer info, frame time and frame budget,
// camera and world streaming stats on a Stats tab, the game Settings on
// another, plus the renderer toggles, and a World tab to choose a generator and
// generate a world (none exists until then).
// Only built when EKRIXI_DEBUG_OVERLAY is ON (the ship preset turns it off), so
// callers guard their use of it with
// `#if EKRIXI_DEBUG_OVERLAY`.
class DebugOverlay
{
public:
    // Submits the window; call between Renderer::beginFrame() and endFrame().
    // `timings.renderMs` is the previous frame's, as this one isn't built yet.
    // `world` is null until one is generated. The World tab edits `setup`;
    // returns true on the frame its Generate button is pressed.
    [[nodiscard]] bool draw(render::Renderer& renderer,
                            const render::Camera& camera, world::World* world,
                            world_renderer::ChunkRenderer& chunks,
                            const world_renderer::TerrainLodStats& tiles,
                            const jobs::JobSystem& jobs, Settings& settings,
                            world::WorldSetup& setup,
                            const FrameTimings& timings);

private:
    // The World tab's contents; true when Generate is pressed.
    static bool worldTab(world::WorldSetup& setup, bool hasWorld);

    // Resolutions the primary display supports, largest first; filled on first
    // use.
    std::vector<std::pair<int, int>> m_resolutions;

    static constexpr std::size_t kHistorySize = 240;

    core::F64 m_cpuMs = 0.0; // smoothed so the readout stays legible
    // Raw frame times in ms, oldest overwritten first (ring buffer).
    std::array<float, kHistorySize> m_history{};
    // CPU time the frame actually used (work, not waiting for vsync), in ms.
    std::array<float, kHistorySize> m_usedHistory{};
    // bgfx's CPU submit time and the GPU time, in ms.
    std::array<float, kHistorySize> m_cpuHistory{};
    std::array<float, kHistorySize> m_gpuHistory{};
    std::size_t m_historyNext = 0;
    bool m_lastVsync = true;
};

} // namespace ekrixi::debug

#endif // EKRIXI_DEBUG_DEBUG_OVERLAY_HPP

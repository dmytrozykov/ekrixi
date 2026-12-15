#ifndef EKRIXI_DEBUG_DEBUG_OVERLAY_HPP
#define EKRIXI_DEBUG_DEBUG_OVERLAY_HPP

#include <array>
#include <cstddef>

#include "core/core.hpp"

namespace ekrixi::render
{
class Camera;
class Renderer;
} // namespace ekrixi::render

namespace ekrixi::debug
{

// What the overlay shows about the last chunk mesh built.
struct ChunkMeshStats
{
    core::U32 faces = 0;
    core::U32 quads = 0;
    std::size_t verts = 0;
    core::F64 ms = 0.0;
};

// A collapsible ImGui window with renderer info, frame time, camera and mesh
// stats, plus the renderer toggles. Only built when EKRIXI_DEBUG_OVERLAY is ON
// (the ship preset turns it off), so callers guard their use of it with
// `#if EKRIXI_DEBUG_OVERLAY`.
class DebugOverlay
{
public:
    // Submits the window; call between Renderer::beginFrame() and endFrame().
    void draw(render::Renderer& renderer, const render::Camera& camera,
              const ChunkMeshStats& meshStats);

private:
    static constexpr std::size_t kHistorySize = 240;

    core::F64 m_cpuMs = 0.0; // smoothed so the readout stays legible
    // Raw frame times in ms, oldest overwritten first (ring buffer).
    std::array<float, kHistorySize> m_history{};
    std::size_t m_historyNext = 0;
    bool m_lastVsync = true;
};

} // namespace ekrixi::debug

#endif // EKRIXI_DEBUG_DEBUG_OVERLAY_HPP

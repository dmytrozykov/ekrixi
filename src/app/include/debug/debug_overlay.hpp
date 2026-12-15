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

namespace ekrixi::world
{
class World;
} // namespace ekrixi::world

namespace ekrixi::debug
{

// A collapsible ImGui window with renderer info, frame time, camera and mesh
// stats, world streaming stats and the view radius, plus the renderer toggles.
// Only built when EKRIXI_DEBUG_OVERLAY is ON (the ship preset turns it off), so
// callers guard their use of it with
// `#if EKRIXI_DEBUG_OVERLAY`.
class DebugOverlay
{
public:
    // Submits the window; call between Renderer::beginFrame() and endFrame().
    void draw(render::Renderer& renderer, const render::Camera& camera,
              world::World& world);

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

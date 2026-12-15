#include "debug/debug_overlay.hpp"

#include <bx/math.h>
#include <imgui.h>

#include "render/render.hpp"
#include "world/world.hpp"

namespace ekrixi::debug
{

namespace
{

constexpr float kMargin = 8.0F;
constexpr core::F64 kSmoothing = 0.05;
constexpr int kMinViewRadius = 2;
constexpr int kMaxViewRadius = 16;

} // namespace

void DebugOverlay::draw(render::Renderer& renderer,
                        const render::Camera& camera, world::World& world)
{
    // Restart smoothing when vsync changes, as the frame rate jumps.
    if (renderer.vsync() != m_lastVsync)
    {
        m_lastVsync = renderer.vsync();
        m_cpuMs = 0.0;
    }
    const render::FrameStats stats = renderer.stats();
    const core::F64 frameMs = stats.cpuFrameMs;
    m_cpuMs =
        m_cpuMs == 0.0 ? frameMs : m_cpuMs + ((frameMs - m_cpuMs) * kSmoothing);

    m_history.at(m_historyNext) = static_cast<float>(frameMs);
    m_historyNext = (m_historyNext + 1) % kHistorySize;

    ImGui::SetNextWindowPos({kMargin, kMargin}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6F);
    // The title bar's arrow (or a double click on it) collapses the window.
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Debug", nullptr, kFlags))
    {
        ImGui::End();
        return;
    }

    const render::RendererInfo info = renderer.info();
    ImGui::Text("ekrixi v%s", EKRIXI_VERSION);
    ImGui::Text("API: %s", info.apiName);
    ImGui::Text("GPU: %s (device 0x%04x)", info.gpuVendor, info.deviceId);
    ImGui::Separator();

    ImGui::Text("FPS: %.1f (%.2f ms)", m_cpuMs > 0.0 ? 1000.0 / m_cpuMs : 0.0,
                m_cpuMs);
    // The oldest sample is at m_historyNext, so the graph scrolls left.
    ImGui::PlotLines("##frametime", m_history.data(),
                     static_cast<int>(kHistorySize),
                     static_cast<int>(m_historyNext), "frame time (ms)", 0.0F,
                     33.3F, {240.0F, 50.0F});
    ImGui::Text("CPU: %.2f ms", stats.cpuSubmitMs);
    if (stats.gpuMs > 0.0)
    {
        ImGui::Text("GPU: %.2f ms", stats.gpuMs);
    }
    else
    {
        ImGui::TextDisabled("GPU: n/a");
    }
    bool vsync = renderer.vsync();
    if (ImGui::Checkbox("VSync [V]", &vsync))
    {
        renderer.setVsync(vsync);
    }
    bool wireframe = renderer.wireframe();
    if (ImGui::Checkbox("Wireframe [F]", &wireframe))
    {
        renderer.setWireframe(wireframe);
    }
    ImGui::Separator();

    const bx::Vec3& pos = camera.position();
    ImGui::Text("Cam: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
    ImGui::Text("Yaw %.0f  Pitch %.0f", bx::toDeg(camera.yaw()),
                bx::toDeg(camera.pitch()));

    const world::WorldStats& ws = world.stats();
    ImGui::Text("Chunk: (%d, %d, %d)", ws.center.x, ws.center.y, ws.center.z);
    ImGui::Text("%zu chunks in %zu columns, %zu meshes", ws.chunks, ws.columns,
                ws.meshes);
    ImGui::Text("Pending: %d columns, %d meshes", ws.pendingColumns,
                ws.pendingMeshes);
    ImGui::Text("Generate %.2f ms, mesh %.2f ms", ws.generateMs, ws.meshMs);
    int radius = world.viewRadius();
    if (ImGui::SliderInt("View radius", &radius, kMinViewRadius,
                         kMaxViewRadius))
    {
        world.setViewRadius(radius);
    }
    ImGui::Separator();
    ImGui::TextDisabled("[RMB] look  WASD/QE move  Shift fast");
    ImGui::End();
}

} // namespace ekrixi::debug

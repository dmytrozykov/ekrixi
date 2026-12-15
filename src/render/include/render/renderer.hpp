#ifndef EKRIXI_RENDER_RENDERER_HPP
#define EKRIXI_RENDER_RENDERER_HPP

#include <memory>

#include "core/core.hpp"
#include "render/camera.hpp"
#include "render/material.hpp"
#include "render/material_property_block.hpp"
#include "render/mesh.hpp"
#include "render/types.hpp"

struct SDL_Window;
union SDL_Event; // NOLINT(readability-identifier-naming)

namespace ekrixi::render
{

class ImGuiBackend;

struct RendererDesc
{
    SDL_Window* window = nullptr;
    bool vsync = true;
    Color clearColor{};
};

struct RendererInfo
{
    const char* apiName = "";
    // bgfx only exposes PCI ids, not marketing names.
    const char* gpuVendor = "";
    core::U16 deviceId = 0;
};

struct FrameStats
{
    // Time between the last two frames.
    core::F64 cpuFrameMs = 0.0;
    // CPU time bgfx spent submitting the last finished frame.
    core::F64 cpuSubmitMs = 0.0;
    // GPU time of a recent frame; 0 when the device can't measure it.
    core::F64 gpuMs = 0.0;
};

// Owns the graphics device and draws what it is told to, immediate-mode:
// every frame the caller decides what is visible and submits it.
//
//   renderer.beginFrame(camera);
//   renderer.drawMesh(mesh, material, transform);   // as many as needed
//   ImGui::Text("hello");                           // UI, drawn on top
//   renderer.endFrame();
//
// Only one Renderer can exist at a time, and every render resource (Mesh,
// Texture, Shader, Material) must be destroyed before it, on the thread that
// created it.
class Renderer
{
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&) = delete;
    Renderer& operator=(Renderer&&) = delete;

    // Returns false (and logs why) if the device can't be created or a
    // Renderer already exists.
    bool init(const RendererDesc& desc);

    // Call when the window's size in pixels changes.
    void resize(int width, int height);

    void setVsync(bool enabled);
    [[nodiscard]] bool vsync() const;

    // Debug view that draws only triangle edges. Applies to meshes, not the UI.
    void setWireframe(bool enabled);
    [[nodiscard]] bool wireframe() const;

    // Clears the screen, sets up the camera for this frame's draws and starts
    // the UI frame: ImGui widgets can be submitted until endFrame().
    void beginFrame(const Camera& camera);

    // Draws `mesh` shaded by `material`, placed by `transform`. `overrides`
    // replaces some of the material's values for this draw only. Does nothing
    // for an empty mesh. The mesh, material and everything they refer to must
    // stay alive until endFrame().
    void drawMesh(const Mesh& mesh, const Material& material,
                  const Mat4& transform,
                  const MaterialPropertyBlock* overrides = nullptr);

    // Forwards a window event to the UI. Call for every event.
    void processEvent(const SDL_Event& event);

    // Draws the UI and presents the frame.
    void endFrame();

    // Width over height of the window, 1 while it has no size.
    [[nodiscard]] core::F32 aspect() const;

    [[nodiscard]] RendererInfo info() const;
    [[nodiscard]] FrameStats stats() const;

private:
    std::unique_ptr<ImGuiBackend> m_imgui;
    bool m_initialized = false;
    core::U32 m_resetFlags = 0;
    bool m_wireframe = false;
    int m_width = 0;
    int m_height = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_RENDERER_HPP

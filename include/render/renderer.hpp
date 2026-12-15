#ifndef EKRIXI_RENDER_RENDERER_HPP
#define EKRIXI_RENDER_RENDERER_HPP

#include <format>
#include <string>
#include <utility>

#include "core/core.hpp"
#include "render/camera.hpp"
#include "render/material.hpp"
#include "render/material_property_block.hpp"
#include "render/mesh.hpp"
#include "render/types.hpp"

struct SDL_Window;

namespace ekrixi::render
{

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
    // CPU time of the last finished frame.
    core::F64 cpuFrameMs = 0.0;
    // Size of the debug text grid.
    core::U16 textColumns = 0;
    core::U16 textRows = 0;
};

// Owns the graphics device and draws what it is told to, immediate-mode:
// every frame the caller decides what is visible and submits it.
//
//   renderer.beginFrame(camera);
//   renderer.drawMesh(mesh, material, transform);   // as many as needed
//   renderer.debugText(1, 1, "hello");
//   renderer.endFrame();
//
// Only one Renderer can exist at a time, and every render resource (Mesh,
// Texture, Shader, Material) must be destroyed before it, on the thread that
// created it.
class Renderer
{
public:
    Renderer() = default;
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

    // Debug view that draws only triangle edges.
    void setWireframe(bool enabled);
    [[nodiscard]] bool wireframe() const;

    // Clears the screen and sets up the camera for this frame's draws.
    void beginFrame(const Camera& camera);

    // Draws `mesh` shaded by `material`, placed by `transform`. `overrides`
    // replaces some of the material's values for this draw only. Does nothing
    // for an empty mesh. The mesh, material and everything they refer to must
    // stay alive until endFrame().
    void drawMesh(const Mesh& mesh, const Material& material,
                  const Mat4& transform,
                  const MaterialPropertyBlock* overrides = nullptr);

    // Text on the debug grid, formatted like std::format; (column, row) from
    // the top left. Cleared by beginFrame().
    template <typename... Args>
    void debugText(int column, int row, std::format_string<Args...> format,
                   Args&&... args)
    {
        debugTextRaw(column, row,
                     std::format(format, std::forward<Args>(args)...));
    }

    // Presents the frame.
    void endFrame();

    [[nodiscard]] RendererInfo info() const;
    [[nodiscard]] FrameStats stats() const;

private:
    void debugTextRaw(int column, int row, const std::string& text);

    bool m_initialized = false;
    core::U32 m_resetFlags = 0;
    core::U32 m_debugFlags = 0;
    int m_width = 0;
    int m_height = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_RENDERER_HPP

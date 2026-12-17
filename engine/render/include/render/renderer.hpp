#ifndef EKRIXI_RENDER_RENDERER_HPP
#define EKRIXI_RENDER_RENDERER_HPP

#include <cstdint>
#include <memory>
#include <vector>

#include "core/core.hpp"
#include "render/buffer_pool.hpp"
#include "render/camera.hpp"
#include "render/depth_pyramid.hpp"
#include "render/material.hpp"
#include "render/material_property_block.hpp"
#include "render/mesh.hpp"
#include "render/types.hpp"

struct SDL_Window;
union SDL_Event; // NOLINT(readability-identifier-naming)

namespace ekrixi::render
{

class ImGuiBackend;
class OcclusionPass;
class RmlRenderer;

enum class GraphicsApi : std::uint8_t
{
    Auto,
    Vulkan,
    Direct3D11,
    Direct3D12,
    Metal,
};

[[nodiscard]] const char* graphicsApiName(GraphicsApi api);

// A graphics adapter by its PCI ids; all zero leaves the choice to bgfx.
struct GpuId
{
    core::U16 vendorId = 0;
    core::U16 deviceId = 0;

    friend bool operator==(const GpuId&, const GpuId&) = default;
};

// bgfx only exposes PCI ids, not marketing names.
[[nodiscard]] const char* gpuVendorName(core::U16 vendorId);

struct RendererDesc
{
    SDL_Window* window = nullptr;
    bool vsync = true;
    Color clearColor{};
    // bgfx falls back to another one if the device can't be created.
    GraphicsApi api = GraphicsApi::Auto;
    GpuId gpu{};
};

struct RendererInfo
{
    const char* apiName = "";
    const char* gpuVendor = "";
    core::U16 deviceId = 0;
};

// How a pulled draw (see Renderer::drawPulled) turns a range of words into
// vertices: every item of `wordsPerItem` words yields `triangleVertices`
// vertices drawn as a triangle list, or `lineVertices` as a line list in the
// wireframe view. The vertex shader tells them apart by gl_VertexID.
struct PullLayout
{
    core::U32 wordsPerItem = 1;
    core::U32 triangleVertices = 0;
    core::U32 lineVertices = 0;
};

struct FrameStats
{
    // Time between the last two frames.
    core::F64 cpuFrameMs = 0.0;
    // CPU time bgfx spent submitting the last finished frame.
    core::F64 cpuSubmitMs = 0.0;
    // GPU time of a recent frame; 0 when the device can't measure it.
    core::F64 gpuMs = 0.0;
    // Bytes of GPU memory in use and available; 0 when the driver doesn't
    // report them. Buffers and textures bgfx knows of are counted below.
    core::U64 gpuMemoryUsed = 0;
    core::U64 gpuMemoryMax = 0;
    core::U64 textureMemory = 0;
    core::U64 renderTargetMemory = 0;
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

    // The APIs this build can run on, never Auto. Usable before init().
    [[nodiscard]] static std::vector<GraphicsApi> supportedApis();

    // The adapters the running API lists, which may be none. Needs init().
    [[nodiscard]] static std::vector<GpuId> gpus();

    // Call when the window's size in pixels changes.
    void resize(int width, int height);

    // The colour the screen is cleared to every frame.
    static void setClearColor(const Color& color);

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
    //
    // Draws in a row with the same material and no overrides share its
    // texture bindings, uniforms and state rather than setting them again;
    // drawing them one after another is cheapest.
    void drawMesh(const Mesh& mesh, const Material& material,
                  const Mat4& transform,
                  const MaterialPropertyBlock* overrides = nullptr);

    // Draws geometry that has no vertex or index buffer: the vertex shader
    // builds every vertex from `buffer`, read as the storage buffer b_pull
    // (shaders/pull.sh), and gl_VertexID. `layout` says how many vertices
    // each item of the buffer produces. The same sharing rules as drawMesh
    // apply. Does nothing for an empty buffer. Needs supportsPulling().
    void drawPulled(const PooledBuffer& buffer, const PullLayout& layout,
                    const Material& material, const Mat4& transform);

    // The same for `items` items of `buffer` from item `firstItem` on. The
    // range must lie inside the buffer; does nothing when it has no items.
    void drawPulled(const PooledBuffer& buffer, const PullLayout& layout,
                    const Material& material, const Mat4& transform,
                    core::U32 firstItem, core::U32 items);

    // Whether the device can run pulled draws: shaders that read storage
    // buffers and take their vertices from gl_VertexID.
    [[nodiscard]] static bool supportsPulling();

    // Whether the device can run occlusion culling.
    [[nodiscard]] static bool supportsOcclusionCulling();

    // Captures the depth of what is drawn, from the next beginFrame() on, so
    // occlusion() can tell what it hides. Off by default, and stays off where
    // unsupported.
    void setOcclusionCulling(bool enabled);

    [[nodiscard]] bool occlusionCulling() const { return m_occlusionCulling; }

    // Debug: keeps occlusion() as it is, however far the camera goes, to look
    // at what it hides from elsewhere.
    void setOcclusionFrozen(bool frozen);

    // The depth of a frame drawn a few frames ago; hides nothing while there
    // is none. What the camera's movement has uncovered since then may still
    // show as hidden.
    [[nodiscard]] const DepthPyramid& occlusion() const { return m_pyramid; }

    // Forwards a window event to the UI. Call for every event.
    void processEvent(const SDL_Event& event);

    // The render interface for an Rml context, which is drawn with
    // beginUi(). The context must be destroyed before the Renderer.
    [[nodiscard]] RmlRenderer& uiRenderer() const { return *m_rml; }

    // Starts the RmlUi pass: submits what is drawn so far and sets up the view
    // for the window's size. Call between beginFrame() and endFrame(), after
    // the world, then render the context; what it draws lands over the world
    // and under ImGui.
    void beginUi();

    // Draws the UI and presents the frame.
    void endFrame();

    // Width over height of the window, 1 while it has no size.
    [[nodiscard]] core::F32 aspect() const;

    [[nodiscard]] RendererInfo info() const;
    [[nodiscard]] FrameStats stats() const;

private:
    // The last draw, set up in bgfx but not submitted yet: whether it can
    // leave its material bound depends on the draw after it.
    struct PendingDraw
    {
        bool active = false;
        // Drawn without overrides, so its material's values are bound as is.
        bool shareable = false;
        bool wireframe = false;
        core::U16 program = kInvalidHandle;
        const Material* material = nullptr;
        core::U32 revision = 0;
    };

    [[nodiscard]] static bool canDraw(const Material& material);

    void bindMaterial(const Material& material,
                      const MaterialPropertyBlock* overrides) const;

    // Ends the main view, once per frame: nothing is drawn into it after.
    void finishScene();

    // Submits the pending draw, if any; `keepMaterial` leaves its textures,
    // uniforms and state set for the next draw.
    void flushDraw(bool keepMaterial);

    // Submits the previous draw and sets up the material and transform of a
    // new one; the caller then sets its buffers.
    void beginDraw(const Material& material,
                   const MaterialPropertyBlock* overrides,
                   const Mat4& transform);

    PendingDraw m_pending;
    std::unique_ptr<ImGuiBackend> m_imgui;
    std::unique_ptr<RmlRenderer> m_rml;
    // Null where occlusion culling is unsupported.
    std::unique_ptr<OcclusionPass> m_occlusionPass;
    DepthPyramid m_pyramid;
    bool m_occlusionCulling = false;
    bool m_occlusionFrozen = false;
    // This frame's main view is offscreen and not yet presented.
    bool m_sceneOffscreen = false;
    // This frame's camera.
    Mat4 m_viewProj;
    bx::Vec3 m_eye{0.0F, 0.0F, 0.0F};
    // The uniform of shaders/pull.sh.
    core::U16 m_pullUniform = kInvalidHandle;
    bool m_initialized = false;
    core::U32 m_resetFlags = 0;
    bool m_wireframe = false;
    int m_width = 0;
    int m_height = 0;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_RENDERER_HPP

#include "render/renderer.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bgfx/platform.h>
#include <bx/math.h>

#include "render/imgui_backend.hpp"
#include "render/native_window.hpp"
#include "render/occlusion_pass.hpp"
#include "render/profiler_callback.hpp"
#include "render/rml_renderer.hpp"

namespace ekrixi::render
{

namespace
{

using core::F32;
using core::F64;
using core::U16;
using core::U32;
using core::U64;
using core::U8;

constexpr bgfx::ViewId kMainView = 0;

// Storage buffer stage of b_pull, as declared in shaders/pull.sh.
constexpr U8 kPullStage = 7;

// A captured depth taken this far from the camera is of another place, as
// after spawning or a teleport.
constexpr F32 kMaxCaptureDrift = 4.0F;

// Only one bgfx instance can exist per process.
bool& rendererExists()
{
    static bool exists = false;
    return exists;
}

bgfx::RendererType::Enum toBgfxType(GraphicsApi api)
{
    switch (api)
    {
    case GraphicsApi::Vulkan:
        return bgfx::RendererType::Vulkan;
    case GraphicsApi::Direct3D11:
        return bgfx::RendererType::Direct3D11;
    case GraphicsApi::Direct3D12:
        return bgfx::RendererType::Direct3D12;
    case GraphicsApi::Metal:
        return bgfx::RendererType::Metal;
    case GraphicsApi::Auto:
        break;
    }
    // Count lets bgfx pick.
    return bgfx::RendererType::Count;
}

U64 toBgfxState(const RenderState& state)
{
    U64 flags = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
    if (state.depthWrite)
    {
        flags |= BGFX_STATE_WRITE_Z;
    }

    switch (state.depth)
    {
    case DepthTest::Always:
        flags |= BGFX_STATE_DEPTH_TEST_ALWAYS;
        break;
    case DepthTest::Less:
        flags |= BGFX_STATE_DEPTH_TEST_LESS;
        break;
    case DepthTest::LessEqual:
        flags |= BGFX_STATE_DEPTH_TEST_LEQUAL;
        break;
    }

    // Front faces wind clockwise, so back faces are the counter-clockwise ones.
    switch (state.cull)
    {
    case CullMode::None:
        break;
    case CullMode::Back:
        flags |= BGFX_STATE_CULL_CCW;
        break;
    case CullMode::Front:
        flags |= BGFX_STATE_CULL_CW;
        break;
    }

    if (state.blend == BlendMode::Alpha)
    {
        flags |= BGFX_STATE_BLEND_ALPHA;
    }
    return flags;
}

} // namespace

const char* graphicsApiName(GraphicsApi api)
{
    switch (api)
    {
    case GraphicsApi::Vulkan:
        return "Vulkan";
    case GraphicsApi::Direct3D11:
        return "Direct3D 11";
    case GraphicsApi::Direct3D12:
        return "Direct3D 12";
    case GraphicsApi::Metal:
        return "Metal";
    case GraphicsApi::Auto:
        break;
    }
    return "Auto";
}

const char* gpuVendorName(U16 vendorId)
{
    switch (vendorId)
    {
    case BGFX_PCI_ID_AMD:
        return "AMD";
    case BGFX_PCI_ID_NVIDIA:
        return "NVIDIA";
    case BGFX_PCI_ID_INTEL:
        return "Intel";
    case BGFX_PCI_ID_APPLE:
        return "Apple";
    case BGFX_PCI_ID_MICROSOFT:
        return "Microsoft";
    case BGFX_PCI_ID_SOFTWARE_RASTERIZER:
        return "Software";
    default:
        return "Unknown";
    }
}

std::vector<GraphicsApi> Renderer::supportedApis()
{
    // Must have shader profiles in cmake/Shaders.cmake. OpenGL is not offered:
    // choosing it segfaults on Linux.
#ifdef __APPLE__
    constexpr std::array kApis = {GraphicsApi::Metal};
#elif defined(_WIN32)
    constexpr std::array kApis = {GraphicsApi::Direct3D11,
                                  GraphicsApi::Direct3D12, GraphicsApi::Vulkan};
#else
    constexpr std::array kApis = {GraphicsApi::Vulkan};
#endif

    std::array<bgfx::RendererType::Enum, bgfx::RendererType::Count> types{};
    const U8 count = bgfx::getSupportedRenderers(static_cast<U8>(types.size()),
                                                 types.data());
    const std::span built(types.data(), count);

    std::vector<GraphicsApi> apis;
    for (const GraphicsApi api : kApis)
    {
        if (std::ranges::find(built, toBgfxType(api)) != built.end())
        {
            apis.push_back(api);
        }
    }
    return apis;
}

std::vector<GpuId> Renderer::gpus()
{
    const bgfx::Caps* caps = bgfx::getCaps();
    std::vector<GpuId> gpus;
    for (const auto& gpu : std::span(caps->gpu, caps->numGPUs))
    {
        gpus.push_back({.vendorId = gpu.vendorId, .deviceId = gpu.deviceId});
    }
    return gpus;
}

Renderer::Renderer() = default;

Renderer::~Renderer()
{
    if (m_initialized)
    {
        // Both free GPU resources, so they must go before bgfx.
        m_rml.reset();
        m_imgui.reset();
        if (m_occlusionPass != nullptr)
        {
            // The object itself outlives bgfx, see destroy().
            m_occlusionPass->destroy();
        }
        if (m_pullUniform != kInvalidHandle)
        {
            bgfx::destroy(bgfx::UniformHandle{m_pullUniform});
        }
        bgfx::shutdown();
        rendererExists() = false;
    }
}

bool Renderer::init(const RendererDesc& desc)
{
    if (m_initialized || rendererExists())
    {
        SDL_Log("A Renderer already exists");
        return false;
    }
    if (desc.window == nullptr)
    {
        SDL_Log("RendererDesc has no window");
        return false;
    }

    // Keeps bgfx from spawning its own render thread.
    bgfx::renderFrame();

    SDL_GetWindowSizeInPixels(desc.window, &m_width, &m_height);
    m_resetFlags = desc.vsync ? BGFX_RESET_VSYNC : 0U;

    bgfx::Init init;
    const std::vector<GraphicsApi> apis = supportedApis();
    const GraphicsApi api = std::ranges::find(apis, desc.api) != apis.end()
                                ? desc.api
                                : GraphicsApi::Auto;
    init.type = toBgfxType(api);
    init.vendorId = desc.gpu.vendorId;
    init.deviceId = desc.gpu.deviceId;
    init.resolution.width = static_cast<U32>(m_width);
    init.resolution.height = static_cast<U32>(m_height);
    init.resolution.reset = m_resetFlags;
    init.callback = detail::profilerCallback();

    if (!detail::fillPlatformData(desc.window, init.platformData))
    {
        SDL_Log("Failed to get native window handle");
        return false;
    }

    if (!bgfx::init(init))
    {
        SDL_Log("bgfx::init failed");
        return false;
    }
    m_initialized = true;
    rendererExists() = true;
    if (api != GraphicsApi::Auto && bgfx::getRendererType() != toBgfxType(api))
    {
        SDL_Log("%s is not available, using %s", graphicsApiName(api),
                bgfx::getRendererName(bgfx::getRendererType()));
    }

    m_pullUniform = bgfx::createUniform("u_pull", bgfx::UniformType::Vec4).idx;

    m_imgui = std::make_unique<ImGuiBackend>();
    if (!m_imgui->init(desc.window))
    {
        SDL_Log("Failed to set up ImGui");
        return false; // the destructor tears bgfx down
    }

    m_rml = std::make_unique<RmlRenderer>();
    if (!m_rml->init())
    {
        SDL_Log("Failed to set up the menu renderer");
        return false;
    }

    if (supportsOcclusionCulling())
    {
        m_occlusionPass = std::make_unique<OcclusionPass>();
        if (!m_occlusionPass->init())
        {
            SDL_Log("Failed to set up occlusion culling");
            m_occlusionPass->destroy();
            m_occlusionPass.reset();
        }
    }

    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                       desc.clearColor.toRgba(), 1.0F, 0);
    // Draws are submitted in the order they must be blended in (opaque first,
    // then translucent back to front); bgfx must not re-sort them.
    bgfx::setViewMode(kMainView, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(kMainView, 0, 0, static_cast<U16>(m_width),
                      static_cast<U16>(m_height));
    return true;
}

void Renderer::resize(int width, int height)
{
    m_width = width;
    m_height = height;
    bgfx::reset(static_cast<U32>(width), static_cast<U32>(height),
                m_resetFlags);
    bgfx::setViewRect(kMainView, 0, 0, static_cast<U16>(width),
                      static_cast<U16>(height));
}

void Renderer::setClearColor(const Color& color)
{
    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                       color.toRgba(), 1.0F, 0);
}

void Renderer::setVsync(bool enabled)
{
    if (enabled)
    {
        m_resetFlags |= BGFX_RESET_VSYNC;
    }
    else
    {
        m_resetFlags &= ~static_cast<U32>(BGFX_RESET_VSYNC);
    }
    bgfx::reset(static_cast<U32>(m_width), static_cast<U32>(m_height),
                m_resetFlags);
}

bool Renderer::vsync() const
{
    return (m_resetFlags & BGFX_RESET_VSYNC) != 0U;
}

void Renderer::setWireframe(bool enabled)
{
    m_wireframe = enabled;
}

bool Renderer::wireframe() const
{
    return m_wireframe;
}

F32 Renderer::aspect() const
{
    return m_height > 0 ? static_cast<F32>(m_width) / static_cast<F32>(m_height)
                        : 1.0F;
}

void Renderer::beginFrame(const Camera& camera)
{
    const F32 aspect = this->aspect();
    std::array<F32, 16> view{};
    std::array<F32, 16> proj{};
    camera.viewMatrix(view.data());
    camera.projMatrix(proj.data(), aspect, bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(kMainView, view.data(), proj.data());

    bx::mtxMul(m_viewProj.m.data(), view.data(), proj.data());
    m_eye = camera.position();
    m_sceneOffscreen = m_occlusionCulling;
    bgfx::setViewFrameBuffer(
        kMainView, m_sceneOffscreen ? m_occlusionPass->target()
                                    : bgfx::FrameBufferHandle{kInvalidHandle});
    if (!m_occlusionFrozen && !m_pyramid.empty() &&
        bx::distance(m_eye, m_occlusionPass->eye()) > kMaxCaptureDrift)
    {
        m_pyramid.clear();
    }

    // Makes sure the view is cleared even if nothing is drawn into it.
    bgfx::touch(kMainView);
    m_imgui->newFrame();
}

void Renderer::processEvent(const SDL_Event& event)
{
    m_imgui->processEvent(event);
}

namespace
{

// The entry called `name`, or nullptr.
template <typename Entries>
const typename Entries::value_type* findByName(const Entries& entries,
                                               const std::string& name)
{
    for (const auto& entry : entries)
    {
        if (entry.name == name)
        {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace

bool Renderer::canDraw(const Material& material)
{
    return material.m_shader != nullptr && material.m_shader->valid();
}

void Renderer::bindMaterial(const Material& material,
                            const MaterialPropertyBlock* overrides) const
{
    U32 stage = 0;
    for (const auto& slot : material.m_textures)
    {
        const auto* found = overrides != nullptr
                                ? findByName(overrides->m_textures, slot.name)
                                : nullptr;
        const Texture* texture =
            found != nullptr ? found->texture : slot.texture;
        if (texture != nullptr && texture->valid())
        {
            bgfx::setTexture(static_cast<U8>(stage),
                             bgfx::UniformHandle{slot.uniform},
                             bgfx::TextureHandle{texture->m_handle});
        }
        ++stage;
    }

    for (const auto& param : material.m_vectors)
    {
        const auto* found = overrides != nullptr
                                ? findByName(overrides->m_vectors, param.name)
                                : nullptr;
        bgfx::setUniform(bgfx::UniformHandle{param.uniform},
                         found != nullptr ? &found->value : &param.value);
    }

    U64 state = toBgfxState(material.state());
    if (m_wireframe)
    {
        state |= BGFX_STATE_PT_LINES;
    }
    bgfx::setState(state);
}

void Renderer::flushDraw(bool keepMaterial)
{
    if (!m_pending.active)
    {
        return;
    }
    // Keeping the bindings and state also keeps the draw's uniforms: bgfx
    // only moves past them when it discards the state.
    constexpr U8 kKeepMaterial =
        BGFX_DISCARD_ALL & ~(BGFX_DISCARD_BINDINGS | BGFX_DISCARD_STATE);
    bgfx::submit(kMainView, bgfx::ProgramHandle{m_pending.program}, 0,
                 keepMaterial ? kKeepMaterial : BGFX_DISCARD_ALL);
    m_pending.active = false;
}

void Renderer::beginDraw(const Material& material,
                         const MaterialPropertyBlock* overrides,
                         const Mat4& transform)
{
    // A block can change between draws without bgfx or us knowing, so draws
    // with one always bind their own values.
    const bool sameMaterial = m_pending.active && m_pending.shareable &&
                              overrides == nullptr &&
                              m_pending.material == &material &&
                              m_pending.revision == material.m_revision &&
                              m_pending.wireframe == m_wireframe;
    flushDraw(sameMaterial);
    if (!sameMaterial)
    {
        bindMaterial(material, overrides);
    }
    bgfx::setTransform(transform.m.data());
    m_pending = {.active = true,
                 .shareable = overrides == nullptr,
                 .wireframe = m_wireframe,
                 .program = material.m_shader->m_program,
                 .material = &material,
                 .revision = material.m_revision};
}

void Renderer::drawMesh(const Mesh& mesh, const Material& material,
                        const Mat4& transform,
                        const MaterialPropertyBlock* overrides)
{
    if (mesh.empty() || !canDraw(material))
    {
        return;
    }

    beginDraw(material, overrides, transform);
    bgfx::setVertexBuffer(0, bgfx::VertexBufferHandle{mesh.m_vertexBuffer});
    // bgfx's own wireframe flag would outline the UI too, so draw the edges.
    bgfx::setIndexBuffer(bgfx::IndexBufferHandle{
        m_wireframe ? mesh.m_lineIndexBuffer : mesh.m_indexBuffer});
}

void Renderer::drawPulled(const PooledBuffer& buffer, const PullLayout& layout,
                          const Material& material, const Mat4& transform)
{
    if (layout.wordsPerItem == 0)
    {
        return;
    }
    drawPulled(buffer, layout, material, transform, 0,
               buffer.m_count / layout.wordsPerItem);
}

void Renderer::drawPulled(const PooledBuffer& buffer, const PullLayout& layout,
                          const Material& material, const Mat4& transform,
                          U32 firstItem, U32 items)
{
    if (buffer.empty() || layout.wordsPerItem == 0 || items == 0 ||
        !canDraw(material))
    {
        return;
    }
    assert((static_cast<U64>(firstItem) + items) * layout.wordsPerItem <=
           buffer.m_count);

    beginDraw(material, nullptr, transform);
    // Offsets stay exact as floats while the page is under 2^24 words.
    const std::array<F32, 4> pull = {
        static_cast<F32>(buffer.m_first + (firstItem * layout.wordsPerItem)),
        m_wireframe ? 1.0F : 0.0F, 0.0F, 0.0F};
    bgfx::setUniform(bgfx::UniformHandle{m_pullUniform}, pull.data());
    bgfx::setBuffer(kPullStage, bgfx::DynamicIndexBufferHandle{buffer.m_buffer},
                    bgfx::Access::Read);
    bgfx::setVertexCount(
        items * (m_wireframe ? layout.lineVertices : layout.triangleVertices));
}

bool Renderer::supportsPulling()
{
    constexpr U64 kNeeded = BGFX_CAPS_VERTEX_ID | BGFX_CAPS_COMPUTE;
    return (bgfx::getCaps()->supported & kNeeded) == kNeeded;
}

void Renderer::beginUi()
{
    // The pending draw has bgfx state set that a submit on another view
    // would pick up.
    finishScene();
    m_rml->beginFrame(m_width, m_height);
}

void Renderer::endFrame()
{
    finishScene();
    m_imgui->render();
    const U32 frame = bgfx::frame();
    if (m_occlusionPass != nullptr)
    {
        m_occlusionPass->collect(frame, m_pyramid);
    }
}

void Renderer::finishScene()
{
    flushDraw(false);
    if (m_sceneOffscreen)
    {
        m_sceneOffscreen = false;
        m_occlusionPass->finish(static_cast<U32>(m_width),
                                static_cast<U32>(m_height), m_viewProj, m_eye,
                                !m_occlusionFrozen);
    }
}

bool Renderer::supportsOcclusionCulling()
{
    return OcclusionPass::supported();
}

void Renderer::setOcclusionCulling(bool enabled)
{
    enabled = enabled && m_occlusionPass != nullptr;
    if (!enabled && m_occlusionCulling)
    {
        m_occlusionPass->discard();
        m_pyramid.clear();
    }
    m_occlusionCulling = enabled;
}

void Renderer::setOcclusionFrozen(bool frozen)
{
    if (frozen && !m_occlusionFrozen && m_occlusionPass != nullptr)
    {
        // The capture on its way would replace the pyramid.
        m_occlusionPass->discard();
    }
    m_occlusionFrozen = frozen;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
RendererInfo Renderer::info() const
{
    const bgfx::Caps* caps = bgfx::getCaps();
    return {.apiName = bgfx::getRendererName(caps->rendererType),
            .gpuVendor = gpuVendorName(caps->vendorId),
            .deviceId = caps->deviceId};
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
FrameStats Renderer::stats() const
{
    const bgfx::Stats* stats = bgfx::getStats();
    FrameStats result;
    if (stats->cpuTimerFreq != 0)
    {
        const auto freq = static_cast<F64>(stats->cpuTimerFreq);
        result.cpuFrameMs =
            1000.0 * static_cast<F64>(stats->cpuTimeFrame) / freq;
        result.cpuSubmitMs =
            1000.0 * static_cast<F64>(stats->cpuTimeEnd - stats->cpuTimeBegin) /
            freq;
    }
    if (stats->gpuTimerFreq != 0)
    {
        result.gpuMs =
            1000.0 * static_cast<F64>(stats->gpuTimeEnd - stats->gpuTimeBegin) /
            static_cast<F64>(stats->gpuTimerFreq);
    }
    // bgfx reports a negative value for what the device can't tell.
    const auto bytes = [](std::int64_t value)
    {
        return value > 0 ? static_cast<core::U64>(value) : core::U64{0};
    };
    result.gpuMemoryUsed = bytes(stats->gpuMemoryUsed);
    result.gpuMemoryMax = bytes(stats->gpuMemoryMax);
    result.textureMemory = bytes(stats->textureMemoryUsed);
    result.renderTargetMemory = bytes(stats->rtMemoryUsed);
    return result;
}

} // namespace ekrixi::render

#include "render/renderer.hpp"

#include <array>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bgfx/platform.h>

#include "platform/native_window.hpp"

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

// Only one bgfx instance can exist per process.
bool& rendererExists()
{
    static bool exists = false;
    return exists;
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

Renderer::~Renderer()
{
    if (m_initialized)
    {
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
    init.type = bgfx::RendererType::Count;
    init.resolution.width = static_cast<U32>(m_width);
    init.resolution.height = static_cast<U32>(m_height);
    init.resolution.reset = m_resetFlags;

    if (!platform::fillPlatformData(desc.window, init.platformData))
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

    m_debugFlags = BGFX_DEBUG_TEXT;
    bgfx::setDebug(m_debugFlags);
    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                       desc.clearColor.toRgba(), 1.0F, 0);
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
    if (enabled)
    {
        m_debugFlags |= BGFX_DEBUG_WIREFRAME;
    }
    else
    {
        m_debugFlags &= ~static_cast<U32>(BGFX_DEBUG_WIREFRAME);
    }
    bgfx::setDebug(m_debugFlags);
}

bool Renderer::wireframe() const
{
    return (m_debugFlags & BGFX_DEBUG_WIREFRAME) != 0U;
}

void Renderer::beginFrame(const Camera& camera)
{
    const F32 aspect =
        m_height > 0 ? static_cast<F32>(m_width) / static_cast<F32>(m_height)
                     : 1.0F;
    std::array<F32, 16> view{};
    std::array<F32, 16> proj{};
    camera.viewMatrix(view.data());
    camera.projMatrix(proj.data(), aspect, bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(kMainView, view.data(), proj.data());

    // Makes sure the view is cleared even if nothing is drawn into it.
    bgfx::touch(kMainView);
    bgfx::dbgTextClear();
}

void Renderer::drawMesh(const Mesh& mesh, const Material& material,
                        const Mat4& transform,
                        const MaterialPropertyBlock* overrides)
{
    if (mesh.empty() || material.m_shader == nullptr ||
        !material.m_shader->valid())
    {
        return;
    }

    bgfx::setTransform(transform.m.data());
    bgfx::setVertexBuffer(0, bgfx::VertexBufferHandle{mesh.m_vertexBuffer});
    bgfx::setIndexBuffer(bgfx::IndexBufferHandle{mesh.m_indexBuffer});

    U32 stage = 0;
    for (const auto& slot : material.m_textures)
    {
        const Texture* texture = slot.texture;
        if (overrides != nullptr)
        {
            for (const auto& entry : overrides->m_textures)
            {
                if (entry.name == slot.name)
                {
                    texture = entry.texture;
                    break;
                }
            }
        }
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
        const Vec4* value = &param.value;
        if (overrides != nullptr)
        {
            for (const auto& entry : overrides->m_vectors)
            {
                if (entry.name == param.name)
                {
                    value = &entry.value;
                    break;
                }
            }
        }
        bgfx::setUniform(bgfx::UniformHandle{param.uniform}, value);
    }

    bgfx::setState(toBgfxState(material.state()));
    bgfx::submit(kMainView, bgfx::ProgramHandle{material.m_shader->m_program});
}

void Renderer::debugTextRaw(int column, int row, const std::string& text)
{
    bgfx::dbgTextPrintf(static_cast<U16>(column), static_cast<U16>(row), 0x0f,
                        "%s", text.c_str());
}

void Renderer::endFrame()
{
    bgfx::frame();
}

RendererInfo Renderer::info() const
{
    const bgfx::Caps* caps = bgfx::getCaps();
    return {.apiName = bgfx::getRendererName(caps->rendererType),
            .gpuVendor = gpuVendorName(caps->vendorId),
            .deviceId = caps->deviceId};
}

FrameStats Renderer::stats() const
{
    const bgfx::Stats* stats = bgfx::getStats();
    FrameStats result;
    if (stats->cpuTimerFreq != 0)
    {
        result.cpuFrameMs = 1000.0 * static_cast<F64>(stats->cpuTimeFrame) /
                            static_cast<F64>(stats->cpuTimerFreq);
    }
    result.textColumns = stats->textWidth;
    result.textRows = stats->textHeight;
    return result;
}

} // namespace ekrixi::render

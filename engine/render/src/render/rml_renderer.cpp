#include "render/rml_renderer.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bx/math.h>

#include "render/texture.hpp"

namespace ekrixi::render
{

namespace
{

using core::F32;
using core::U16;
using core::U32;

// Between the world (0) and ImGui (255).
constexpr bgfx::ViewId kRmlView = 254;

struct Geometry
{
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    U32 indexCount = 0;
};

bgfx::VertexLayout makeLayout()
{
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    return layout;
}

const bgfx::VertexLayout& vertexLayout()
{
    static const bgfx::VertexLayout kLayout = makeLayout();
    return kLayout;
}

// RmlUi texture handles are bgfx texture indices shifted by one, so that 0
// (no texture) stays free.
Rml::TextureHandle toTextureHandle(bgfx::TextureHandle handle)
{
    return static_cast<Rml::TextureHandle>(handle.idx) + 1;
}

bgfx::TextureHandle toBgfx(Rml::TextureHandle handle)
{
    return bgfx::TextureHandle{static_cast<U16>(handle - 1)};
}

U16 clampToU16(int value)
{
    return static_cast<U16>(std::clamp(value, 0, 0xFFFF));
}

} // namespace

RmlRenderer::~RmlRenderer()
{
    m_loaded.clear();
    if (bgfx::isValid(bgfx::TextureHandle{m_white}))
    {
        bgfx::destroy(bgfx::TextureHandle{m_white});
    }
    if (bgfx::isValid(bgfx::UniformHandle{m_sampler}))
    {
        bgfx::destroy(bgfx::UniformHandle{m_sampler});
    }
}

bool RmlRenderer::init()
{
    m_shader = Shader::load("rml");
    if (!m_shader.valid())
    {
        return false;
    }
    m_sampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler).idx;

    constexpr std::array<std::uint8_t, 4> kWhitePixel = {255, 255, 255, 255};
    m_white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8,
                                    BGFX_SAMPLER_NONE,
                                    bgfx::copy(kWhitePixel.data(), 4))
                  .idx;

    bgfx::setViewMode(kRmlView, bgfx::ViewMode::Sequential);
    return true;
}

void RmlRenderer::beginFrame(int width, int height)
{
    std::array<F32, 16> ortho{};
    bx::mtxOrtho(ortho.data(), 0.0F, static_cast<F32>(width),
                 static_cast<F32>(height), 0.0F, 0.0F, 1000.0F, 0.0F,
                 bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(kRmlView, nullptr, ortho.data());
    bgfx::setViewRect(kRmlView, 0, 0, clampToU16(width), clampToU16(height));
    m_scissorEnabled = false;
    m_hasTransform = false;
}

Rml::CompiledGeometryHandle
RmlRenderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                             Rml::Span<const int> indices)
{
    static_assert(sizeof(Rml::Vertex) == 20,
                  "Rml::Vertex no longer matches the vertex layout");
    if (vertices.empty() || indices.empty())
    {
        return 0;
    }

    auto geometry = std::make_unique<Geometry>();
    geometry->vertices = bgfx::createVertexBuffer(
        bgfx::copy(vertices.data(),
                   static_cast<U32>(vertices.size() * sizeof(Rml::Vertex))),
        vertexLayout());
    geometry->indices = bgfx::createIndexBuffer(
        bgfx::copy(indices.data(),
                   static_cast<U32>(indices.size() * sizeof(int))),
        BGFX_BUFFER_INDEX32);
    geometry->indexCount = static_cast<U32>(indices.size());
    return std::bit_cast<Rml::CompiledGeometryHandle>(geometry.release());
}

void RmlRenderer::RenderGeometry(Rml::CompiledGeometryHandle geometry,
                                 Rml::Vector2f translation,
                                 Rml::TextureHandle texture)
{
    const auto* compiled = std::bit_cast<const Geometry*>(geometry);
    if (compiled == nullptr)
    {
        return;
    }

    const Rml::Matrix4f model =
        (m_hasTransform ? m_transform : Rml::Matrix4f::Identity()) *
        Rml::Matrix4f::Translate(translation.x, translation.y, 0.0F);
    bgfx::setTransform(model.data());

    if (m_scissorEnabled)
    {
        bgfx::setScissor(m_scissorX, m_scissorY, m_scissorWidth,
                         m_scissorHeight);
    }
    // Premultiplied alpha.
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE,
                                         BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setTexture(0, bgfx::UniformHandle{m_sampler},
                     texture != 0 ? toBgfx(texture)
                                  : bgfx::TextureHandle{m_white});
    bgfx::setVertexBuffer(0, compiled->vertices);
    bgfx::setIndexBuffer(compiled->indices, 0, compiled->indexCount);
    bgfx::submit(kRmlView, bgfx::ProgramHandle{m_shader.m_program});
}

void RmlRenderer::ReleaseGeometry(Rml::CompiledGeometryHandle geometry)
{
    const std::unique_ptr<Geometry> compiled(
        std::bit_cast<Geometry*>(geometry));
    if (compiled)
    {
        bgfx::destroy(compiled->vertices);
        bgfx::destroy(compiled->indices);
    }
}

Rml::TextureHandle RmlRenderer::LoadTexture(Rml::Vector2i& textureDimensions,
                                            const Rml::String& source)
{
    textureDimensions = {0, 0};
    // Only the game's own .ktx textures; RmlUi hands them over as a path made
    // absolute against the document, so cut it back to "assets/...".
    const std::size_t start = source.find("assets/");
    if (start == Rml::String::npos || !source.ends_with(".ktx"))
    {
        SDL_Log("RmlUi: cannot load image %s (only .ktx textures)",
                source.c_str());
        return 0;
    }
    Texture texture =
        Texture::load2D(source.substr(start), TextureFilter::Point);
    if (!texture.valid())
    {
        return 0;
    }
    // Its size is not known here, and RmlUi only needs it for an image that
    // has no size of its own.
    textureDimensions = {16, 16};
    const Rml::TextureHandle handle = texture.imguiId();
    m_loaded.insert_or_assign(handle, std::move(texture));
    return handle;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
Rml::TextureHandle
RmlRenderer::GenerateTexture(Rml::Span<const Rml::byte> source,
                             Rml::Vector2i sourceDimensions)
{
    const bgfx::TextureHandle handle = bgfx::createTexture2D(
        clampToU16(sourceDimensions.x), clampToU16(sourceDimensions.y), false,
        1, bgfx::TextureFormat::RGBA8,
        BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
        bgfx::copy(source.data(), static_cast<U32>(source.size())));
    return bgfx::isValid(handle) ? toTextureHandle(handle) : 0;
}

void RmlRenderer::ReleaseTexture(Rml::TextureHandle texture)
{
    if (m_loaded.erase(texture) != 0)
    {
        return; // the Texture destroyed itself
    }
    if (texture != 0)
    {
        bgfx::destroy(toBgfx(texture));
    }
}

void RmlRenderer::EnableScissorRegion(bool enable)
{
    m_scissorEnabled = enable;
}

void RmlRenderer::SetScissorRegion(Rml::Rectanglei region)
{
    m_scissorX = clampToU16(region.Left());
    m_scissorY = clampToU16(region.Top());
    m_scissorWidth = clampToU16(region.Width());
    m_scissorHeight = clampToU16(region.Height());
}

void RmlRenderer::SetTransform(const Rml::Matrix4f* transform)
{
    m_hasTransform = transform != nullptr;
    if (transform != nullptr)
    {
        m_transform = *transform;
    }
}

} // namespace ekrixi::render

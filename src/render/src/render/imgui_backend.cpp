#include "render/imgui_backend.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <span>

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

namespace ekrixi::render
{

namespace
{

using core::F32;
using core::U16;
using core::U32;

// bgfx allows 256 views; the last one is drawn after all the others.
constexpr bgfx::ViewId kImGuiView = 255;

bgfx::VertexLayout makeLayout()
{
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    return layout;
}

// ImGui's texture ids are bgfx texture indices shifted by one, so that 0 stays
// invalid.
ImTextureID toTextureId(bgfx::TextureHandle handle)
{
    return static_cast<ImTextureID>(handle.idx) + 1;
}

bgfx::TextureHandle toHandle(ImTextureID id)
{
    return bgfx::TextureHandle{static_cast<U16>(id - 1)};
}

} // namespace

ImGuiBackend::~ImGuiBackend()
{
    if (!m_initialized)
    {
        return;
    }

    // Textures are still owned by ImGui's atlas; free the GPU side first.
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
    {
        if (texture->RefCount == 1)
        {
            destroyTexture(*texture);
        }
    }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (bgfx::isValid(bgfx::UniformHandle{m_sampler}))
    {
        bgfx::destroy(bgfx::UniformHandle{m_sampler});
    }
}

bool ImGuiBackend::init(SDL_Window* window)
{
    m_shader = Shader::load("imgui");
    if (!m_shader.valid())
    {
        return false;
    }
    m_sampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler).idx;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendRendererName = "ekrixi_bgfx";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset |
                       ImGuiBackendFlags_RendererHasTextures;

    if (!ImGui_ImplSDL3_InitForOther(window))
    {
        ImGui::DestroyContext();
        return false;
    }
    m_initialized = true;
    return true;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void ImGuiBackend::processEvent(const SDL_Event& event)
{
    ImGui_ImplSDL3_ProcessEvent(&event);
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void ImGuiBackend::newFrame()
{
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void ImGuiBackend::destroyTexture(ImTextureData& texture)
{
    if (texture.TexID != ImTextureID_Invalid)
    {
        bgfx::destroy(toHandle(texture.TexID));
    }
    texture.SetTexID(ImTextureID_Invalid);
    texture.SetStatus(ImTextureStatus_Destroyed);
}

void ImGuiBackend::updateTexture(ImTextureData& texture)
{
    switch (texture.Status)
    {
    case ImTextureStatus_WantCreate:
    {
        // Created without data and filled afterwards: bgfx makes a texture
        // that is created with data immutable, and ImGui keeps adding glyphs
        // to this one (WantUpdates below).
        const bgfx::TextureHandle handle = bgfx::createTexture2D(
            static_cast<U16>(texture.Width), static_cast<U16>(texture.Height),
            false, 1, bgfx::TextureFormat::RGBA8,
            BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, nullptr);
        bgfx::updateTexture2D(
            handle, 0, 0, 0, 0, static_cast<U16>(texture.Width),
            static_cast<U16>(texture.Height),
            bgfx::copy(texture.GetPixels(),
                       static_cast<U32>(texture.GetSizeInBytes())));
        texture.SetTexID(toTextureId(handle));
        texture.SetStatus(ImTextureStatus_OK);
        break;
    }
    case ImTextureStatus_WantUpdates:
    {
        // One rect covering everything that changed since the last upload.
        const ImTextureRect& rect = texture.UpdateRect;
        const auto bpp = static_cast<U32>(texture.BytesPerPixel);
        const size_t rowBytes = static_cast<size_t>(rect.w) * bpp;
        const bgfx::Memory* memory =
            bgfx::alloc(static_cast<U32>(rowBytes * rect.h));
        const std::span<std::byte> bytes(
            reinterpret_cast<std::byte*>(memory->data), memory->size);
        for (size_t row = 0; row < rect.h; ++row)
        {
            std::memcpy(
                bytes.subspan(row * rowBytes, rowBytes).data(),
                texture.GetPixelsAt(rect.x, rect.y + static_cast<int>(row)),
                rowBytes);
        }
        bgfx::updateTexture2D(toHandle(texture.TexID), 0, 0, rect.x, rect.y,
                              rect.w, rect.h, memory);
        texture.SetStatus(ImTextureStatus_OK);
        break;
    }
    case ImTextureStatus_WantDestroy:
        if (texture.UnusedFrames > 0)
        {
            destroyTexture(texture);
        }
        break;
    default:
        break;
    }
}

void ImGuiBackend::render()
{
    ImGui::Render();
    const ImDrawData* drawData = ImGui::GetDrawData();

    if (drawData->Textures != nullptr)
    {
        for (ImTextureData* texture : *drawData->Textures)
        {
            if (texture->Status != ImTextureStatus_OK)
            {
                updateTexture(*texture);
            }
        }
    }

    const F32 width = drawData->DisplaySize.x * drawData->FramebufferScale.x;
    const F32 height = drawData->DisplaySize.y * drawData->FramebufferScale.y;
    if (width <= 0.0F || height <= 0.0F)
    {
        return;
    }

    // Vertices are in window coordinates, not pixels.
    std::array<F32, 16> ortho{};
    const F32 x = drawData->DisplayPos.x;
    const F32 y = drawData->DisplayPos.y;
    bx::mtxOrtho(ortho.data(), x, x + drawData->DisplaySize.x,
                 y + drawData->DisplaySize.y, y, 0.0F, 1000.0F, 0.0F,
                 bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(kImGuiView, nullptr, ortho.data());
    bgfx::setViewRect(kImGuiView, 0, 0, static_cast<U16>(width),
                      static_cast<U16>(height));

    static const bgfx::VertexLayout kLayout = makeLayout();
    const ImVec2 clipOffset = drawData->DisplayPos;
    const ImVec2 clipScale = drawData->FramebufferScale;

    for (const ImDrawList* list : drawData->CmdLists)
    {
        const auto vertexCount = static_cast<U32>(list->VtxBuffer.Size);
        const auto indexCount = static_cast<U32>(list->IdxBuffer.Size);
        if (bgfx::getAvailTransientVertexBuffer(vertexCount, kLayout) <
                vertexCount ||
            bgfx::getAvailTransientIndexBuffer(indexCount) < indexCount)
        {
            break; // out of transient memory; drop the rest of the UI
        }

        bgfx::TransientVertexBuffer vertices{};
        bgfx::TransientIndexBuffer indices{};
        bgfx::allocTransientVertexBuffer(&vertices, vertexCount, kLayout);
        bgfx::allocTransientIndexBuffer(&indices, indexCount,
                                        sizeof(ImDrawIdx) == 4);
        std::memcpy(vertices.data, list->VtxBuffer.Data,
                    vertexCount * sizeof(ImDrawVert));
        std::memcpy(indices.data, list->IdxBuffer.Data,
                    indexCount * sizeof(ImDrawIdx));

        for (const ImDrawCmd& cmd : list->CmdBuffer)
        {
            if (cmd.UserCallback != nullptr)
            {
                continue; // nothing here uses callbacks
            }

            const F32 minX = (cmd.ClipRect.x - clipOffset.x) * clipScale.x;
            const F32 minY = (cmd.ClipRect.y - clipOffset.y) * clipScale.y;
            const F32 maxX = (cmd.ClipRect.z - clipOffset.x) * clipScale.x;
            const F32 maxY = (cmd.ClipRect.w - clipOffset.y) * clipScale.y;
            if (maxX <= minX || maxY <= minY || cmd.ElemCount == 0)
            {
                continue;
            }

            bgfx::setScissor(static_cast<U16>(bx::max(minX, 0.0F)),
                             static_cast<U16>(bx::max(minY, 0.0F)),
                             static_cast<U16>(maxX - bx::max(minX, 0.0F)),
                             static_cast<U16>(maxY - bx::max(minY, 0.0F)));
            bgfx::setState(
                BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
                BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA,
                                      BGFX_STATE_BLEND_INV_SRC_ALPHA));
            bgfx::setTexture(0, bgfx::UniformHandle{m_sampler},
                             toHandle(cmd.GetTexID()));
            bgfx::setVertexBuffer(0, &vertices, cmd.VtxOffset,
                                  vertexCount - cmd.VtxOffset);
            bgfx::setIndexBuffer(&indices, cmd.IdxOffset, cmd.ElemCount);
            bgfx::submit(kImGuiView, bgfx::ProgramHandle{m_shader.m_program});
        }
    }
}

} // namespace ekrixi::render

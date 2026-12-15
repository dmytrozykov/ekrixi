#ifndef EKRIXI_RENDER_IMGUI_BACKEND_HPP
#define EKRIXI_RENDER_IMGUI_BACKEND_HPP

#include "core/core.hpp"
#include "render/shader.hpp"

struct SDL_Window;
struct ImTextureData;
union SDL_Event; // NOLINT(readability-identifier-naming)

namespace ekrixi::render
{

// Dear ImGui on top of SDL (input) and bgfx (drawing). Owned by Renderer, which
// calls these at the matching points of the frame; it must be destroyed before
// bgfx shuts down.
class ImGuiBackend
{
public:
    ImGuiBackend() = default;
    ~ImGuiBackend();

    ImGuiBackend(const ImGuiBackend&) = delete;
    ImGuiBackend& operator=(const ImGuiBackend&) = delete;
    ImGuiBackend(ImGuiBackend&&) = delete;
    ImGuiBackend& operator=(ImGuiBackend&&) = delete;

    // Needs a live bgfx.
    bool init(SDL_Window* window);

    // Feeds an SDL event to ImGui.
    void processEvent(const SDL_Event& event);

    // Starts an ImGui frame; widgets can be submitted until render().
    void newFrame();

    // Finishes the frame and draws it on top of everything else.
    void render();

private:
    void updateTexture(ImTextureData& texture);
    void destroyTexture(ImTextureData& texture);

    Shader m_shader;
    core::U16 m_sampler = kInvalidHandle;
    bool m_initialized = false;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_IMGUI_BACKEND_HPP

#ifndef EKRIXI_UI_HUD_HPP
#define EKRIXI_UI_HUD_HPP

#include <array>
#include <optional>

#include <RmlUi/Core.h>
#include <SDL3/SDL.h>

#include "player/hotbar.hpp"
#include "render/camera.hpp"
#include "world/block_registry.hpp"
#include "world/raycast.hpp"

namespace ekrixi::render
{
class Renderer;
} // namespace ekrixi::render

namespace ekrixi::ui
{

// What is drawn over the world while playing: a crosshair, the outline of the
// block looked at and the hotbar. An RmlUi document (assets/ui/hud.rml) in a
// context of its own, so Menu must be initialised first (it sets RmlUi up and
// shuts it down, which also frees the context). Draw it between
// Renderer::beginFrame() and endFrame(), before the menu.
class Hud
{
public:
    // Loads the document and the hotbar icons: the top face of each block in
    // `hotbar`. False (and logged) if that fails.
    bool init(SDL_Window* window, render::Renderer& renderer,
              const world::BlockRegistry& registry,
              const player::Hotbar& hotbar);

    // Forgets the document. Does not touch RmlUi, whose shutdown frees it.
    void reset();

    // Call when the window's size in pixels changed.
    void resize();

    // `target` is the block looked at, if any, and `exposed` which of its faces
    // no opaque block covers. `aspect` is the window's.
    void draw(render::Renderer& renderer, const player::Hotbar& hotbar,
              const std::optional<world::RayHit>& target,
              const world::FaceMask& exposed, const render::Camera& camera,
              core::F32 aspect, bool crosshair);

private:
    static constexpr std::size_t kEdges = 12;

    SDL_Window* m_window = nullptr;
    Rml::Context* m_context = nullptr;
    Rml::ElementDocument* m_document = nullptr;
    Rml::Element* m_crosshair = nullptr;
    std::array<Rml::Element*, player::Hotbar::kSlots> m_slots{};
    std::array<Rml::Element*, kEdges> m_edges{};
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_HUD_HPP

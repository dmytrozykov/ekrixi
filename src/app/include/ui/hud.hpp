#ifndef EKRIXI_UI_HUD_HPP
#define EKRIXI_UI_HUD_HPP

#include <array>
#include <optional>

#include "player/hotbar.hpp"
#include "render/camera.hpp"
#include "render/texture.hpp"
#include "world/block_registry.hpp"
#include "world/raycast.hpp"

namespace ekrixi::ui
{

// What is drawn over the world while playing: a crosshair, the outline of the
// block looked at and the hotbar. Drawn with ImGui's foreground draw list, so
// it must be used between Renderer::beginFrame() and endFrame(), and the
// textures must be released (reset()) before the Renderer is.
class Hud
{
public:
    // Loads the hotbar icons: the top face of each block in `hotbar`.
    void init(const world::BlockRegistry& registry,
              const player::Hotbar& hotbar);

    void reset();

    // `target` is the block looked at, if any, and `exposed` which of its faces
    // no opaque block covers. `aspect` is the window's.
    void draw(const player::Hotbar& hotbar,
              const std::optional<world::RayHit>& target,
              const world::FaceMask& exposed, const render::Camera& camera,
              core::F32 aspect, bool crosshair) const;

private:
    std::array<render::Texture, player::Hotbar::kSlots> m_icons;
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_HUD_HPP

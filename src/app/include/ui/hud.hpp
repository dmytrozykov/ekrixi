#ifndef EKRIXI_UI_HUD_HPP
#define EKRIXI_UI_HUD_HPP

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include <RmlUi/Core.h>
#include <RmlUi/Core/EventListener.h>
#include <SDL3/SDL.h>

#include "gameplay/health.hpp"
#include "gameplay/inventory.hpp"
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
// block looked at, the hotbar and the health bar over it. An RmlUi document
// (assets/ui/hud.rml) in a context of its own, so Menu must be initialised
// first (it sets RmlUi up and shuts it down, which also frees the context).
// Draw it between Renderer::beginFrame() and endFrame(), before the menu.
class Hud
{
public:
    // Loads the documents. Slot icons show the top face of each block; they
    // are refreshed in draw() whenever the inventory changes, and dragging one
    // slot onto another in the inventory screen changes `inventory`. The bar
    // above the hotbar shows `health`. `registry`, `inventory` and `health`
    // must outlive the Hud. False (and logged) if loading fails.
    bool init(SDL_Window* window, render::Renderer& renderer,
              const world::BlockRegistry& registry,
              gameplay::Inventory& inventory, const gameplay::Health& health);

    // Forgets the documents. Does not touch RmlUi, whose shutdown frees them.
    void reset();

    // Call when the window's size in pixels changed.
    void resize();

    // Shows or hides the inventory screen (assets/ui/inventory.rml), which
    // replaces the hotbar while it is open.
    void setInventoryOpen(bool open);

    [[nodiscard]] bool inventoryOpen() const { return m_inventoryOpen; }

    // Feeds a mouse or key event to the inventory screen. Does nothing while
    // it is closed. True if the screen used the event.
    bool processEvent(const SDL_Event& event);

    // `target` is the block looked at, if any, and `exposed` which of its faces
    // no opaque block covers. `aspect` is the window's. `hint` is shown under
    // the crosshair ("[RMB] Pick up Stone"); nothing when it is empty.
    void draw(render::Renderer& renderer,
              const std::optional<world::RayHit>& target,
              const world::FaceMask& exposed, const render::Camera& camera,
              core::F32 aspect, bool crosshair, std::string_view hint = {});

private:
    static constexpr std::size_t kEdges = 12;

    // The elements that show one inventory slot.
    struct SlotView
    {
        Rml::Element* frame = nullptr;
        Rml::Element* icon = nullptr;
        Rml::Element* count = nullptr;
    };

    // Moves the stack of the slot that was dragged onto the slot dropped on.
    class DropListener final : public Rml::EventListener
    {
    public:
        void ProcessEvent(Rml::Event& event) override;

        gameplay::Inventory* inventory = nullptr;
    };

    // Looks up the elements of slot `index` of document `document`, whose ids
    // are `prefix` + index (and "icon" / "count" variants).
    static SlotView findSlot(Rml::ElementDocument& document,
                             const std::string& frame, const std::string& icon,
                             const std::string& count, std::size_t index);

    // Shows what the inventory holds in `view`.
    void showStack(const SlotView& view, const gameplay::ItemStack& stack);
    void refreshSlots();

    SDL_Window* m_window = nullptr;
    const world::BlockRegistry* m_registry = nullptr;
    gameplay::Inventory* m_inventory = nullptr;
    const gameplay::Health* m_health = nullptr;
    // Version of the inventory last shown; empty before the first draw.
    std::optional<core::U32> m_shownVersion;
    Rml::Context* m_context = nullptr;
    Rml::ElementDocument* m_document = nullptr;
    Rml::ElementDocument* m_inventoryDocument = nullptr;
    Rml::Element* m_crosshair = nullptr;
    Rml::Element* m_hotbar = nullptr;
    Rml::Element* m_hint = nullptr;
    Rml::Element* m_healthBar = nullptr;
    Rml::Element* m_healthFill = nullptr;
    Rml::Element* m_healthFlash = nullptr;
    std::string m_shownHint;
    int m_lastHealth = -1;      // health at the last draw; -1 before
    core::U64 m_flashStart = 0; // SDL_GetTicks() when health last dropped
    bool m_flashing = false;
    bool m_inventoryOpen = false;
    DropListener m_dropListener;
    std::array<SlotView, gameplay::Inventory::kHotbar> m_hotbarSlots{};
    std::array<SlotView, gameplay::Inventory::kSlots> m_gridSlots{};
    std::array<Rml::Element*, kEdges> m_edges{};
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_HUD_HPP

#ifndef EKRIXI_UI_HUD_HPP
#define EKRIXI_UI_HUD_HPP

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <RmlUi/Core.h>
#include <RmlUi/Core/EventListener.h>
#include <SDL3/SDL.h>

#include "content/block_registry.hpp"
#include "gameplay/crafting.hpp"
#include "gameplay/health.hpp"
#include "gameplay/inventory.hpp"
#include "render/camera.hpp"
#include "ui/commands.hpp"
#include "world/raycast.hpp"

namespace ekrixi::render
{
class Renderer;
} // namespace ekrixi::render

namespace ekrixi::ui
{

// What is drawn over the world while playing: a crosshair, the outline of the
// block looked at, the hotbar and the health bar over it. The hotbar names the
// held item for a moment whenever it changes. An RmlUi document
// (assets/ui/hud.rml) in a context of its own, so Menu must be initialised
// first (it sets RmlUi up and shuts it down, which also frees the context).
// Draw it between Renderer::beginFrame() and endFrame(), before the menu.
class Hud
{
public:
    // Loads the documents. Slot icons show the top face of each block; they
    // are refreshed in draw() whenever the inventory changes. Dragging one
    // slot onto another in the inventory screen, and crafting, are pushed to
    // `commands`. The bar above the hotbar shows `health`. `registry`,
    // `inventory`, `health` and `commands` must outlive the Hud. False (and
    // logged) if loading fails.
    bool init(SDL_Window* window, render::Renderer& renderer,
              const content::BlockRegistry& registry,
              const gameplay::Inventory& inventory,
              const gameplay::Health& health, CommandQueue& commands);

    // Forgets the documents. Does not touch RmlUi, whose shutdown frees them.
    void reset();

    // Call when the window's size in pixels changed.
    void resize();

    // Shows or hides the inventory screen (assets/ui/inventory.rml), which
    // replaces the hotbar while it is open. It has the bag, the hotbar, a list
    // of recipes to click and, over the slot under the mouse, the item's name.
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

    // Asks to move the stack of the slot that was dragged onto the slot dropped
    // on.
    class DropListener final : public Rml::EventListener
    {
    public:
        void ProcessEvent(Rml::Event& event) override;

        CommandQueue* commands = nullptr;
    };

    // Remembers where the mouse is and whether a stack is being dragged, for
    // the tooltip.
    class HoverListener final : public Rml::EventListener
    {
    public:
        void ProcessEvent(Rml::Event& event) override;

        int x = 0;
        int y = 0;
        bool dragging = false;
    };

    // Clicking a recipe's slot selects it; clicking the result asks to
    // craft it.
    class CraftListener final : public Rml::EventListener
    {
    public:
        void ProcessEvent(Rml::Event& event) override;

        CommandQueue* commands = nullptr;
        const std::vector<gameplay::Recipe>* recipes = nullptr;
        std::size_t* selected = nullptr;
    };

    // Looks up the elements of slot `index` of document `document`, whose ids
    // are `prefix` + index (and "icon" / "count" variants).
    static SlotView findSlot(Rml::ElementDocument& document,
                             const std::string& frame, const std::string& icon,
                             const std::string& count, std::size_t index);

    // Shows what the inventory holds in `view`.
    void showStack(const SlotView& view, const gameplay::ItemStack& stack);
    void refreshSlots();

    // Picture of `block` for an <img> src; empty if it has none.
    [[nodiscard]] std::string iconSource(content::BlockId block) const;

    // Fills the row of craftable items of the inventory screen, a slot each.
    void buildRecipes();
    // Shows the selected recipe: its name, what it takes (and how much of that
    // is held) and the result, and marks which recipes can be crafted.
    void refreshRecipes();
    // Shows the name of the item under the mouse next to it.
    void updateTooltip();
    // Names the held item above the hotbar, fading out after a moment.
    void updateItemName();

    SDL_Window* m_window = nullptr;
    const content::BlockRegistry* m_registry = nullptr;
    const gameplay::Inventory* m_inventory = nullptr;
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
    HoverListener m_hoverListener;
    CraftListener m_craftListener;
    std::vector<gameplay::Recipe> m_recipes;
    std::vector<Rml::Element*> m_recipeSlots;
    Rml::Element* m_craftTitle = nullptr;
    Rml::Element* m_needs = nullptr;
    Rml::Element* m_resultBox = nullptr;
    std::size_t m_selectedRecipe = 0;
    // The recipe last shown; empty before the first draw.
    std::optional<std::size_t> m_shownRecipe;
    Rml::Element* m_tooltip = nullptr;
    std::string m_shownTooltip;
    Rml::Element* m_itemName = nullptr;
    // The slot and item last named above the hotbar, and when that was.
    std::size_t m_namedSlot = static_cast<std::size_t>(-1);
    content::BlockId m_namedBlock = content::kAir;
    core::U64 m_nameStart = 0;
    bool m_nameShowing = false;
    std::array<SlotView, gameplay::Inventory::kHotbar> m_hotbarSlots{};
    std::array<SlotView, gameplay::Inventory::kSlots> m_gridSlots{};
    std::array<Rml::Element*, kEdges> m_edges{};
};

} // namespace ekrixi::ui

#endif // EKRIXI_UI_HUD_HPP

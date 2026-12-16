#include "ui/hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

#include <RmlUi/Core/Event.h>

#include "render/renderer.hpp"
#include "render/rml_renderer.hpp"
#include "ui/rml_system.hpp"

namespace ekrixi::ui
{

namespace
{

using core::F32;

// Edges of a unit cube as pairs of corner indices; bit 0 of a corner index is
// +X, bit 1 is +Y, bit 2 is +Z.
constexpr std::array<std::array<int, 2>, 12> kCubeEdges = {{{0, 1},
                                                            {2, 3},
                                                            {4, 5},
                                                            {6, 7},
                                                            {0, 2},
                                                            {1, 3},
                                                            {4, 6},
                                                            {5, 7},
                                                            {0, 4},
                                                            {1, 5},
                                                            {2, 6},
                                                            {3, 7}}};

struct Vec2
{
    F32 x = 0.0F;
    F32 y = 0.0F;
};

struct Projected
{
    Vec2 pos;
    bool visible = false;
};

Projected project(const std::array<F32, 16>& viewProj, const Vec2& screen,
                  F32 x, F32 y, F32 z)
{
    const auto row = [&](std::size_t col)
    {
        return (x * viewProj.at(col)) + (y * viewProj.at(4 + col)) +
               (z * viewProj.at(8 + col)) + viewProj.at(12 + col);
    };
    const F32 w = row(3);
    if (w <= 1e-4F)
    {
        return {};
    }
    return {.pos = {.x = (((row(0) / w) + 1.0F) * 0.5F) * screen.x,
                    .y = (1.0F - (row(1) / w)) * 0.5F * screen.y},
            .visible = true};
}

// Whether `face` of the block can be seen: it faces the camera and no opaque
// block covers it.
bool faceVisible(const world::RayHit& hit, const world::FaceMask& exposed,
                 const content::BlockRegistry::Bounds& box, const bx::Vec3& eye,
                 content::Face face)
{
    const std::array<F32, 3> cell = {static_cast<F32>(hit.x),
                                     static_cast<F32>(hit.y),
                                     static_cast<F32>(hit.z)};
    const std::array<F32, 3> pos = {eye.x, eye.y, eye.z};
    const auto axis = static_cast<std::size_t>(content::axis(face));
    const bool facing = content::isPositive(face)
                            ? pos.at(axis) > cell.at(axis) + box.max.at(axis)
                            : pos.at(axis) < cell.at(axis) + box.min.at(axis);
    return facing && exposed.at(static_cast<std::size_t>(face));
}

// An edge is drawn when one of the two faces that meet there is visible.
bool edgeVisible(const world::RayHit& hit, const world::FaceMask& exposed,
                 const content::BlockRegistry::Bounds& box, const bx::Vec3& eye,
                 const std::array<int, 2>& edge)
{
    const auto a = static_cast<unsigned>(edge.at(0));
    const auto b = static_cast<unsigned>(edge.at(1));
    const unsigned along = a ^ b; // the one bit where the corners differ
    for (unsigned axis = 0; axis < 3; ++axis)
    {
        if ((along & (1U << axis)) != 0U)
        {
            continue;
        }
        const bool positive = (a & (1U << axis)) != 0U;
        const auto face =
            static_cast<content::Face>((axis * 2U) + (positive ? 0U : 1U));
        if (faceVisible(hit, exposed, box, eye, face))
        {
            return true;
        }
    }
    return false;
}

// Lays the 12 edge elements along the visible edges of the box `box` fills in
// the block looked at; the others are hidden.
void placeOutline(const std::array<Rml::Element*, 12>& elements,
                  const world::RayHit& hit, const world::FaceMask& exposed,
                  const content::BlockRegistry::Bounds& box,
                  const render::Camera& camera, F32 aspect, const Vec2& screen)
{
    std::array<F32, 16> view{};
    std::array<F32, 16> proj{};
    std::array<F32, 16> viewProj{};
    camera.viewMatrix(view.data());
    camera.projMatrix(proj.data(), aspect, true);
    bx::mtxMul(viewProj.data(), view.data(), proj.data());

    // A hair bigger than the block so the frame sits just outside its faces.
    constexpr F32 kGrow = 0.002F;
    std::array<Projected, 8> corners{};
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const F32 cx =
            static_cast<F32>(hit.x) +
            (((i & 1U) != 0U) ? box.max.at(0) + kGrow : box.min.at(0) - kGrow);
        const F32 cy =
            static_cast<F32>(hit.y) +
            (((i & 2U) != 0U) ? box.max.at(1) + kGrow : box.min.at(1) - kGrow);
        const F32 cz =
            static_cast<F32>(hit.z) +
            (((i & 4U) != 0U) ? box.max.at(2) + kGrow : box.min.at(2) - kGrow);
        corners.at(i) = project(viewProj, screen, cx, cy, cz);
    }
    for (std::size_t i = 0; i < kCubeEdges.size(); ++i)
    {
        const auto& edge = kCubeEdges.at(i);
        Rml::Element& element = *elements.at(i);
        const Projected& a = corners.at(static_cast<std::size_t>(edge.at(0)));
        const Projected& b = corners.at(static_cast<std::size_t>(edge.at(1)));
        if (!(a.visible && b.visible &&
              edgeVisible(hit, exposed, box, camera.position(), edge)))
        {
            element.SetProperty("display", "none");
            continue;
        }
        const F32 dx = b.pos.x - a.pos.x;
        const F32 dy = b.pos.y - a.pos.y;
        // The element is 2 px thick and turns around its left-middle point.
        element.SetProperty("display", "block");
        element.SetProperty("left", std::to_string(a.pos.x) + "px");
        element.SetProperty("top", std::to_string(a.pos.y - 1.0F) + "px");
        element.SetProperty("width", std::to_string(std::hypot(dx, dy)) + "px");
        element.SetProperty("transform",
                            "rotate(" + std::to_string(std::atan2(dy, dx)) +
                                "rad)");
    }
}

} // namespace

bool Hud::init(SDL_Window* window, render::Renderer& renderer,
               const content::BlockRegistry& registry,
               const gameplay::Inventory& inventory,
               const gameplay::Health& health, CommandQueue& commands)
{
    reset();
    m_window = window;
    m_registry = &registry;
    m_inventory = &inventory;
    m_health = &health;
    m_dropListener.commands = &commands;
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    m_context = Rml::CreateContext("hud", Rml::Vector2i(width, height),
                                   &renderer.uiRenderer());
    if (m_context == nullptr)
    {
        SDL_Log("Failed to create the HUD context");
        return false;
    }
    m_document = m_context->LoadDocument("assets/ui/hud.rml");
    if (m_document == nullptr)
    {
        SDL_Log("Failed to load assets/ui/hud.rml");
        return false;
    }
    m_document->Show();

    m_crosshair = m_document->GetElementById("crosshair");
    m_hotbar = m_document->GetElementById("hotbar");
    m_hint = m_document->GetElementById("hint");
    m_healthFill = m_document->GetElementById("health-fill");
    m_healthBar = m_document->GetElementById("health");
    m_healthFlash = m_document->GetElementById("health-flash");
    m_itemName = m_document->GetElementById("item-name");
    Rml::Element* outline = m_document->GetElementById("outline");
    if (m_crosshair == nullptr || outline == nullptr || m_hotbar == nullptr ||
        m_hint == nullptr || m_healthFill == nullptr ||
        m_healthBar == nullptr || m_healthFlash == nullptr ||
        m_itemName == nullptr)
    {
        SDL_Log("assets/ui/hud.rml lacks the crosshair, outline, hotbar or "
                "health bar");
        return false;
    }
    for (Rml::Element*& edge : m_edges)
    {
        Rml::ElementPtr element = m_document->CreateElement("div");
        element->SetClass("edge", true);
        edge = outline->AppendChild(std::move(element));
    }

    for (std::size_t i = 0; i < m_hotbarSlots.size(); ++i)
    {
        m_hotbarSlots.at(i) = findSlot(*m_document, "slot", "icon", "count", i);
    }

    m_inventoryDocument = m_context->LoadDocument("assets/ui/inventory.rml");
    if (m_inventoryDocument == nullptr)
    {
        SDL_Log("Failed to load assets/ui/inventory.rml");
        return false;
    }
    for (std::size_t i = 0; i < m_gridSlots.size(); ++i)
    {
        SlotView& view = m_gridSlots.at(i);
        view = findSlot(*m_inventoryDocument, "inv", "invicon", "invcount", i);
        if (view.frame == nullptr)
        {
            SDL_Log("assets/ui/inventory.rml has no slot %zu", i);
            return false;
        }
        view.frame->AddEventListener("dragdrop", &m_dropListener);
    }

    m_tooltip = m_inventoryDocument->GetElementById("tooltip");
    m_craftTitle = m_inventoryDocument->GetElementById("craft-title");
    m_needs = m_inventoryDocument->GetElementById("needs");
    m_resultBox = m_inventoryDocument->GetElementById("result-box");
    if (m_tooltip == nullptr || m_craftTitle == nullptr || m_needs == nullptr ||
        m_resultBox == nullptr ||
        m_inventoryDocument->GetElementById("recipe-list") == nullptr)
    {
        SDL_Log("assets/ui/inventory.rml lacks the tooltip or crafting parts");
        return false;
    }
    m_inventoryDocument->AddEventListener("mousemove", &m_hoverListener);
    m_inventoryDocument->AddEventListener("dragstart", &m_hoverListener);
    m_inventoryDocument->AddEventListener("dragend", &m_hoverListener);
    m_craftListener.commands = &commands;
    m_recipes = gameplay::recipes(registry);
    m_craftListener.recipes = &m_recipes;
    m_craftListener.selected = &m_selectedRecipe;
    m_inventoryDocument->AddEventListener("click", &m_craftListener);
    buildRecipes();
    // Hidden until opened.
    return true;
}

Hud::SlotView Hud::findSlot(Rml::ElementDocument& document,
                            const std::string& frame, const std::string& icon,
                            const std::string& count, std::size_t index)
{
    const std::string n = std::to_string(index);
    return {.frame = document.GetElementById(frame + n),
            .icon = document.GetElementById(icon + n),
            .count = document.GetElementById(count + n)};
}

void Hud::DropListener::ProcessEvent(Rml::Event& event)
{
    if (event != "dragdrop" || commands == nullptr)
    {
        return;
    }
    // The slot the stack was dropped on is the one this listener is on, and
    // the dragged element is the slot it came from (or its clone).
    const Rml::Element* target = event.GetCurrentElement();
    const auto* dragged = static_cast<const Rml::Element*>(
        event.GetParameter<void*>("drag_element", nullptr));
    if (target == nullptr || dragged == nullptr)
    {
        return;
    }
    const int from = dragged->GetAttribute<int>("slot", -1);
    const int to = target->GetAttribute<int>("slot", -1);
    if (from >= 0 && to >= 0)
    {
        commands->push(MoveStack{.from = static_cast<std::size_t>(from),
                                 .to = static_cast<std::size_t>(to)});
    }
}

void Hud::HoverListener::ProcessEvent(Rml::Event& event)
{
    if (event == "mousemove")
    {
        x = event.GetParameter<int>("mouse_x", x);
        y = event.GetParameter<int>("mouse_y", y);
    }
    else if (event == "dragstart")
    {
        dragging = true;
    }
    else if (event == "dragend")
    {
        dragging = false;
    }
}

void Hud::CraftListener::ProcessEvent(Rml::Event& event)
{
    if (event != "click" || commands == nullptr || recipes == nullptr ||
        selected == nullptr)
    {
        return;
    }
    // The click lands on something inside the slot.
    const Rml::Element* element = event.GetTargetElement();
    while (element != nullptr && !element->HasAttribute("recipe") &&
           !element->HasAttribute("craft"))
    {
        element = element->GetParentNode();
    }
    if (element == nullptr)
    {
        return;
    }
    const int index = element->GetAttribute<int>("recipe", -1);
    if (index >= 0 && static_cast<std::size_t>(index) < recipes->size())
    {
        *selected = static_cast<std::size_t>(index);
    }
    else if (element->HasAttribute("craft") && *selected < recipes->size())
    {
        commands->push(Craft{recipes->at(*selected)});
    }
}

std::string Hud::iconSource(content::BlockId block) const
{
    const core::U16 layer = m_registry->iconLayer(block);
    if (layer == content::BlockRegistry::kMissingLayer)
    {
        return {};
    }
    // A rooted path; RmlRenderer::LoadTexture reads the .ktx.
    return "/assets/textures/blocks/" +
           m_registry->textureNames().at(layer - 1U) + ".ktx";
}

void Hud::buildRecipes()
{
    std::string rml;
    for (std::size_t i = 0; i < m_recipes.size(); ++i)
    {
        const content::BlockId result = m_recipes.at(i).result;
        rml += R"(<div class="slot pick" recipe=")" + std::to_string(i) +
               R"(" tip=")" +
               Rml::StringUtilities::EncodeRml(m_registry->label(result)) +
               R"("><img src=")" + iconSource(result) + R"("/></div>)";
    }
    Rml::Element* list = m_inventoryDocument->GetElementById("recipe-list");
    list->SetInnerRML(rml);
    m_recipeSlots.clear();
    for (int i = 0; i < list->GetNumChildren(); ++i)
    {
        m_recipeSlots.push_back(list->GetChild(i));
    }
}

void Hud::refreshRecipes()
{
    m_shownRecipe = m_selectedRecipe;
    for (std::size_t i = 0; i < m_recipeSlots.size() && i < m_recipes.size();
         ++i)
    {
        m_recipeSlots.at(i)->SetClass("selected", i == m_selectedRecipe);
        m_recipeSlots.at(i)->SetClass(
            "ready", gameplay::canCraft(*m_inventory, m_recipes.at(i)));
    }
    if (m_selectedRecipe >= m_recipes.size())
    {
        m_craftTitle->SetInnerRML("");
        m_needs->SetInnerRML("");
        m_resultBox->SetInnerRML("");
        return;
    }
    const gameplay::Recipe& recipe = m_recipes.at(m_selectedRecipe);
    const std::string title =
        Rml::StringUtilities::EncodeRml(m_registry->label(recipe.result));
    m_craftTitle->SetInnerRML(title);

    // What it takes, as slots like the bag's: held / needed, red when short.
    std::string needs;
    for (const content::Ingredient& need : recipe.ingredients)
    {
        const core::U32 held = m_inventory->count(need.item);
        needs += std::string(R"(<div class="slot need )") +
                 (held >= need.count ? "ok" : "lack") + R"(" tip=")" +
                 Rml::StringUtilities::EncodeRml(m_registry->label(need.item)) +
                 R"("><img src=")" + iconSource(need.item) +
                 R"("/><span class="count">)" + std::to_string(held) + "/" +
                 std::to_string(need.count) + "</span></div>";
    }
    m_needs->SetInnerRML(needs);

    m_resultBox->SetInnerRML(
        std::string(R"(<div class="slot result )") +
        (gameplay::canCraft(*m_inventory, recipe) ? "ready" : "") +
        R"(" craft="1" tip=")" + title + R"("><img src=")" +
        iconSource(recipe.result) + R"("/></div>)");
}

void Hud::updateTooltip()
{
    std::string label;
    if (m_inventoryOpen && !m_hoverListener.dragging)
    {
        const Rml::Element* element = m_context->GetHoverElement();
        while (element != nullptr && !element->HasAttribute("slot") &&
               !element->HasAttribute("tip"))
        {
            element = element->GetParentNode();
        }
        const int slot =
            element != nullptr ? element->GetAttribute<int>("slot", -1) : -1;
        if (element != nullptr && element->HasAttribute("tip"))
        {
            label = Rml::StringUtilities::DecodeRml(
                element->GetAttribute<Rml::String>("tip", ""));
        }
        else if (slot >= 0)
        {
            const gameplay::ItemStack stack =
                m_inventory->slot(static_cast<std::size_t>(slot));
            if (!stack.empty())
            {
                label = m_registry->label(stack.block);
            }
        }
    }
    if (label.empty())
    {
        m_tooltip->SetProperty("display", "none");
        return;
    }
    if (label != m_shownTooltip)
    {
        m_shownTooltip = label;
        m_tooltip->SetInnerRML(Rml::StringUtilities::EncodeRml(label));
    }
    constexpr int kOffset = 16; // clear of the pointer
    m_tooltip->SetProperty("left",
                           std::to_string(m_hoverListener.x + kOffset) + "px");
    m_tooltip->SetProperty("top",
                           std::to_string(m_hoverListener.y + kOffset) + "px");
    m_tooltip->SetProperty("display", "block");
}

void Hud::updateItemName()
{
    constexpr F32 kShowMs = 1500.0F;
    constexpr F32 kFadeMs = 500.0F;
    const std::size_t slot = m_inventory->selected();
    const content::BlockId block = m_inventory->current().block;
    if (slot != m_namedSlot || block != m_namedBlock)
    {
        m_namedSlot = slot;
        m_namedBlock = block;
        m_nameShowing = block != content::kAir;
        if (m_nameShowing)
        {
            m_itemName->SetInnerRML(
                Rml::StringUtilities::EncodeRml(m_registry->label(block)));
            m_nameStart = SDL_GetTicks();
        }
    }
    F32 alpha = 0.0F;
    if (m_nameShowing)
    {
        const F32 elapsed = static_cast<F32>(SDL_GetTicks() - m_nameStart);
        alpha = std::clamp((kShowMs + kFadeMs - elapsed) / kFadeMs, 0.0F, 1.0F);
        m_nameShowing = alpha > 0.0F;
    }
    m_itemName->SetProperty("display", m_nameShowing ? "inline-block" : "none");
    std::array<char, 16> color{};
    std::snprintf(color.data(), color.size(), "#ffffff%02x",
                  static_cast<unsigned>(alpha * 255.0F));
    m_itemName->SetProperty("color", color.data());
    std::snprintf(color.data(), color.size(), "#000000%02x",
                  static_cast<unsigned>(alpha * 160.0F));
    m_itemName->SetProperty("background-color", color.data());
}

void Hud::showStack(const SlotView& view, const gameplay::ItemStack& stack)
{
    if (view.count != nullptr)
    {
        view.count->SetInnerRML(stack.count > 1 ? std::to_string(stack.count)
                                                : "");
    }
    if (view.icon == nullptr)
    {
        return;
    }
    // An <img> without a picture draws a white square, so it stays hidden
    // unless the slot has a block with a texture.
    view.icon->SetProperty("display", "none");
    if (stack.empty())
    {
        return;
    }
    const std::string src = iconSource(stack.block);
    if (src.empty())
    {
        return;
    }
    view.icon->SetAttribute("src", src);
    view.icon->SetProperty("display", "block");
}

void Hud::refreshSlots()
{
    for (std::size_t i = 0; i < m_hotbarSlots.size(); ++i)
    {
        showStack(m_hotbarSlots.at(i), m_inventory->slot(i));
    }
    for (std::size_t i = 0; i < m_gridSlots.size(); ++i)
    {
        showStack(m_gridSlots.at(i), m_inventory->slot(i));
    }
    refreshRecipes();
}

void Hud::reset()
{
    m_context = nullptr;
    m_document = nullptr;
    m_inventoryDocument = nullptr;
    m_crosshair = nullptr;
    m_hotbar = nullptr;
    m_hint = nullptr;
    m_shownHint.clear();
    m_healthFill = nullptr;
    m_healthBar = nullptr;
    m_healthFlash = nullptr;
    m_lastHealth = -1;
    m_flashing = false;
    m_health = nullptr;
    m_registry = nullptr;
    m_inventory = nullptr;
    m_inventoryOpen = false;
    m_hoverListener = {};
    m_craftListener = {};
    m_recipes.clear();
    m_recipeSlots.clear();
    m_craftTitle = nullptr;
    m_needs = nullptr;
    m_resultBox = nullptr;
    m_selectedRecipe = 0;
    m_shownRecipe.reset();
    m_tooltip = nullptr;
    m_shownTooltip.clear();
    m_itemName = nullptr;
    m_namedSlot = static_cast<std::size_t>(-1);
    m_namedBlock = content::kAir;
    m_nameShowing = false;
    m_shownVersion.reset();
    m_hotbarSlots = {};
    m_gridSlots = {};
    m_edges.fill(nullptr);
}

void Hud::setInventoryOpen(bool open)
{
    m_inventoryOpen = open && m_inventoryDocument != nullptr;
    if (m_inventoryDocument == nullptr)
    {
        return;
    }
    if (m_inventoryOpen)
    {
        m_inventoryDocument->Show();
    }
    else
    {
        m_inventoryDocument->Hide();
    }
}

bool Hud::processEvent(const SDL_Event& event)
{
    return m_inventoryOpen && m_context != nullptr &&
           processRmlEvent(*m_context, m_window, event);
}

void Hud::resize()
{
    if (m_context == nullptr)
    {
        return;
    }
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(m_window, &width, &height);
    m_context->SetDimensions(Rml::Vector2i(width, height));
}

void Hud::draw(render::Renderer& renderer,
               const std::optional<world::RayHit>& target,
               const world::FaceMask& exposed, const render::Camera& camera,
               F32 aspect, bool crosshair, std::string_view hint)
{
    if (m_context == nullptr || m_document == nullptr)
    {
        return;
    }
    const Rml::Vector2i size = m_context->GetDimensions();
    if (size.x <= 0 || size.y <= 0)
    {
        return;
    }

    m_crosshair->SetProperty("display", crosshair ? "block" : "none");
    if (crosshair && target)
    {
        placeOutline(
            m_edges, *target, exposed, m_registry->bounds(target->block),
            camera, aspect,
            {.x = static_cast<F32>(size.x), .y = static_cast<F32>(size.y)});
    }
    else
    {
        for (Rml::Element* edge : m_edges)
        {
            edge->SetProperty("display", "none");
        }
    }
    const bool showHint = crosshair && !hint.empty();
    if (showHint && m_shownHint != hint)
    {
        m_shownHint = std::string(hint);
        m_hint->SetInnerRML(Rml::StringUtilities::EncodeRml(m_shownHint));
    }
    m_hint->SetProperty("display", showHint ? "inline-block" : "none");
    for (std::size_t i = 0; i < m_hotbarSlots.size(); ++i)
    {
        const bool selected = i == m_inventory->selected();
        m_hotbarSlots.at(i).frame->SetClass("selected", selected);
        m_gridSlots.at(i).frame->SetClass("selected", selected);
    }
    updateItemName();
    updateTooltip();
    // The inventory screen has the hotbar in it.
    m_hotbar->SetProperty("display", m_inventoryOpen ? "none" : "flex");

    if (m_shownRecipe != m_selectedRecipe)
    {
        refreshRecipes();
    }
    if (m_shownVersion != m_inventory->version())
    {
        refreshSlots();
        m_shownVersion = m_inventory->version();
    }

    // The bar spans the slots, wherever the layout put them.
    Rml::Element& first = *m_hotbarSlots.front().frame;
    Rml::Element& last = *m_hotbarSlots.back().frame;
    const F32 left = first.GetAbsoluteOffset(Rml::BoxArea::Border).x;
    const F32 right = last.GetAbsoluteOffset(Rml::BoxArea::Border).x +
                      last.GetBox().GetSize(Rml::BoxArea::Border).x;
    if (right > left)
    {
        m_healthBar->SetProperty("margin-left", std::to_string(left) + "px");
        m_healthBar->SetProperty("width", std::to_string(right - left) + "px");
    }
    const F32 inner = m_healthBar->GetBox().GetSize(Rml::BoxArea::Content).x;
    m_healthFill->SetProperty(
        "width", std::to_string(inner * m_health->fraction()) + "px");

    // Pulse white, fading out, whenever health drops.
    constexpr F32 kFlashMs = 450.0F;
    if (m_lastHealth >= 0 && m_health->current() < m_lastHealth)
    {
        m_flashStart = SDL_GetTicks();
        m_flashing = true;
    }
    m_lastHealth = m_health->current();
    F32 flash = 0.0F;
    if (m_flashing)
    {
        const F32 t =
            static_cast<F32>(SDL_GetTicks() - m_flashStart) / kFlashMs;
        flash = std::clamp(1.0F - t, 0.0F, 1.0F);
        m_flashing = flash > 0.0F;
    }
    std::array<char, 16> color{};
    std::snprintf(color.data(), color.size(), "#ffffff%02x",
                  static_cast<unsigned>(flash * flash * 220.0F));
    m_healthFlash->SetProperty("background-color", color.data());

    m_context->Update();
    renderer.beginUi();
    m_context->Render();
}

} // namespace ekrixi::ui

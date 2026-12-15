#include "ui/hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

#include "render/renderer.hpp"
#include "render/rml_renderer.hpp"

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
    return {.pos = {(((row(0) / w) + 1.0F) * 0.5F) * screen.x,
                    (1.0F - (row(1) / w)) * 0.5F * screen.y},
            .visible = true};
}

// Whether `face` of the block can be seen: it faces the camera and no opaque
// block covers it.
bool faceVisible(const world::RayHit& hit, const world::FaceMask& exposed,
                 const bx::Vec3& eye, world::Face face)
{
    const std::array<F32, 3> cell = {static_cast<F32>(hit.x),
                                     static_cast<F32>(hit.y),
                                     static_cast<F32>(hit.z)};
    const std::array<F32, 3> pos = {eye.x, eye.y, eye.z};
    const auto axis = static_cast<std::size_t>(world::axis(face));
    const bool facing = world::isPositive(face)
                            ? pos.at(axis) > cell.at(axis) + 1.0F
                            : pos.at(axis) < cell.at(axis);
    return facing && exposed.at(static_cast<std::size_t>(face));
}

// An edge is drawn when one of the two faces that meet there is visible.
bool edgeVisible(const world::RayHit& hit, const world::FaceMask& exposed,
                 const bx::Vec3& eye, const std::array<int, 2>& edge)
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
            static_cast<world::Face>((axis * 2U) + (positive ? 0U : 1U));
        if (faceVisible(hit, exposed, eye, face))
        {
            return true;
        }
    }
    return false;
}

// Lays the 12 edge elements along the visible edges of the block looked at;
// the others are hidden.
void placeOutline(const std::array<Rml::Element*, 12>& elements,
                  const world::RayHit& hit, const world::FaceMask& exposed,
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
        const F32 cx = static_cast<F32>(hit.x) +
                       (((i & 1U) != 0U) ? 1.0F + kGrow : -kGrow);
        const F32 cy = static_cast<F32>(hit.y) +
                       (((i & 2U) != 0U) ? 1.0F + kGrow : -kGrow);
        const F32 cz = static_cast<F32>(hit.z) +
                       (((i & 4U) != 0U) ? 1.0F + kGrow : -kGrow);
        corners.at(i) = project(viewProj, screen, cx, cy, cz);
    }
    for (std::size_t i = 0; i < kCubeEdges.size(); ++i)
    {
        const auto& edge = kCubeEdges.at(i);
        Rml::Element& element = *elements.at(i);
        const Projected& a = corners.at(static_cast<std::size_t>(edge.at(0)));
        const Projected& b = corners.at(static_cast<std::size_t>(edge.at(1)));
        if (!(a.visible && b.visible &&
              edgeVisible(hit, exposed, camera.position(), edge)))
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
               const world::BlockRegistry& registry,
               const player::Hotbar& hotbar)
{
    reset();
    m_window = window;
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
    Rml::Element* outline = m_document->GetElementById("outline");
    if (m_crosshair == nullptr || outline == nullptr)
    {
        SDL_Log("assets/ui/hud.rml has no crosshair or outline");
        return false;
    }
    for (Rml::Element*& edge : m_edges)
    {
        Rml::ElementPtr element = m_document->CreateElement("div");
        element->SetClass("edge", true);
        edge = outline->AppendChild(std::move(element));
    }

    for (std::size_t i = 0; i < player::Hotbar::kSlots; ++i)
    {
        m_slots.at(i) = m_document->GetElementById("slot" + std::to_string(i));
        const world::BlockId id = hotbar.slot(i);
        Rml::Element* icon =
            m_document->GetElementById("icon" + std::to_string(i));
        if (icon == nullptr)
        {
            continue;
        }
        // An <img> without a picture draws a white square, so it stays hidden
        // unless the slot has a block with a texture.
        icon->SetProperty("display", "none");
        if (id == world::kAir)
        {
            continue;
        }
        const core::U16 layer = registry.faceLayer(id, world::Face::PosY);
        if (layer == world::BlockRegistry::kMissingLayer)
        {
            continue;
        }
        // A rooted path; RmlRenderer::LoadTexture reads the .ktx.
        icon->SetAttribute("src", "/assets/textures/blocks/" +
                                      registry.textureNames().at(layer - 1U) +
                                      ".ktx");
        icon->SetProperty("display", "block");
    }
    return true;
}

void Hud::reset()
{
    m_context = nullptr;
    m_document = nullptr;
    m_crosshair = nullptr;
    m_slots = {};
    m_edges = {};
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

void Hud::draw(render::Renderer& renderer, const player::Hotbar& hotbar,
               const std::optional<world::RayHit>& target,
               const world::FaceMask& exposed, const render::Camera& camera,
               F32 aspect, bool crosshair)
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
        placeOutline(m_edges, *target, exposed, camera, aspect,
                     {static_cast<F32>(size.x), static_cast<F32>(size.y)});
    }
    else
    {
        for (Rml::Element* edge : m_edges)
        {
            edge->SetProperty("display", "none");
        }
    }
    for (std::size_t i = 0; i < m_slots.size(); ++i)
    {
        if (m_slots.at(i) != nullptr)
        {
            m_slots.at(i)->SetClass("selected", i == hotbar.selected());
        }
    }

    m_context->Update();
    renderer.beginUi();
    m_context->Render();
}

} // namespace ekrixi::ui

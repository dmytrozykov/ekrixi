#include "ui/hud.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

#include <imgui.h>

namespace ekrixi::ui
{

namespace
{

using core::F32;

constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 230);
constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 160);
constexpr ImU32 kSlotFill = IM_COL32(0, 0, 0, 120);
constexpr ImU32 kSlotBorder = IM_COL32(40, 40, 40, 220);

void drawCrosshair(ImDrawList& list, const ImVec2& center)
{
    constexpr F32 kArm = 9.0F;
    constexpr F32 kGap = 2.0F;
    const auto line = [&](const ImVec2& a, const ImVec2& b)
    {
        list.AddLine(a, b, kShadow, 4.0F);
        list.AddLine(a, b, kWhite, 2.0F);
    };
    line({center.x - kArm, center.y}, {center.x - kGap, center.y});
    line({center.x + kGap, center.y}, {center.x + kArm, center.y});
    line({center.x, center.y - kArm}, {center.x, center.y - kGap});
    line({center.x, center.y + kGap}, {center.x, center.y + kArm});
}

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

struct Projected
{
    ImVec2 pos;
    bool visible = false;
};

Projected project(const std::array<F32, 16>& viewProj, const ImVec2& screen,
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

void drawOutline(ImDrawList& list, const world::RayHit& hit,
                 const world::FaceMask& exposed, const render::Camera& camera,
                 F32 aspect, const ImVec2& screen)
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
    for (const auto& edge : kCubeEdges)
    {
        const Projected& a = corners.at(static_cast<std::size_t>(edge.at(0)));
        const Projected& b = corners.at(static_cast<std::size_t>(edge.at(1)));
        if (a.visible && b.visible &&
            edgeVisible(hit, exposed, camera.position(), edge))
        {
            list.AddLine(a.pos, b.pos, IM_COL32(0, 0, 0, 200), 2.0F);
        }
    }
}

} // namespace

void Hud::init(const world::BlockRegistry& registry,
               const player::Hotbar& hotbar)
{
    reset();
    for (std::size_t i = 0; i < player::Hotbar::kSlots; ++i)
    {
        const world::BlockId id = hotbar.slot(i);
        if (id == world::kAir)
        {
            continue;
        }
        const core::U16 layer = registry.faceLayer(id, world::Face::PosY);
        if (layer == world::BlockRegistry::kMissingLayer)
        {
            continue;
        }
        const std::string& name = registry.textureNames().at(layer - 1U);
        m_icons.at(i) =
            render::Texture::load2D("assets/textures/blocks/" + name + ".ktx",
                                    render::TextureFilter::Point);
    }
}

void Hud::reset()
{
    for (render::Texture& icon : m_icons)
    {
        icon.destroy();
    }
}

void Hud::draw(const player::Hotbar& hotbar,
               const std::optional<world::RayHit>& target,
               const world::FaceMask& exposed, const render::Camera& camera,
               F32 aspect, bool crosshair) const
{
    ImDrawList& list = *ImGui::GetForegroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0.0F || screen.y <= 0.0F)
    {
        return;
    }

    if (crosshair)
    {
        drawCrosshair(list, {screen.x * 0.5F, screen.y * 0.5F});
        if (target)
        {
            drawOutline(list, *target, exposed, camera, aspect, screen);
        }
    }

    const F32 slot = std::clamp(screen.y * 0.07F, 32.0F, 72.0F);
    const F32 gap = slot * 0.08F;
    const auto count = static_cast<F32>(player::Hotbar::kSlots);
    const F32 width = (count * slot) + ((count - 1.0F) * gap);
    const F32 left = (screen.x - width) * 0.5F;
    const F32 top = screen.y - slot - (screen.y * 0.03F);
    const F32 pad = slot * 0.12F;

    for (std::size_t i = 0; i < player::Hotbar::kSlots; ++i)
    {
        const F32 x = left + (static_cast<F32>(i) * (slot + gap));
        const ImVec2 min{x, top};
        const ImVec2 max{x + slot, top + slot};
        list.AddRectFilled(min, max, kSlotFill);
        if (m_icons.at(i).valid())
        {
            list.AddImage(static_cast<ImTextureID>(m_icons.at(i).imguiId()),
                          {min.x + pad, min.y + pad},
                          {max.x - pad, max.y - pad});
        }
        if (i == hotbar.selected())
        {
            list.AddRect(min, max, kWhite, 0.0F, 0, 4.0F);
        }
        else
        {
            list.AddRect(min, max, kSlotBorder, 0.0F, 0, 2.0F);
        }
        const std::string label = std::to_string(i + 1);
        list.AddText({min.x + (slot * 0.08F), min.y + (slot * 0.04F)}, kWhite,
                     label.c_str());
    }
}

} // namespace ekrixi::ui

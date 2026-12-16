#ifndef EKRIXI_INTERACTION_SYSTEM_HPP
#define EKRIXI_INTERACTION_SYSTEM_HPP

#include <optional>
#include <string>

#include "content/block_registry.hpp"
#include "controls/input_state.hpp"
#include "core/core.hpp"
#include "game_session.hpp"
#include "gameplay/break_progress.hpp"
#include "render/render.hpp"
#include "world/raycast.hpp"
#include "world_effects.hpp"

namespace ekrixi
{

// What the player does to the block under the crosshair: aiming, breaking,
// placing and picking up.
class InteractionSystem
{
public:
    // All three must outlive the system.
    InteractionSystem(const content::BlockRegistry& blocks,
                      GameSession& session, WorldEffects& effects);

    // Walking: selects hotbar slots, finds the block looked at, breaks it
    // while the left button is held and places the selected block on a click
    // (a held right button repeats). The session must have a world.
    void update(core::F32 dt, const controls::InputState& input, bool captured,
                const render::Camera& camera);

    void cancelBreaking() { m_breaking.reset(); }

    void clearTarget() { m_target.reset(); }

    // Held buttons do nothing for a moment.
    void holdOff();

    // The block the crosshair is on, if it is within reach.
    [[nodiscard]] const std::optional<world::RayHit>& target() const
    {
        return m_target;
    }

    // Which faces of target() no opaque block covers.
    [[nodiscard]] const world::FaceMask& targetExposed() const
    {
        return m_targetExposed;
    }

    // The prompt for target() ("[RMB] Pick up Stone"), or empty.
    [[nodiscard]] const std::string& hint() const { return m_hint; }

    [[nodiscard]] const gameplay::BreakProgress& breaking() const
    {
        return m_breaking;
    }

private:
    // Number keys and the wheel pick the hotbar slot.
    static void selectSlot(const controls::InputState& input,
                           gameplay::Inventory& inventory);
    // Works out targetExposed() and hint() for target().
    void inspectTarget(const world::World& world,
                       const gameplay::Inventory& inventory);

    // Breaks the block in `cell`: its drop, its debris, and whatever stood on
    // it that needs it.
    void breakBlock(const gameplay::Cell& cell, const bx::Vec3& eye);
    // How many times longer chopping the block in `cell` takes for the tree it
    // is part of: 1 for anything but a trunk, more the taller the tree.
    [[nodiscard]] core::F32 chopFactor(const gameplay::Cell& cell) const;

    const content::BlockRegistry* m_blocks;
    GameSession* m_session;
    WorldEffects* m_effects;
    gameplay::BreakProgress m_breaking;
    std::optional<world::RayHit> m_target;
    std::string m_hint;
    world::FaceMask m_targetExposed{};
    // Seconds until a held mouse button places again, or breaks.
    core::F32 m_editCooldown = 0.0F;
};

} // namespace ekrixi

#endif // EKRIXI_INTERACTION_SYSTEM_HPP

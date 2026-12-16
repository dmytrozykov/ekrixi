#include "interaction_system.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "gameplay/tree_fall.hpp"

namespace ekrixi
{

namespace
{

using core::F32;

// How far the player reaches, in blocks.
constexpr F32 kReach = 5.0F;
// Delay between blocks placed while the button is held, in seconds.
constexpr F32 kEditRepeat = 0.2F;

} // namespace

InteractionSystem::InteractionSystem(const content::BlockRegistry& blocks,
                                     GameSession& session,
                                     WorldEffects& effects)
    : m_blocks(&blocks), m_session(&session), m_effects(&effects)
{
}

void InteractionSystem::holdOff()
{
    m_editCooldown = kEditRepeat;
}

void InteractionSystem::selectSlot(const controls::InputState& in,
                                   gameplay::Inventory& inventory)
{
    for (std::size_t i = 0; i < gameplay::Inventory::kHotbar; ++i)
    {
        if (in.wasKeyPressed(static_cast<SDL_Scancode>(SDL_SCANCODE_1 + i)))
        {
            inventory.select(i);
        }
    }
    // Scrolling down (negative) moves to the next slot.
    inventory.scroll(-static_cast<int>(std::lround(in.mouseWheel())));
}

void InteractionSystem::inspectTarget(const world::World& world,
                                      const gameplay::Inventory& inventory)
{
    m_targetExposed = {};
    if (!m_target)
    {
        return;
    }
    for (const content::Face face : content::kAllFaces)
    {
        const std::array<int, 3> n = content::offset(face);
        m_targetExposed.at(static_cast<std::size_t>(face)) =
            !m_blocks->isOpaque(world.block(m_target->x + n.at(0),
                                            m_target->y + n.at(1),
                                            m_target->z + n.at(2)));
    }
    if (m_blocks->isProp(m_target->block))
    {
        m_targetExposed.fill(true);
    }
    if (m_blocks->isPickup(m_target->block))
    {
        const std::string& label = m_blocks->label(m_target->block);
        m_hint = inventory.canAccept(m_target->block)
                     ? "[RMB] Pick up " + label
                     : label + " (inventory full)";
    }
}

void InteractionSystem::update(F32 dt, const controls::InputState& in,
                               bool captured, const render::Camera& camera)
{
    m_target.reset();
    m_hint.clear();
    if (!captured)
    {
        m_breaking.reset();
        return;
    }

    world::World& world = *m_session->world();
    gameplay::Inventory& inventory = m_session->inventory();
    selectSlot(in, inventory);

    m_target = world::raycast(world, *m_blocks, camera.position(),
                              camera.forward(), kReach);
    inspectTarget(world, inventory);

    m_editCooldown = std::max(0.0F, m_editCooldown - dt);
    const bool breakHeld =
        in.isMouseButtonDown(SDL_BUTTON_LEFT) && m_editCooldown <= 0.0F;
    // Some blocks (trunks) can't be broken without the right tool: aiming at
    // one is like aiming at nothing, so no cracks show and no progress builds.
    const content::BlockId held = inventory.current().block;
    std::optional<gameplay::Cell> cell;
    std::optional<F32> seconds;
    if (m_target)
    {
        seconds = m_blocks->breakSeconds(
            world.block(m_target->x, m_target->y, m_target->z), held);
        if (seconds)
        {
            cell = gameplay::Cell{
                .x = m_target->x, .y = m_target->y, .z = m_target->z};
            *seconds *= chopFactor(*cell);
        }
    }
    const bool broke = m_breaking.update(
        dt, cell, breakHeld, seconds.value_or(gameplay::kBreakSeconds));
    if (broke && cell)
    {
        breakBlock(*cell, camera.position());
        return;
    }

    const bool placeNow =
        in.wasMousePressed(SDL_BUTTON_RIGHT) ||
        (in.isMouseButtonDown(SDL_BUTTON_RIGHT) && m_editCooldown <= 0.0F);
    if (!m_target || !placeNow)
    {
        return;
    }

    const world::RayHit& hit = *m_target;
    const content::BlockId targeted = world.block(hit.x, hit.y, hit.z);
    // Small things on the ground go straight into the bag.
    if (m_blocks->isPickup(targeted))
    {
        if (inventory.canAccept(targeted))
        {
            inventory.add(targeted, 1);
            world.setBlock(hit.x, hit.y, hit.z, content::kAir);
            m_editCooldown = kEditRepeat;
        }
        return;
    }

    const content::BlockId block = inventory.current().block;
    // Aiming at tall grass (or the like) puts the block in its cell.
    const std::array<int, 3> step = m_blocks->isReplaceable(targeted)
                                        ? std::array<int, 3>{0, 0, 0}
                                        : content::offset(hit.face);
    const core::I32 px = hit.x + step.at(0);
    const core::I32 py = hit.y + step.at(1);
    const core::I32 pz = hit.z + step.at(2);
    const content::BlockId there = world.block(px, py, pz);
    const bool replaceable =
        m_blocks->isReplaceable(there) || m_blocks->isTranslucent(there);
    if (block != content::kAir && m_blocks->isPlaceable(block) && replaceable &&
        !(m_blocks->isSolid(block) &&
          m_session->player().intersectsCell(px, py, pz)))
    {
        world.setBlock(px, py, pz, block);
        inventory.takeOne(inventory.selected());
        m_editCooldown = kEditRepeat;
    }
}

void InteractionSystem::breakBlock(const gameplay::Cell& cell,
                                   const bx::Vec3& eye)
{
    world::World& world = *m_session->world();
    const content::BlockId held = m_session->inventory().current().block;
    const content::BlockId broken = world.block(cell.x, cell.y, cell.z);
    // A trunk takes the whole tree with it.
    if (m_blocks->crown(broken))
    {
        const auto trunk =
            gameplay::findTrunk([&world](core::I32 x, core::I32 y, core::I32 z)
                                { return world.block(x, y, z); }, cell);
        if (!trunk)
        {
            return;
        }
        for (int i = 0; i < trunk->height; ++i)
        {
            world.setBlock(trunk->x, trunk->bottomY + i, trunk->z,
                           content::kAir);
        }
        m_effects->fellTree(*trunk, cell, eye);
        return;
    }
    world.setBlock(cell.x, cell.y, cell.z, content::kAir);
    m_effects->spawnDrop(broken, cell, held);
    m_effects->spawnDebris(broken, cell);

    // A pebble or tuft on top of it has nothing to stand on now.
    const gameplay::Cell above{.x = cell.x, .y = cell.y + 1, .z = cell.z};
    const content::BlockId onTop = world.block(above.x, above.y, above.z);
    if (m_blocks->needsSupport(onTop))
    {
        world.setBlock(above.x, above.y, above.z, content::kAir);
        m_effects->spawnDrop(onTop, above, held);
    }
}

F32 InteractionSystem::chopFactor(const gameplay::Cell& cell) const
{
    // A tree of this many blocks takes the block's own time to chop.
    constexpr F32 kUsualHeight = 4.0F;
    const world::World& world = *m_session->world();
    if (!m_blocks->crown(world.block(cell.x, cell.y, cell.z)))
    {
        return 1.0F;
    }
    const auto trunk =
        gameplay::findTrunk([&world](core::I32 x, core::I32 y, core::I32 z)
                            { return world.block(x, y, z); }, cell);
    return trunk ? static_cast<F32>(trunk->height) / kUsualHeight : 1.0F;
}

} // namespace ekrixi

#ifndef EKRIXI_GAMEPLAY_TREE_FALL_HPP
#define EKRIXI_GAMEPLAY_TREE_FALL_HPP

#include <array>
#include <functional>
#include <optional>
#include <random>
#include <vector>

#include "content/block.hpp"
#include "core/core.hpp"
#include "gameplay/break_progress.hpp"
#include "world/tree_crown.hpp"

namespace ekrixi::gameplay
{

// A column of one block type: a tree trunk. The lowest block is at
// (x, bottomY, z).
struct Trunk
{
    core::I32 x = 0;
    core::I32 bottomY = 0;
    core::I32 z = 0;
    int height = 0;
    content::BlockId block = content::kAir;
};

using BlockQuery =
    std::function<content::BlockId(core::I32, core::I32, core::I32)>;

// Is the cell at world block coordinates solid? (An unloaded cell counts as
// solid, so a tree never falls through terrain that has not streamed in.)
using CellQuery = std::function<bool(core::I32, core::I32, core::I32)>;

// The whole column of the block at `cell`, up and down, or nothing if the cell
// is air.
[[nodiscard]] std::optional<Trunk> findTrunk(const BlockQuery& blockAt,
                                             const Cell& cell);

// A tree that has been cut loose and is tipping over, as a rigid rod hinged on
// the lower edge of its base. Its trunk and crown live in the local space of
// meshTree(): the trunk stands on the origin cell and the crown is grown at
// {0.5, 0, 0.5}.
struct FallingTree
{
    core::U32 id = 0;
    Trunk trunk;
    world::TreeCrown crown;
    // Unit vector, horizontal (x, z): the way the top of the tree falls.
    std::array<core::F32, 2> direction{1.0F, 0.0F};
    // Radians from standing (0) to lying (pi / 2).
    core::F32 angle = 0.0F;
    core::F32 speed = 0.0F;
    bool landed = false;

    // Where the point of local space `local` is now, in world coordinates.
    [[nodiscard]] std::array<core::F32, 3>
    toWorld(const std::array<core::F32, 3>& local) const;

    // Column-major 4x4 matrix with the same effect, for drawing the mesh.
    [[nodiscard]] std::array<core::F32, 16> model() const;
};

// What an item of a felled tree is, and where it lies.
struct FellDrop
{
    content::BlockId block = content::kAir;
    std::array<core::F32, 3> position{};
};

// The block types a felled tree breaks into; kAir leaves that kind out.
struct TreeItems
{
    content::BlockId log = content::kAir;
    content::BlockId leaves = content::kAir;
    content::BlockId stick = content::kAir;
};

// Every tree being felled.
class TreeFalls
{
public:
    // Radians per second squared, scale: a rod of length L hinged at the base
    // tips over with angular acceleration 3g / 2L * sin(angle).
    static constexpr core::F32 kGravity = 20.0F;

    // Starts felling `trunk`, falling towards (dirX, dirZ) (any length; zero
    // falls towards +X). Returns the id of the tree.
    core::U32 start(const Trunk& trunk, world::TreeCrown crown, core::F32 dirX,
                    core::F32 dirZ);

    // Moves every tree on by `dt` seconds. Returns the trees that came to
    // rest, which are no longer in trees().
    std::vector<FallingTree> step(core::F32 dt, const CellQuery& solid);

    [[nodiscard]] const std::vector<FallingTree>& trees() const
    {
        return m_trees;
    }

    void clear() { m_trees.clear(); }

private:
    std::vector<FallingTree> m_trees;
    core::U32 m_nextId = 1;
};

// The items a tree at rest breaks into: a log for every block of the trunk,
// and from every clump of leaves some leaves and sometimes a stick, lying
// where those parts came to rest. A part that lies inside `solid` terrain (a
// branch that sank into the ground) is lifted out of it.
[[nodiscard]] std::vector<FellDrop> fellDrops(const FallingTree& tree,
                                              const TreeItems& items,
                                              const CellQuery& solid,
                                              std::mt19937& random);

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_TREE_FALL_HPP

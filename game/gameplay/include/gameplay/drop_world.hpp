#ifndef EKRIXI_GAMEPLAY_DROP_WORLD_HPP
#define EKRIXI_GAMEPLAY_DROP_WORLD_HPP

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "content/block.hpp"
#include "core/core.hpp"
#include "gameplay/break_progress.hpp"
#include "gameplay/inventory.hpp"

namespace ekrixi::gameplay
{

// What a drop finds at a block position.
enum class Terrain : core::U8
{
    Open,
    Solid,
    // The chunk is not loaded: drops inside it are discarded, and drops next
    // to it are held in as if it were solid.
    Unloaded,
};

// Looks up the block at world block coordinates.
using TerrainQuery = std::function<Terrain(core::I32, core::I32, core::I32)>;

// A drop as it is to be drawn: a small cube of one block type, `scale` blocks
// wide and centred on `position`.
struct DropView
{
    content::BlockId block = content::kAir;
    std::array<core::F32, 3> position{};
    // Unit quaternion, x y z w.
    std::array<core::F32, 4> rotation{0.0F, 0.0F, 0.0F, 1.0F};
    core::F32 scale = 1.0F;
};

// The little cube that falls out of a broken block, simulated with Jolt
// Physics: a spinning item that can be picked up. The terrain is not given to
// Jolt whole: the cells next to each drop get a box body of their own while the
// drop is near, so the cost follows the number of drops.
//
// Drops are not saved: the ones in a chunk that unloads are discarded.
// Everything runs on the thread that calls it.
class DropWorld
{
public:
    // Items in the world at most. Beyond that the oldest item goes first.
    static constexpr std::size_t kMaxDrops = 256;
    // Seconds an item waits to be picked up, and lives.
    static constexpr core::F32 kPickupDelay = 0.5F;
    static constexpr core::F32 kItemLife = 300.0F;
    // How near the player's body centre an item must be to be picked up.
    static constexpr core::F64 kPickupRange = 1.5;

    // `seed` drives the scatter of new drops.
    explicit DropWorld(core::U32 seed = 1);
    ~DropWorld();

    DropWorld(const DropWorld&) = delete;
    DropWorld& operator=(const DropWorld&) = delete;
    DropWorld(DropWorld&&) = delete;
    DropWorld& operator=(DropWorld&&) = delete;

    // The block at `cell` broke: its item appears in the cell.
    void spawnBreak(content::BlockId block, const Cell& cell);

    // One item (a quarter of a block wide) at `position`, moving at `velocity`
    // in blocks per second.
    void spawnItem(content::BlockId block,
                   const std::array<core::F32, 3>& position,
                   const std::array<core::F32, 3>& velocity);

    // Moves everything on by `dt` seconds (in fixed steps) and removes drops
    // that are too old or sit in unloaded terrain.
    void step(core::F32 dt, const TerrainQuery& terrain);

    // Moves the items within kPickupRange of `body` (a point, in blocks) that
    // have room into `inventory`.
    void collect(const std::array<core::F64, 3>& body, Inventory& inventory);

    // Removes every drop.
    void clear();

    // Items that are still in the world.
    [[nodiscard]] std::size_t itemCount() const;

    [[nodiscard]] std::vector<DropView> views() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_DROP_WORLD_HPP

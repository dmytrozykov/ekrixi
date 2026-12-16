#include "gameplay/tree_fall.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace ekrixi::gameplay
{

namespace
{

using core::F32;
using core::I32;

// Longest column that counts as one tree.
constexpr int kMaxTrunk = 64;
// Steps of at most this many seconds, so a long frame can't skip the ground.
constexpr F32 kStep = 1.0F / 120.0F;
constexpr F32 kQuarterTurn = std::numbers::pi_v<F32> * 0.5F;
// A tree starts leaning a hair, as if pushed.
constexpr F32 kFirstLean = 0.03F;
constexpr F32 kFirstSpeed = 0.15F;
// Chance that a clump of leaves gives leaves, and that it gives a stick.
constexpr float kLeavesChance = 0.6F;
constexpr float kStickChance = 0.4F;
// Most blocks a buried item is lifted by.
constexpr int kMaxLift = 16;

} // namespace

std::optional<Trunk> findTrunk(const BlockQuery& blockAt, const Cell& cell)
{
    const content::BlockId block = blockAt(cell.x, cell.y, cell.z);
    if (block == content::kAir)
    {
        return std::nullopt;
    }
    I32 low = cell.y;
    while (cell.y - low < kMaxTrunk &&
           blockAt(cell.x, low - 1, cell.z) == block)
    {
        --low;
    }
    I32 high = cell.y;
    while (high - low < kMaxTrunk && blockAt(cell.x, high + 1, cell.z) == block)
    {
        ++high;
    }
    return Trunk{.x = cell.x,
                 .bottomY = low,
                 .z = cell.z,
                 .height = static_cast<int>(high - low) + 1,
                 .block = block};
}

std::array<F32, 3> FallingTree::toWorld(const std::array<F32, 3>& local) const
{
    const F32 rx = local.at(0) - 0.5F;
    const F32 ry = local.at(1);
    const F32 rz = local.at(2) - 0.5F;
    const F32 dx = direction.at(0);
    const F32 dz = direction.at(1);
    // Along the way of the fall, and across it (which doesn't change).
    const F32 along = (rx * dx) + (rz * dz);
    const F32 acrossX = rx - (along * dx);
    const F32 acrossZ = rz - (along * dz);
    const F32 sine = std::sin(angle);
    const F32 cosine = std::cos(angle);
    const F32 turnedAlong = (along * cosine) + (ry * sine);
    const F32 turnedUp = (ry * cosine) - (along * sine);
    // The trunk is hinged on its lower edge, so lift it by its radius as it
    // lies down: it ends up on the ground, not half in it.
    return {static_cast<F32>(trunk.x) + 0.5F + acrossX + (turnedAlong * dx),
            static_cast<F32>(trunk.bottomY) + (0.5F * sine) + turnedUp,
            static_cast<F32>(trunk.z) + 0.5F + acrossZ + (turnedAlong * dz)};
}

std::array<F32, 16> FallingTree::model() const
{
    const std::array<F32, 3> origin = toWorld({0.0F, 0.0F, 0.0F});
    std::array<F32, 16> matrix{};
    for (std::size_t column = 0; column < 3; ++column)
    {
        std::array<F32, 3> unit{};
        unit.at(column) = 1.0F;
        const std::array<F32, 3> moved = toWorld(unit);
        for (std::size_t row = 0; row < 3; ++row)
        {
            matrix.at((column * 4) + row) = moved.at(row) - origin.at(row);
        }
    }
    for (std::size_t row = 0; row < 3; ++row)
    {
        matrix.at(12 + row) = origin.at(row);
    }
    matrix.at(15) = 1.0F;
    return matrix;
}

core::U32 TreeFalls::start(const Trunk& trunk, world::TreeCrown crown, F32 dirX,
                           F32 dirZ)
{
    const F32 length = std::hypot(dirX, dirZ);
    FallingTree tree;
    tree.id = m_nextId++;
    tree.trunk = trunk;
    tree.crown = std::move(crown);
    tree.direction = length > 1.0e-4F
                         ? std::array<F32, 2>{dirX / length, dirZ / length}
                         : std::array<F32, 2>{1.0F, 0.0F};
    tree.angle = kFirstLean;
    tree.speed = kFirstSpeed;
    m_trees.push_back(std::move(tree));
    return m_trees.back().id;
}

std::vector<FallingTree> TreeFalls::step(F32 dt, const CellQuery& solid)
{
    std::vector<FallingTree> landed;
    for (std::size_t i = m_trees.size(); i-- > 0;)
    {
        FallingTree& tree = m_trees.at(i);
        // A rod as long as the trunk and a little more, for the crown.
        const F32 length = static_cast<F32>(tree.trunk.height) + 1.0F;
        for (F32 left = std::min(dt, 0.1F); left > 0.0F && !tree.landed;)
        {
            const F32 slice = std::min(left, kStep);
            left -= slice;
            tree.speed += 1.5F * TreeFalls::kGravity / length *
                          std::sin(tree.angle) * slice;
            tree.angle += tree.speed * slice;

            // Anything in the way (a hill, another trunk) stops it: look at
            // points along the underside of the trunk.
            const int points = (tree.trunk.height * 2) - 2;
            for (int point = 0; point < points; ++point)
            {
                const F32 s = 1.5F + (0.5F * static_cast<F32>(point));
                const std::array<F32, 3> at = tree.toWorld({0.5F, s, 0.5F});
                if (solid(static_cast<I32>(std::floor(at.at(0))),
                          static_cast<I32>(std::floor(at.at(1) - 0.4F)),
                          static_cast<I32>(std::floor(at.at(2)))))
                {
                    tree.landed = true;
                    break;
                }
            }
            if (tree.angle >= kQuarterTurn)
            {
                tree.angle = kQuarterTurn;
                tree.landed = true;
            }
        }
        if (tree.landed)
        {
            landed.push_back(std::move(tree));
            m_trees.erase(m_trees.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    return landed;
}

std::vector<FellDrop> fellDrops(const FallingTree& tree, const TreeItems& items,
                                const CellQuery& solid, std::mt19937& random)
{
    std::vector<FellDrop> drops;
    const auto unit = [&random]
    {
        return std::uniform_real_distribution<float>(0.0F, 1.0F)(random);
    };
    // A little above where it lies, so items don't start inside the ground.
    const auto add = [&](content::BlockId block, std::array<F32, 3> local)
    {
        if (block == content::kAir)
        {
            return;
        }
        std::array<F32, 3> at = tree.toWorld(local);
        at.at(1) += 0.3F;
        for (int lift = 0;
             lift < kMaxLift && solid(static_cast<I32>(std::floor(at.at(0))),
                                      static_cast<I32>(std::floor(at.at(1))),
                                      static_cast<I32>(std::floor(at.at(2))));
             ++lift)
        {
            at.at(1) += 1.0F;
        }
        drops.push_back({.block = block, .position = at});
    };

    for (int i = 0; i < tree.trunk.height; ++i)
    {
        add(items.log, {0.5F, static_cast<F32>(i) + 0.5F, 0.5F});
    }
    for (const world::LeafBlob& blob : tree.crown.blobs)
    {
        if (unit() < kLeavesChance)
        {
            add(items.leaves, blob.centre);
        }
        if (unit() < kStickChance)
        {
            add(items.stick, blob.centre);
        }
    }
    return drops;
}

} // namespace ekrixi::gameplay

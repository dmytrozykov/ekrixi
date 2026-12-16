#include "world/raycast.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace ekrixi::world
{

using namespace ekrixi::content;

namespace
{

using core::F32;
using core::I32;

} // namespace

std::optional<RayHit> raycast(const World& world, const BlockRegistry& registry,
                              const bx::Vec3& origin, const bx::Vec3& direction,
                              F32 maxDistance)
{
    if (bx::length(direction) < 1e-6F)
    {
        return std::nullopt;
    }
    const bx::Vec3 dir = bx::normalize(direction);
    const std::array<F32, 3> start = {origin.x, origin.y, origin.z};
    const std::array<F32, 3> d = {dir.x, dir.y, dir.z};

    // Amanatides & Woo: walk from cell to cell, always crossing the nearest
    // cell boundary. t[i] is the ray distance to the next boundary on axis i,
    // delta[i] the distance between two boundaries on that axis.
    std::array<I32, 3> cell{};
    std::array<I32, 3> step{};
    std::array<F32, 3> t{};
    std::array<F32, 3> delta{};
    constexpr F32 kInf = std::numeric_limits<F32>::infinity();
    for (std::size_t i = 0; i < 3; ++i)
    {
        cell.at(i) = static_cast<I32>(std::floor(start.at(i)));
        if (d.at(i) > 0.0F)
        {
            step.at(i) = 1;
            delta.at(i) = 1.0F / d.at(i);
            t.at(i) =
                (static_cast<F32>(cell.at(i) + 1) - start.at(i)) * delta.at(i);
        }
        else if (d.at(i) < 0.0F)
        {
            step.at(i) = -1;
            delta.at(i) = -1.0F / d.at(i);
            t.at(i) =
                (start.at(i) - static_cast<F32>(cell.at(i))) * delta.at(i);
        }
        else
        {
            delta.at(i) = kInf;
            t.at(i) = kInf;
        }
    }

    // The face entered on the last step. A ray that starts inside a block
    // (no step yet) reports its top.
    const auto faceFor = [&step](std::size_t axis)
    {
        const bool positiveStep = step.at(axis) > 0;
        // Moving in +axis enters the block through its negative face.
        return static_cast<Face>((axis * 2) + (positiveStep ? 1 : 0));
    };

    std::size_t lastAxis = 0;
    bool moved = false;
    for (;;)
    {
        const BlockId id = world.block(cell.at(0), cell.at(1), cell.at(2));
        if (id != kAir && !registry.isTranslucent(id))
        {
            return RayHit{.x = cell.at(0),
                          .y = cell.at(1),
                          .z = cell.at(2),
                          .face = moved ? faceFor(lastAxis) : Face::PosY,
                          .block = id};
        }

        std::size_t axis = 0;
        if (t.at(1) < t.at(axis))
        {
            axis = 1;
        }
        if (t.at(2) < t.at(axis))
        {
            axis = 2;
        }
        if (t.at(axis) > maxDistance)
        {
            return std::nullopt;
        }
        cell.at(axis) += step.at(axis);
        t.at(axis) += delta.at(axis);
        lastAxis = axis;
        moved = true;
    }
}

} // namespace ekrixi::world

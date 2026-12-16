#ifndef EKRIXI_WORLD_RAYCAST_HPP
#define EKRIXI_WORLD_RAYCAST_HPP

#include <array>
#include <optional>

#include <bx/math.h>

#include "content/block.hpp"
#include "core/core.hpp"
#include "world/world.hpp"

namespace ekrixi::world
{

using namespace ekrixi::content;

struct RayHit
{
    core::I32 x = 0;
    core::I32 y = 0;
    core::I32 z = 0;
    // The face of the block the ray entered through; the block next to it
    // (offset(face) from x, y, z) is where a new block goes.
    Face face = Face::PosY;
    // The block hit.
    BlockId block = kAir;
};

// Per face (indexed by Face).
using FaceMask = std::array<bool, kFaceCount>;

// The first block along the ray, within `maxDistance` of `origin`, that is
// neither air nor see-through (water), or nothing. `direction` need not be
// normalized. Blocks that aren't loaded count as air.
[[nodiscard]] std::optional<RayHit> raycast(const World& world,
                                            const BlockRegistry& registry,
                                            const bx::Vec3& origin,
                                            const bx::Vec3& direction,
                                            core::F32 maxDistance);

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_RAYCAST_HPP

#ifndef EKRIXI_WORLD_WORLD_SETUP_HPP
#define EKRIXI_WORLD_WORLD_SETUP_HPP

#include <cstdint>

#include "core/core.hpp"
#include "world/basic_generator.hpp"
#include "world/tree_crown.hpp"

namespace ekrixi::world
{

enum class GeneratorKind : std::uint8_t
{
    Basic,
    Flat,
};

// What the World tab edits and Game turns into a world: which generator, its
// tweakable values and the seed.
struct WorldSetup
{
    GeneratorKind kind = GeneratorKind::Basic;
    core::U64 seed = BasicGenerator::kDefaultSeed;
    // seed is ignored by the flat generator.
    BasicGeneratorParams basic;
    // The branches and leaves of trees, for every generator.
    TreeCrownParams crown;
    int flatStone = 60; // blocks, then dirt, then one block of grass
    int flatDirt = 3;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_SETUP_HPP

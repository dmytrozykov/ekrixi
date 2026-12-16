#include "world/world_generator.hpp"

namespace ekrixi::world
{

using namespace ekrixi::content;

void WorldGenerator::generateColumn(std::span<Chunk* const> column) const
{
    for (Chunk* chunk : column)
    {
        generate(*chunk);
    }
}

std::optional<TerrainProbe> WorldGenerator::probe(core::I32 /*x*/,
                                                  core::I32 /*z*/) const
{
    return std::nullopt;
}

} // namespace ekrixi::world

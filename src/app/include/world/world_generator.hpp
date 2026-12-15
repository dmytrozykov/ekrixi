#ifndef EKRIXI_WORLD_WORLD_GENERATOR_HPP
#define EKRIXI_WORLD_WORLD_GENERATOR_HPP

#include "world/chunk.hpp"

namespace ekrixi::world
{

// Produces the terrain of a world, one chunk at a time. Implementations (flat,
// noise, caves...) take their own settings (seed, layers) in the constructor,
// so World only ever sees this interface.
class WorldGenerator
{
public:
    WorldGenerator() = default;
    virtual ~WorldGenerator() = default;

    WorldGenerator(const WorldGenerator&) = delete;
    WorldGenerator& operator=(const WorldGenerator&) = delete;
    WorldGenerator(WorldGenerator&&) = delete;
    WorldGenerator& operator=(WorldGenerator&&) = delete;

    // Fills a freshly created, empty chunk. Must be deterministic: the result
    // depends only on chunk.position() and the generator's own settings. It
    // must not touch shared mutable state, so it can later run on worker
    // threads.
    virtual void generate(Chunk& chunk) const = 0;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_GENERATOR_HPP

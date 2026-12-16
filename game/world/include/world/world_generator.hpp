#ifndef EKRIXI_WORLD_WORLD_GENERATOR_HPP
#define EKRIXI_WORLD_WORLD_GENERATOR_HPP

#include <optional>
#include <span>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "world/chunk.hpp"
#include "world/lod_tile.hpp"

namespace ekrixi::world
{

// What a generator's terrain looks like at one point, for the debug overlay.
// All heights are in blocks.
struct TerrainProbe
{
    core::F64 baseHeight = 0.0;    // before erosion
    core::F64 precipitation = 0.0; // 0 (dry) .. 1 (wet)
    core::F64 erosion = 0.0;       // depth of the gullies, blocks
    core::F64 height = 0.0;        // surface, after erosion
};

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

    // Fills every chunk of one column at once, for generators that work on a
    // whole column (a heightmap is computed once, not per chunk). `column`
    // holds freshly created, empty chunks that all share x and z, in any
    // order. Same rules as generate(), and the same result as calling it for
    // each chunk, which is what the default does.
    virtual void generateColumn(std::span<Chunk* const> column) const;

    // A tile of far terrain, at a level of detail of 1 or more. Same rules as
    // generate(). The default generates every chunk the tile covers and
    // downsamples them (see CellBlock), with no apron: it is slow, and the
    // reference the generators that override it are tested against.
    [[nodiscard]] virtual LodTileData
    generateLod(const LodTilePos& position,
                const content::BlockRegistry& registry) const;

    // Terrain description at world block (x, z), if this generator has one.
    [[nodiscard]] virtual std::optional<TerrainProbe> probe(core::I32 x,
                                                            core::I32 z) const;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_WORLD_GENERATOR_HPP

#ifndef EKRIXI_WORLD_BASIC_GENERATOR_HPP
#define EKRIXI_WORLD_BASIC_GENERATOR_HPP

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "content/block.hpp"
#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "world/noise.hpp"
#include "world/world_generator.hpp"

namespace ekrixi::world
{

// Blocks the generator places. A block missing from the registry becomes air.
struct BasicBlocks
{
    content::BlockId stone = content::kAir;
    content::BlockId dirt = content::kAir;
    content::BlockId grass = content::kAir;
    content::BlockId sand = content::kAir;
    content::BlockId gravel = content::kAir;
    content::BlockId water = content::kAir;
    content::BlockId log = content::kAir;
    // Props (see BlockShape); a prop that is missing is never made.
    content::BlockId pebble = content::kAir;
    content::BlockId stick = content::kAir;
    content::BlockId tallGrass = content::kAir;

    [[nodiscard]] static BasicBlocks
    fromRegistry(const content::BlockRegistry& registry);
};

// Every tuning knob of BasicGenerator. Lengths are in blocks. The noise layout
// follows Minecraft alpha/beta: fractal noise at several scales, a coarse 3D
// density grid for the overhangs, a falloff around the surface and a top-down
// pass that lays grass, dirt, sand and gravel over the stone.
struct BasicGeneratorParams
{
    core::U64 seed = 0;

    // Continents: broad land and ocean shapes.
    core::F64 continentWavelength = 1600.0;
    core::F64 continentScale = 110.0; // elevation swing of the continents
    core::F64 landBias = 10.0;        // raises land over the sea on average

    // Roughness: where the land is hilly and where it is mountainous.
    core::F64 roughnessWavelength = 700.0;

    // Hills and mountains: fractal noise scaled by an amplitude that grows
    // with roughness, far from the coast.
    core::F64 terrainWavelength = 260.0;
    core::F64 hillAmplitude = 45.0;
    core::F64 mountainAmplitude = 320.0;

    // Precipitation, 0..1: low frequency noise, plus more rain on high ground.
    core::F64 precipitationWavelength = 1400.0;
    core::F64 orographicRain = 0.25;
    core::F64 orographicHeight = 80.0; // elevation that gets all of it

    // Erosion: gullies run down every slope that is steep enough. Rain sets
    // how deep they are, between minErosion and maxErosion times erosionDepth.
    core::F64 erosionDepth = 16.0;
    core::F64 minErosion = 0.15;
    core::F64 maxErosion = 1.0;
    core::F64 erosionWavelength = 96.0; // first octave, halves for each next
    core::F64 erosionStripes = 2.0;     // gullies per erosion cell
    core::F64 erosionSlopeMin = 0.05;   // slope with no erosion below
    core::F64 erosionSlopeFull = 0.7;   // slope with full erosion above

    // 3D density around the surface: overhangs and cliffs.
    core::F64 limitWavelength = 48.0;     // the low and high limit noises
    core::F64 selectorWavelength = 480.0; // blends between the two limits
    // Blocks of surface displacement per unit of density; also the distance
    // from the surface beyond which the 3D noise cannot change a block.
    core::F64 surfaceFalloff = 8.0;
    core::F64 minOverhang = 0.15; // strength on plains
    core::F64 maxOverhang = 5.0;  // on rugged mountains

    // Surface layers.
    core::F64 beachWavelength = 32.0;
    core::F64 sandThreshold = -0.05;
    core::F64 gravelThreshold = 0.45;
    core::F64 dirtWavelength = 16.0;
    core::F64 dirtDepth = 3.0;     // blocks under the top block
    core::F64 dirtVariation = 1.5; // and how much noise varies it

    // Trees: the world is cut into treeCell x treeCell squares, and each has
    // a trunk with this chance, in a random column of it (never at the far
    // edge, so trunks never touch). Trunks grow from grass.
    core::F64 treeChance = 0.35;

    // Ground cover, per surface column: pebbles on any ground, sticks on grass
    // within stickRadius blocks of a trunk, and tall grass on grass, thickest
    // in the meadows (noise of meadowWavelength; grassChance is the chance at
    // the thickest).
    core::F64 pebbleChance = 0.012;
    core::F64 stickChance = 0.06;
    core::F64 stickRadius = 3.5;
    core::F64 grassChance = 0.3;
    core::F64 meadowWavelength = 24.0;

    // Octaves (grouped together at end for optimal padding)
    int seaLevel = 64;
    int continentOctaves = 4;
    int roughnessOctaves = 3;
    int terrainOctaves = 5;
    int precipitationOctaves = 3;
    int erosionOctaves = 3;
    int limitOctaves = 3;
    int selectorOctaves = 4;
    int beachOctaves = 4;
    int dirtOctaves = 4;
    int treeCell = 8;
    int treeMinHeight = 4; // blocks of trunk
    int treeMaxHeight = 8;
    int meadowOctaves = 2;
};

// A world made of eroded hills, mountains and oceans. No biomes: it is stone
// under dirt and grass, with sand and gravel on the beaches and water up to
// the sea level.
//
// How a column (32 x 256 x 32 blocks) is made:
//
//   1. Continent, roughness and precipitation maps are sampled every 4 blocks
//      and interpolated.
//   2. A heightmap per block: fractal hills, then erosion. Erosion carves
//      gullies along the slope direction of the hills; precipitation sets how
//      deep, and steeper slopes erode more.
//   3. 3D density: the height sets the surface, and coarse 3D noise (sampled
//      every 4 x 8 x 4 blocks, only near the surface) pushes it up and down
//      into overhangs and cliffs.
//   4. Stone below the surface, water in the air below the sea level, then a
//      top-down pass for the grass, dirt, sand and gravel.
//   5. Trunks of log blocks of varying height on some of the grass, decided per
//      column from the seed alone. Their branches and leaves are not blocks:
//      the mesher grows them from the top of each trunk (see tree_crown.hpp).
//
// Everything is a function of the seed and the block coordinates, and nothing
// is mutated after construction, so columns can be made in any order and on
// any thread.
class BasicGenerator final : public WorldGenerator
{
public:
    // Terrain is generated from y = 0 up to here; chunks below are stone and
    // chunks above are air.
    static constexpr int kTerrainHeight = 256;
    static constexpr core::U64 kDefaultSeed = 0x45B6C13D2A9F7E81ULL;

    BasicGenerator(const BasicGeneratorParams& params,
                   const BasicBlocks& blocks);

    void generate(Chunk& chunk) const override;
    void generateColumn(std::span<Chunk* const> chunks) const override;
    // Samples the terrain at the centres of the cells, without making the
    // blocks, so far tiles cost about as much as near chunks.
    [[nodiscard]] LodTileData
    generateLod(const LodTilePos& position,
                const content::BlockRegistry& registry) const override;
    [[nodiscard]] std::optional<TerrainProbe> probe(core::I32 x,
                                                    core::I32 z) const override;

private:
    // Blocks of a 4 x 4 square, interpolated between the sampled corners.
    struct Maps
    {
        core::F64 continent = 0.0;
        core::F64 roughness = 0.0; // 0..1
        core::F64 precipitation = 0.0;
    };

    struct Surface
    {
        core::F64 base = 0.0;     // before erosion
        core::F64 erosion = 0.0;  // blocks carved away
        core::F64 height = 0.0;   // after erosion
        core::F64 overhang = 0.0; // strength of the 3D noise
    };

    [[nodiscard]] static Maps lerpMaps(const Maps& a, const Maps& b,
                                       core::F64 t);
    // The maps at exactly (x, z).
    [[nodiscard]] Maps sampleMaps(core::F64 x, core::F64 z) const;
    [[nodiscard]] Surface surfaceAt(core::F64 x, core::F64 z,
                                    const Maps& maps) const;
    // Interpolated maps at any point, from the four grid corners around it.
    [[nodiscard]] Maps mapsAround(core::F64 x, core::F64 z) const;
    // Blocks of the column at chunk (cx, cz), y = 0 .. kTerrainHeight, in
    // Chunk's layout (x, then z, then y).
    [[nodiscard]] std::vector<content::BlockId> buildColumn(core::I32 cx,
                                                            core::I32 cz) const;
    void layerSurface(std::vector<content::BlockId>& blocks, core::I32 x0,
                      core::I32 z0, int bx, int bz) const;

    // What covers the stone of column (wx, wz) whose surface block is at y.
    struct Cover
    {
        content::BlockId top = content::kAir;
        content::BlockId filler = content::kAir;
        int depth = 0; // blocks of filler under the top
    };

    [[nodiscard]] Cover coverAt(core::I32 wx, core::I32 wz, int y) const;

    // The 3D noise at one point of its grid, in [-1, 1].
    [[nodiscard]] core::F64 terrainNoise(core::F64 x, core::F64 y,
                                         core::F64 z) const;

    // Points of the noise grid that were already sampled, by grid position.
    using NoiseCache = std::unordered_map<ChunkPos, core::F64, ChunkPosHash>;

    // The noise at any point, interpolated from the grid like buildColumn does.
    [[nodiscard]] core::F64 noiseAround(core::F64 x, core::F64 y, core::F64 z,
                                        NoiseCache& cache) const;

    // A column of cells of a LOD tile: its surface, at its centre.
    struct CellColumn
    {
        Surface surface;
        core::F64 x = 0.0;
        core::F64 z = 0.0;
    };

    // Whether the cell of `size` blocks from y = `base` in `column` is ground.
    [[nodiscard]] bool cellSolid(const CellColumn& column, core::I32 base,
                                 int size, NoiseCache& cache) const;
    // The blocks of the cells of `column` in a tile whose lowest block is at
    // y0, from the apron below to the apron above, into `blocks`.
    void fillCells(const CellColumn& column, core::I32 y0, int size,
                   NoiseCache& cache,
                   std::span<content::BlockId, kChunkSize + 2> blocks) const;

    // How far from the surface the 3D noise can still change a block.
    [[nodiscard]] int noiseBand() const;

    // Where the trunk of a tree square is, and how tall; nullopt if the square
    // has none. Decided from the seed alone, whatever the terrain is like.
    struct Trunk
    {
        core::I32 x = 0;
        core::I32 z = 0;
        int height = 0;
    };

    [[nodiscard]] std::optional<Trunk> trunkInSquare(core::I32 cellX,
                                                     core::I32 cellZ) const;
    // Grows a tree trunk in this column if it is the one picked for its
    // square, and its top block is grass with open air above.
    void placeTree(std::vector<content::BlockId>& blocks, core::I32 x0,
                   core::I32 z0, int bx, int bz) const;
    // The trunks placeTree grows in the square of blocks of side `size` from
    // (x0, z0), found without generating it.
    [[nodiscard]] std::vector<TreeSpot> treesIn(core::I32 x0, core::I32 z0,
                                                int size) const;
    // The y of the grass block on top of column (wx, wz), if grass is on top.
    [[nodiscard]] std::optional<int> grassTop(core::I32 wx, core::I32 wz,
                                              NoiseCache& cache) const;

    // Puts a pebble, a stick or a tuft of tall grass on top of the column if
    // it is bare ground with air above. Runs after placeTree.
    void placeGroundCover(std::vector<content::BlockId>& blocks, core::I32 x0,
                          core::I32 z0, int bx, int bz) const;
    // Whether a trunk of the tree squares around is within stickRadius of the
    // column (wx, wz), not counting the column of the trunk itself.
    [[nodiscard]] bool nearTrunk(core::I32 wx, core::I32 wz) const;

    BasicGeneratorParams m_params;
    BasicBlocks m_blocks;

    OctaveNoise m_continent;
    OctaveNoise m_roughness;
    OctaveNoise m_precipitation;
    OctaveNoise m_terrain;
    OctaveNoise m_limitLow;
    OctaveNoise m_limitHigh;
    OctaveNoise m_selector;
    OctaveNoise m_sand;
    OctaveNoise m_gravel;
    OctaveNoise m_dirt;
    core::U64 m_erosionSeed;
    core::U64 m_jitterSeed;
    core::U64 m_treeSeed;
    core::U64 m_coverSeed;
    OctaveNoise m_meadow;
};

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_BASIC_GENERATOR_HPP

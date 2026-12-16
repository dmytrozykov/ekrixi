#include "world/basic_generator.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace ekrixi::world
{

using namespace ekrixi::content;

namespace
{

using core::F64;
using core::I32;
using core::U64;

constexpr int kSize = kChunkSize;
// Blocks between the points of the coarse grids, horizontally and vertically
// (alpha uses 4 x 8 x 4; 4 in Y resolves overhangs).
constexpr int kCellXZ = 4;
constexpr int kCellY = 4;
constexpr int kGridXZ = (kSize / kCellXZ) + 1;
constexpr int kGridY = (BasicGenerator::kTerrainHeight / kCellY) + 1;

constexpr std::size_t kColumnBlocks =
    static_cast<std::size_t>(kSize) * kSize * BasicGenerator::kTerrainHeight;

F64 lerp(F64 a, F64 b, F64 t)
{
    return a + (t * (b - a));
}

F64 clamp01(F64 value)
{
    return std::clamp(value, 0.0, 1.0);
}

F64 smoothstep(F64 edge0, F64 edge1, F64 x)
{
    const F64 t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0 - (2.0 * t));
}

// Each noise gets its own seed, so changing the octaves of one never changes
// another.
U64 subSeed(U64 seed, U64 index)
{
    return mix64(seed + (index * 0x9E3779B97F4A7C15ULL));
}

std::size_t blockIndex(int x, int y, int z)
{
    return static_cast<std::size_t>(x) + (static_cast<std::size_t>(z) * kSize) +
           (static_cast<std::size_t>(y) * kSize * kSize);
}

} // namespace

BasicBlocks BasicBlocks::fromRegistry(const BlockRegistry& registry)
{
    return {.stone = registry.find("stone"),
            .dirt = registry.find("dirt"),
            .grass = registry.find("grass"),
            .sand = registry.find("sand"),
            .gravel = registry.find("gravel"),
            .water = registry.find("water"),
            .log = registry.find("tree_log"),
            .pebble = registry.find("pebble"),
            .stick = registry.find("stick"),
            .tallGrass = registry.find("tall_grass")};
}

BasicGenerator::BasicGenerator(const BasicGeneratorParams& params,
                               const BasicBlocks& blocks)
    : m_params(params),
      m_blocks(blocks),
      m_continent(subSeed(params.seed, 1), params.continentOctaves,
                  params.continentWavelength),
      m_roughness(subSeed(params.seed, 2), params.roughnessOctaves,
                  params.roughnessWavelength),
      m_precipitation(subSeed(params.seed, 3), params.precipitationOctaves,
                      params.precipitationWavelength),
      m_terrain(subSeed(params.seed, 4), params.terrainOctaves,
                params.terrainWavelength),
      m_limitLow(subSeed(params.seed, 5), params.limitOctaves,
                 params.limitWavelength),
      m_limitHigh(subSeed(params.seed, 6), params.limitOctaves,
                  params.limitWavelength),
      m_selector(subSeed(params.seed, 7), params.selectorOctaves,
                 params.selectorWavelength),
      m_sand(subSeed(params.seed, 8), params.beachOctaves,
             params.beachWavelength),
      m_gravel(subSeed(params.seed, 9), params.beachOctaves,
               params.beachWavelength),
      m_dirt(subSeed(params.seed, 10), params.dirtOctaves,
             params.dirtWavelength),
      m_erosionSeed(subSeed(params.seed, 11)),
      m_jitterSeed(subSeed(params.seed, 12)),
      m_treeSeed(subSeed(params.seed, 13)),
      m_coverSeed(subSeed(params.seed, 14)),
      m_meadow(subSeed(params.seed, 15), params.meadowOctaves,
               params.meadowWavelength)
{
}

BasicGenerator::Maps BasicGenerator::sampleMaps(F64 x, F64 z) const
{
    const BasicGeneratorParams& p = m_params;
    Maps maps;
    maps.continent = m_continent.sample(x, z);
    maps.roughness = clamp01(0.5 + (0.7 * m_roughness.sample(x, z)));

    // More rain on high ground, which is what makes mountains erode most.
    const F64 elevation = p.landBias + (p.continentScale * maps.continent);
    const F64 orographic =
        p.orographicRain * clamp01(elevation / p.orographicHeight);
    maps.precipitation =
        clamp01(0.5 + (0.55 * m_precipitation.sample(x, z)) + orographic);
    return maps;
}

BasicGenerator::Maps BasicGenerator::lerpMaps(const Maps& a, const Maps& b,
                                              F64 t)
{
    return {.continent = lerp(a.continent, b.continent, t),
            .roughness = lerp(a.roughness, b.roughness, t),
            .precipitation = lerp(a.precipitation, b.precipitation, t)};
}

BasicGenerator::Maps BasicGenerator::mapsAround(F64 x, F64 z) const
{
    const F64 gx = std::floor(x / kCellXZ) * kCellXZ;
    const F64 gz = std::floor(z / kCellXZ) * kCellXZ;
    const F64 tx = (x - gx) / kCellXZ;
    const F64 tz = (z - gz) / kCellXZ;
    return lerpMaps(
        lerpMaps(sampleMaps(gx, gz), sampleMaps(gx + kCellXZ, gz), tx),
        lerpMaps(sampleMaps(gx, gz + kCellXZ),
                 sampleMaps(gx + kCellXZ, gz + kCellXZ), tx),
        tz);
}

BasicGenerator::Surface BasicGenerator::surfaceAt(F64 x, F64 z,
                                                  const Maps& maps) const
{
    const BasicGeneratorParams& p = m_params;

    // Hills, and mountains inland where the roughness is high.
    const F64 inland = smoothstep(-0.1, 0.55, maps.continent);
    const F64 amplitude =
        p.hillAmplitude +
        (p.mountainAmplitude * maps.roughness * maps.roughness * inland);
    const NoiseGrad hills = m_terrain.sampleGrad(x, z);
    const F64 seaLevel = static_cast<F64>(p.seaLevel);
    const F64 base = seaLevel + p.landBias +
                     (p.continentScale * maps.continent) +
                     (amplitude * hills.value);

    // Ocean floors stay smooth.
    const F64 landward = smoothstep(seaLevel - 10.0, seaLevel + 2.0, base);

    // Erosion. The wetter it is, the deeper the gullies, and they only start
    // where the ground is steep.
    const F64 wetness = lerp(p.minErosion, p.maxErosion, maps.precipitation);
    F64 slopeX = amplitude * hills.dx;
    F64 slopeZ = amplitude * hills.dz;
    const F64 slope = std::hypot(slopeX, slopeZ);
    const F64 strength =
        p.erosionDepth * wetness * landward *
        smoothstep(p.erosionSlopeMin, p.erosionSlopeFull, slope);

    F64 carved = 0.0;
    F64 totalWeight = 0.0;
    F64 weight = 1.0;
    F64 cell = p.erosionWavelength;
    for (int octave = 0; octave < p.erosionOctaves; ++octave)
    {
        totalWeight += weight;
        weight *= 0.5;
    }
    weight = 1.0;
    for (int octave = 0; octave < p.erosionOctaves && strength > 0.0; ++octave)
    {
        // Gullies run down the slope, which finer octaves read from the slope
        // the coarser ones left behind: that is what branches them.
        const F64 length = std::hypot(slopeX, slopeZ);
        const F64 dirX = length > 1e-6 ? slopeX / length : 1.0;
        const F64 dirZ = length > 1e-6 ? slopeZ / length : 0.0;
        const Gully gully =
            gullyNoise(m_erosionSeed + static_cast<U64>(octave), x / cell,
                       z / cell, dirX, dirZ, p.erosionStripes);

        const F64 share = strength * weight * 0.5 / totalWeight;
        carved += (1.0 - gully.value) * share;
        // carved shrinks where the pattern rises, so the height follows it.
        slopeX += gully.dx / cell * share;
        slopeZ += gully.dz / cell * share;
        weight *= 0.5;
        cell *= 0.5;
    }

    // Rugged, dry mountains overhang the most; beaches and valleys not at all.
    const F64 dryness = 1.0 - (0.6 * maps.precipitation);
    const F64 rugged =
        smoothstep(0.2, 0.55, maps.roughness * inland * dryness) * landward;
    return {.base = base,
            .erosion = carved,
            .height = base - carved,
            .overhang = lerp(p.minOverhang, p.maxOverhang, rugged)};
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
std::vector<BlockId> BasicGenerator::buildColumn(I32 cx, I32 cz) const
{
    const BasicGeneratorParams& p = m_params;
    const I32 x0 = cx * kSize;
    const I32 z0 = cz * kSize;
    const int band =
        static_cast<int>(std::ceil(p.maxOverhang * p.surfaceFalloff)) + 2;

    // 1. The maps, every kCellXZ blocks.
    std::array<Maps, static_cast<std::size_t>(kGridXZ) * kGridXZ> grid{};
    for (int k = 0; k < kGridXZ; ++k)
    {
        for (int i = 0; i < kGridXZ; ++i)
        {
            grid.at((static_cast<std::size_t>(k) * kGridXZ) +
                    static_cast<std::size_t>(i)) =
                sampleMaps(static_cast<F64>(x0 + (i * kCellXZ)),
                           static_cast<F64>(z0 + (k * kCellXZ)));
        }
    }

    // 2. The surface of every block column, and the part of the column where
    // the 3D noise can still change a block: farther from the surface than
    // `band`, the falloff alone decides.
    std::array<Surface, static_cast<std::size_t>(kSize) * kSize> surface{};
    std::array<int, static_cast<std::size_t>(kSize) * kSize> bandLo{};
    std::array<int, static_cast<std::size_t>(kSize) * kSize> bandHi{};
    for (int bz = 0; bz < kSize; ++bz)
    {
        for (int bx = 0; bx < kSize; ++bx)
        {
            const auto at = [&grid](int i, int k) -> const Maps&
            {
                return grid.at((static_cast<std::size_t>(k) * kGridXZ) +
                               static_cast<std::size_t>(i));
            };
            const int i = bx / kCellXZ;
            const int k = bz / kCellXZ;
            const F64 tx = (static_cast<F64>(bx % kCellXZ) + 0.5) / kCellXZ;
            const F64 tz = (static_cast<F64>(bz % kCellXZ) + 0.5) / kCellXZ;
            const Maps maps =
                lerpMaps(lerpMaps(at(i, k), at(i + 1, k), tx),
                         lerpMaps(at(i, k + 1), at(i + 1, k + 1), tx), tz);

            const std::size_t col = (static_cast<std::size_t>(bz) * kSize) +
                                    static_cast<std::size_t>(bx);
            surface.at(col) = surfaceAt(static_cast<F64>(x0 + bx) + 0.5,
                                        static_cast<F64>(z0 + bz) + 0.5, maps);
            const F64 height = surface.at(col).height;
            bandLo.at(col) = std::clamp(
                static_cast<int>(std::floor(height)) - band, 0, kTerrainHeight);
            bandHi.at(col) = std::clamp(
                static_cast<int>(std::ceil(height)) + band, 0, kTerrainHeight);
        }
    }

    // 3. 3D noise on the coarse grid, only where some block that reads the
    // point is inside its band.
    std::vector<F64> noise(static_cast<std::size_t>(kGridXZ) * kGridXZ * kGridY,
                           0.0);
    const auto noiseIndex = [](int i, int ky, int k)
    {
        return (((static_cast<std::size_t>(ky) * kGridXZ) +
                 static_cast<std::size_t>(k)) *
                kGridXZ) +
               static_cast<std::size_t>(i);
    };
    for (int k = 0; k < kGridXZ; ++k)
    {
        for (int i = 0; i < kGridXZ; ++i)
        {
            // Blocks that interpolate from this point.
            int lo = kTerrainHeight;
            int hi = 0;
            for (int bz = std::max((k * kCellXZ) - kCellXZ + 1, 0);
                 bz <= std::min((k * kCellXZ) + kCellXZ - 1, kSize - 1); ++bz)
            {
                for (int bx = std::max((i * kCellXZ) - kCellXZ + 1, 0);
                     bx <= std::min((i * kCellXZ) + kCellXZ - 1, kSize - 1);
                     ++bx)
                {
                    const std::size_t col =
                        (static_cast<std::size_t>(bz) * kSize) +
                        static_cast<std::size_t>(bx);
                    lo = std::min(lo, bandLo.at(col));
                    hi = std::max(hi, bandHi.at(col));
                }
            }

            const F64 wx = static_cast<F64>(x0 + (i * kCellXZ));
            const F64 wz = static_cast<F64>(z0 + (k * kCellXZ));
            for (int ky = 0; ky < kGridY; ++ky)
            {
                if (((ky - 1) * kCellY) >= hi || ((ky + 1) * kCellY) <= lo)
                {
                    continue;
                }
                const F64 wy = static_cast<F64>(ky * kCellY);
                const F64 mix =
                    clamp01(0.5 + (1.2 * m_selector.sample(wx, wy, wz)));
                F64 value = 0.0;
                if (mix < 1.0)
                {
                    value += (1.0 - mix) * m_limitLow.sample(wx, wy, wz);
                }
                if (mix > 0.0)
                {
                    value += mix * m_limitHigh.sample(wx, wy, wz);
                }
                noise.at(noiseIndex(i, ky, k)) = std::clamp(value, -1.0, 1.0);
            }
        }
    }

    // 4. Stone below the surface, water up to the sea level.
    std::vector<BlockId> blocks(kColumnBlocks, kAir);
    for (int bz = 0; bz < kSize; ++bz)
    {
        for (int bx = 0; bx < kSize; ++bx)
        {
            const std::size_t col = (static_cast<std::size_t>(bz) * kSize) +
                                    static_cast<std::size_t>(bx);
            const Surface& s = surface.at(col);
            const int lo = bandLo.at(col);
            const int hi = bandHi.at(col);

            for (int y = 0; y < lo; ++y)
            {
                blocks.at(blockIndex(bx, y, bz)) = m_blocks.stone;
            }

            const int i = bx / kCellXZ;
            const int k = bz / kCellXZ;
            const F64 tx = (static_cast<F64>(bx % kCellXZ) + 0.5) / kCellXZ;
            const F64 tz = (static_cast<F64>(bz % kCellXZ) + 0.5) / kCellXZ;
            for (int y = lo; y < hi; ++y)
            {
                const int ky = y / kCellY;
                const F64 ty = (static_cast<F64>(y % kCellY) + 0.5) / kCellY;
                const auto corner = [&](int di, int dy, int dk)
                {
                    return noise.at(noiseIndex(i + di, ky + dy, k + dk));
                };
                const F64 n =
                    lerp(lerp(lerp(corner(0, 0, 0), corner(1, 0, 0), tx),
                              lerp(corner(0, 0, 1), corner(1, 0, 1), tx), tz),
                         lerp(lerp(corner(0, 1, 0), corner(1, 1, 0), tx),
                              lerp(corner(0, 1, 1), corner(1, 1, 1), tx), tz),
                         ty);

                // Positive inside the ground. Below the surface it grows 4
                // times faster, so the noise cannot hollow out the ground.
                const F64 depth = s.height - (static_cast<F64>(y) + 0.5);
                const F64 density =
                    (n * s.overhang) +
                    ((depth > 0.0 ? 4.0 * depth : depth) / p.surfaceFalloff);
                if (density > 0.0)
                {
                    blocks.at(blockIndex(bx, y, bz)) = m_blocks.stone;
                }
                else if (y < p.seaLevel)
                {
                    blocks.at(blockIndex(bx, y, bz)) = m_blocks.water;
                }
            }

            for (int y = hi; y < p.seaLevel; ++y)
            {
                blocks.at(blockIndex(bx, y, bz)) = m_blocks.water;
            }

            layerSurface(blocks, x0, z0, bx, bz);
            placeTree(blocks, x0, z0, bx, bz);
            placeGroundCover(blocks, x0, z0, bx, bz);
        }
    }
    return blocks;
}

// Grass and dirt over the stone, top-down like Minecraft alpha: the first stone
// under air or water is the surface, and the dirt layer reaches a few blocks
// down from it. Beaches get sand and gravel instead.
void BasicGenerator::layerSurface(std::vector<BlockId>& blocks, I32 x0, I32 z0,
                                  int bx, int bz) const
{
    const BasicGeneratorParams& p = m_params;
    const I32 wx = x0 + bx;
    const I32 wz = z0 + bz;

    int remaining = -1; // layer blocks left under the surface; -1 in the air
    BlockId filler = m_blocks.dirt;
    for (int y = kTerrainHeight - 1; y >= 0; --y)
    {
        BlockId& block = blocks.at(blockIndex(bx, y, bz));
        if (block == kAir || block == m_blocks.water)
        {
            remaining = -1;
            continue;
        }
        if (block != m_blocks.stone)
        {
            continue;
        }

        if (remaining == -1)
        {
            const U64 hash = hashColumn(m_jitterSeed, wx, wz);
            const F64 jitter = (hashUnit(hash) * 2.0) - 1.0;
            const F64 jitter2 = (hashUnit(mix64(hash)) * 2.0) - 1.0;

            const int depth = static_cast<int>(
                p.dirtDepth +
                (m_dirt.sample(static_cast<F64>(wx), static_cast<F64>(wz)) *
                 p.dirtVariation) +
                (jitter * 0.25));
            BlockId top = m_blocks.grass;
            filler = m_blocks.dirt;
            if (depth <= 0)
            {
                top = m_blocks.stone;
                filler = m_blocks.stone;
            }
            else if (y >= p.seaLevel - 4 && y <= p.seaLevel + 1)
            {
                const auto fx = static_cast<F64>(wx);
                const auto fz = static_cast<F64>(wz);
                if (m_gravel.sample(fx, fz) + (jitter * 0.2) >
                    p.gravelThreshold)
                {
                    top = m_blocks.gravel;
                    filler = m_blocks.gravel;
                }
                else if (m_sand.sample(fx, fz) + (jitter2 * 0.2) >
                         p.sandThreshold)
                {
                    top = m_blocks.sand;
                    filler = m_blocks.sand;
                }
            }

            remaining = std::max(depth, 0);
            // Under water the top block is the filler: no underwater grass.
            block = y >= p.seaLevel - 1 ? top : filler;
        }
        else if (remaining > 0)
        {
            --remaining;
            block = filler;
        }
    }
}

namespace
{

// Rounds toward negative infinity, so squares below zero are as big as the
// others.
I32 floorDiv(I32 value, I32 divisor)
{
    const I32 quotient = value / divisor;
    return (value % divisor != 0 && value < 0) ? quotient - 1 : quotient;
}

} // namespace

std::optional<BasicGenerator::Trunk>
BasicGenerator::trunkInSquare(I32 cellX, I32 cellZ) const
{
    const BasicGeneratorParams& p = m_params;
    if (m_blocks.log == kAir || p.treeCell < 2 || p.treeMaxHeight < 1)
    {
        return std::nullopt;
    }

    const U64 hash = hashColumn(m_treeSeed, cellX, cellZ);
    if (hashUnit(hash) >= p.treeChance)
    {
        return std::nullopt;
    }

    // Column of the trunk and its height, from the hash of the square.
    const auto spread = static_cast<U64>(p.treeCell - 1);
    const U64 hashX = mix64(hash);
    const U64 hashZ = mix64(hashX);
    const U64 hashHeight = mix64(hashZ);
    const int lowest = std::clamp(p.treeMinHeight, 1, p.treeMaxHeight);
    return Trunk{
        .x = (cellX * p.treeCell) + static_cast<I32>(hashX % spread),
        .z = (cellZ * p.treeCell) + static_cast<I32>(hashZ % spread),
        .height = lowest +
                  static_cast<int>(
                      hashHeight %
                      static_cast<U64>(
                          (std::max(p.treeMaxHeight, lowest) - lowest) + 1))};
}

void BasicGenerator::placeTree(std::vector<BlockId>& blocks, I32 x0, I32 z0,
                               int bx, int bz) const
{
    if (m_params.treeCell < 2)
    {
        return;
    }
    const I32 wx = x0 + bx;
    const I32 wz = z0 + bz;
    const std::optional<Trunk> trunk = trunkInSquare(
        floorDiv(wx, m_params.treeCell), floorDiv(wz, m_params.treeCell));
    if (!trunk || trunk->x != wx || trunk->z != wz)
    {
        return;
    }
    const int height = trunk->height;

    // The top block of the column must be grass: not water, not sand, and
    // nothing overhanging it.
    int top = kTerrainHeight - 1;
    while (top >= 0 && blocks.at(blockIndex(bx, top, bz)) == kAir)
    {
        --top;
    }
    if (top < 0 || top + height >= kTerrainHeight ||
        blocks.at(blockIndex(bx, top, bz)) != m_blocks.grass)
    {
        return;
    }

    for (int y = top + 1; y <= top + height; ++y)
    {
        blocks.at(blockIndex(bx, y, bz)) = m_blocks.log;
    }
}

bool BasicGenerator::nearTrunk(I32 wx, I32 wz) const
{
    const BasicGeneratorParams& p = m_params;
    if (p.treeCell < 2)
    {
        return false;
    }
    const auto reach = static_cast<I32>(std::ceil(p.stickRadius));
    for (I32 cellZ = floorDiv(wz - reach, p.treeCell);
         cellZ <= floorDiv(wz + reach, p.treeCell); ++cellZ)
    {
        for (I32 cellX = floorDiv(wx - reach, p.treeCell);
             cellX <= floorDiv(wx + reach, p.treeCell); ++cellX)
        {
            const std::optional<Trunk> trunk = trunkInSquare(cellX, cellZ);
            if (!trunk || (trunk->x == wx && trunk->z == wz))
            {
                continue;
            }
            const F64 dx = static_cast<F64>(trunk->x - wx);
            const F64 dz = static_cast<F64>(trunk->z - wz);
            if ((dx * dx) + (dz * dz) <= p.stickRadius * p.stickRadius)
            {
                return true;
            }
        }
    }
    return false;
}

void BasicGenerator::placeGroundCover(std::vector<BlockId>& blocks, I32 x0,
                                      I32 z0, int bx, int bz) const
{
    const BasicGeneratorParams& p = m_params;
    int top = kTerrainHeight - 1;
    while (top >= 0 && blocks.at(blockIndex(bx, top, bz)) == kAir)
    {
        --top;
    }
    if (top < 0 || top + 1 >= kTerrainHeight)
    {
        return;
    }
    const BlockId ground = blocks.at(blockIndex(bx, top, bz));
    const bool onGrass = ground == m_blocks.grass;
    const bool bare = onGrass || ground == m_blocks.dirt ||
                      ground == m_blocks.sand || ground == m_blocks.gravel ||
                      ground == m_blocks.stone;
    if (!bare)
    {
        return;
    }

    const I32 wx = x0 + bx;
    const I32 wz = z0 + bz;
    const U64 hash = hashColumn(m_coverSeed, wx, wz);
    BlockId prop = kAir;
    if (onGrass && m_blocks.stick != kAir && hashUnit(hash) < p.stickChance &&
        nearTrunk(wx, wz))
    {
        prop = m_blocks.stick;
    }
    else if (m_blocks.pebble != kAir && hashUnit(mix64(hash)) < p.pebbleChance)
    {
        prop = m_blocks.pebble;
    }
    else if (onGrass && m_blocks.tallGrass != kAir)
    {
        const F64 meadow =
            clamp01(0.5 + (1.2 * m_meadow.sample(static_cast<F64>(wx),
                                                 static_cast<F64>(wz))));
        if (hashUnit(mix64(mix64(hash))) < p.grassChance * meadow)
        {
            prop = m_blocks.tallGrass;
        }
    }
    if (prop != kAir)
    {
        blocks.at(blockIndex(bx, top + 1, bz)) = prop;
    }
}

namespace
{

void fillFromColumn(Chunk& chunk, const std::vector<BlockId>& column,
                    const BasicBlocks& blocks)
{
    const int cy = chunk.position().y;
    if (cy < 0)
    {
        chunk.fill(blocks.stone);
    }
    else if (cy * kSize >= BasicGenerator::kTerrainHeight)
    {
        chunk.fill(kAir);
    }
    else
    {
        chunk.assign(std::span<const BlockId>(column)
                         .subspan(static_cast<std::size_t>(cy) * kChunkVolume,
                                  kChunkVolume)
                         .first<kChunkVolume>());
    }
}

bool inTerrain(const Chunk& chunk)
{
    return chunk.position().y >= 0 &&
           chunk.position().y * kSize < BasicGenerator::kTerrainHeight;
}

} // namespace

void BasicGenerator::generate(Chunk& chunk) const
{
    std::vector<BlockId> column;
    if (inTerrain(chunk))
    {
        column = buildColumn(chunk.position().x, chunk.position().z);
    }
    fillFromColumn(chunk, column, m_blocks);
}

void BasicGenerator::generateColumn(std::span<Chunk* const> chunks) const
{
    const auto needed = std::ranges::find_if(chunks, [](const Chunk* chunk)
                                             { return inTerrain(*chunk); });
    std::vector<BlockId> column;
    if (needed != chunks.end())
    {
        column = buildColumn((*needed)->position().x, (*needed)->position().z);
    }
    for (Chunk* chunk : chunks)
    {
        fillFromColumn(*chunk, column, m_blocks);
    }
}

std::optional<TerrainProbe> BasicGenerator::probe(I32 x, I32 z) const
{
    const F64 wx = static_cast<F64>(x) + 0.5;
    const F64 wz = static_cast<F64>(z) + 0.5;
    const Maps maps = mapsAround(wx, wz);
    const Surface s = surfaceAt(wx, wz, maps);
    return TerrainProbe{.baseHeight = s.base,
                        .precipitation = maps.precipitation,
                        .erosion = s.erosion,
                        .height = s.height};
}

} // namespace ekrixi::world

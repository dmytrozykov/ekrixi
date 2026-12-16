#ifndef EKRIXI_WORLD_NOISE_HPP
#define EKRIXI_WORLD_NOISE_HPP

#include <array>
#include <vector>

#include "core/core.hpp"

namespace ekrixi::world
{

// Small deterministic generator for seeding the noise tables. The same seed
// gives the same sequence on every platform.
class SplitMix64
{
public:
    explicit SplitMix64(core::U64 seed) : m_state(seed) {}

    [[nodiscard]] core::U64 next();
    // [0, 1)
    [[nodiscard]] core::F64 nextUnit();

private:
    core::U64 m_state;
};

// Avalanching 64-bit hash.
[[nodiscard]] core::U64 mix64(core::U64 value);

// Hash of a world column, for per-column jitter that must not depend on the
// order columns are generated in.
[[nodiscard]] core::U64 hashColumn(core::U64 seed, core::I32 x, core::I32 z);

// [0, 1) from a hash.
[[nodiscard]] core::F64 hashUnit(core::U64 hash);

// 2D noise value together with its partial derivatives.
struct NoiseGrad
{
    core::F64 value = 0.0;
    core::F64 dx = 0.0;
    core::F64 dz = 0.0;
};

// Gradient noise on an integer lattice (wavelength 1), seeded. Values are
// roughly in [-1, 1]. Immutable after construction, so one instance can be
// shared between threads.
class PerlinNoise
{
public:
    explicit PerlinNoise(core::U64 seed);

    [[nodiscard]] core::F64 sample(core::F64 x, core::F64 y, core::F64 z) const;
    // 2D, with analytic derivatives.
    [[nodiscard]] NoiseGrad sample(core::F64 x, core::F64 z) const;

private:
    static constexpr std::size_t kTableSize = 256;

    std::array<core::U8, kTableSize * 2> m_perm{};
    core::F64 m_offsetX = 0.0;
    core::F64 m_offsetY = 0.0;
    core::F64 m_offsetZ = 0.0;
};

// Fractal sum of PerlinNoise octaves: each octave has twice the frequency and
// half the amplitude of the one before (like Minecraft alpha's octave noise).
// The sum is divided by the total amplitude, so values stay in about [-1, 1]
// whatever the octave count.
class OctaveNoise
{
public:
    // `wavelength` is the size in blocks of the first (lowest frequency)
    // octave; `wavelengthY` the same along Y for 3D samples.
    OctaveNoise(core::U64 seed, int octaves, core::F64 wavelength,
                core::F64 wavelengthY = 0.0);

    // World block coordinates.
    [[nodiscard]] core::F64 sample(core::F64 x, core::F64 z) const;
    [[nodiscard]] core::F64 sample(core::F64 x, core::F64 y, core::F64 z) const;
    // Derivatives are per block.
    [[nodiscard]] NoiseGrad sampleGrad(core::F64 x, core::F64 z) const;

private:
    std::vector<PerlinNoise> m_octaves;
    core::F64 m_frequency;  // first octave, per block
    core::F64 m_frequencyY; // first octave along Y, per block
    core::F64 m_norm;       // 1 / total amplitude
};

// Value and slope of the gully pattern at one point.
struct Gully
{
    // 1 on a ridge line, -1 in the bottom of a gully.
    core::F64 value = 1.0;
    // Derivative of `value` with respect to p, ignoring the window blend.
    core::F64 dx = 0.0;
    core::F64 dz = 0.0;
};

// Stripes that run along (dirX, dirZ) (a unit vector, the way water flows
// downhill) and repeat across it `stripes` times per lattice cell. Each cell of
// a jittered lattice carries its own stripes, centred on a random point;
// neighbouring cells are blended with a Gaussian window so the pattern is
// continuous. `p` is in lattice cells.
//
// This is the erosion filter of Fewes / Clayjohn ("phacelle" noise), reduced to
// what a heightmap needs.
[[nodiscard]] Gully gullyNoise(core::U64 seed, core::F64 px, core::F64 pz,
                               core::F64 dirX, core::F64 dirZ,
                               core::F64 stripes);

} // namespace ekrixi::world

#endif // EKRIXI_WORLD_NOISE_HPP

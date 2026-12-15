#include "world/noise.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace ekrixi::world
{

namespace
{

using core::F64;
using core::I32;
using core::U64;
using core::U8;

constexpr U64 kGoldenGamma = 0x9E3779B97F4A7C15ULL;

F64 fade(F64 t)
{
    return t * t * t * ((t * ((t * 6.0) - 15.0)) + 10.0);
}

F64 lerp(F64 a, F64 b, F64 t)
{
    return a + (t * (b - a));
}

// The 12 edge directions of the cube (improved Perlin noise), padded to 16.
F64 grad3(int hash, F64 x, F64 y, F64 z)
{
    const int h = hash & 15;
    const F64 u = h < 8 ? x : y;
    F64 v = z;
    if (h < 4)
    {
        v = y;
    }
    else if (h == 12 || h == 14)
    {
        v = x;
    }
    return (((h & 1) == 0) ? u : -u) + (((h & 2) == 0) ? v : -v);
}

struct Grad2
{
    F64 x;
    F64 z;
};

// 16 unit directions, evenly spaced.
constexpr std::array<Grad2, 16> kGrad2 = {{
    {.x = 1.0, .z = 0.0},
    {.x = 0.9238795325112867, .z = 0.3826834323650898},
    {.x = 0.7071067811865476, .z = 0.7071067811865476},
    {.x = 0.3826834323650898, .z = 0.9238795325112867},
    {.x = 0.0, .z = 1.0},
    {.x = -0.3826834323650898, .z = 0.9238795325112867},
    {.x = -0.7071067811865476, .z = 0.7071067811865476},
    {.x = -0.9238795325112867, .z = 0.3826834323650898},
    {.x = -1.0, .z = 0.0},
    {.x = -0.9238795325112867, .z = -0.3826834323650898},
    {.x = -0.7071067811865476, .z = -0.7071067811865476},
    {.x = -0.3826834323650898, .z = -0.9238795325112867},
    {.x = 0.0, .z = -1.0},
    {.x = 0.3826834323650898, .z = -0.9238795325112867},
    {.x = 0.7071067811865476, .z = -0.7071067811865476},
    {.x = 0.9238795325112867, .z = -0.3826834323650898},
}};

// 2D gradient noise with unit gradients peaks at sqrt(2) / 2.
constexpr F64 kNorm2 = std::numbers::sqrt2;

} // namespace

U64 SplitMix64::next()
{
    m_state += kGoldenGamma;
    U64 z = m_state;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

F64 SplitMix64::nextUnit()
{
    return hashUnit(next());
}

U64 mix64(U64 value)
{
    return SplitMix64(value).next();
}

U64 hashColumn(U64 seed, I32 x, I32 z)
{
    U64 h = mix64(seed ^ (static_cast<U64>(static_cast<core::U32>(x)) << 32U));
    h = mix64(h ^ static_cast<U64>(static_cast<core::U32>(z)));
    return h;
}

F64 hashUnit(U64 hash)
{
    // The top 53 bits make an exactly representable double in [0, 1).
    return static_cast<F64>(hash >> 11U) * (1.0 / 9007199254740992.0);
}

PerlinNoise::PerlinNoise(U64 seed)
{
    SplitMix64 rng(seed);
    m_offsetX = rng.nextUnit() * kTableSize;
    m_offsetY = rng.nextUnit() * kTableSize;
    m_offsetZ = rng.nextUnit() * kTableSize;

    std::array<U8, kTableSize> table{};
    for (std::size_t i = 0; i < kTableSize; ++i)
    {
        table.at(i) = static_cast<U8>(i);
    }
    for (std::size_t i = kTableSize - 1; i > 0; --i)
    {
        const auto j = static_cast<std::size_t>(rng.next() % (i + 1));
        std::swap(table.at(i), table.at(j));
    }
    for (std::size_t i = 0; i < m_perm.size(); ++i)
    {
        m_perm.at(i) = table.at(i % kTableSize);
    }
}

F64 PerlinNoise::sample(F64 x, F64 y, F64 z) const
{
    x += m_offsetX;
    y += m_offsetY;
    z += m_offsetZ;
    const F64 fx = std::floor(x);
    const F64 fy = std::floor(y);
    const F64 fz = std::floor(z);
    const auto cx = static_cast<std::size_t>(static_cast<I32>(fx) & 255);
    const auto cy = static_cast<std::size_t>(static_cast<I32>(fy) & 255);
    const auto cz = static_cast<std::size_t>(static_cast<I32>(fz) & 255);
    x -= fx;
    y -= fy;
    z -= fz;
    const F64 u = fade(x);
    const F64 v = fade(y);
    const F64 w = fade(z);

    const auto p = [this](std::size_t i) -> std::size_t
    {
        return m_perm.at(i);
    };
    const std::size_t a = p(cx) + cy;
    const std::size_t aa = p(a) + cz;
    const std::size_t ab = p(a + 1) + cz;
    const std::size_t b = p(cx + 1) + cy;
    const std::size_t ba = p(b) + cz;
    const std::size_t bb = p(b + 1) + cz;

    const auto g = [&](std::size_t hash, F64 gx, F64 gy, F64 gz)
    {
        return grad3(static_cast<int>(p(hash)), gx, gy, gz);
    };

    return lerp(
        lerp(lerp(g(aa, x, y, z), g(ba, x - 1, y, z), u),
             lerp(g(ab, x, y - 1, z), g(bb, x - 1, y - 1, z), u), v),
        lerp(
            lerp(g(aa + 1, x, y, z - 1), g(ba + 1, x - 1, y, z - 1), u),
            lerp(g(ab + 1, x, y - 1, z - 1), g(bb + 1, x - 1, y - 1, z - 1), u),
            v),
        w);
}

NoiseGrad PerlinNoise::sample(F64 x, F64 z) const
{
    x += m_offsetX;
    z += m_offsetZ;
    const F64 fx = std::floor(x);
    const F64 fz = std::floor(z);
    const auto cx = static_cast<std::size_t>(static_cast<I32>(fx) & 255);
    const auto cz = static_cast<std::size_t>(static_cast<I32>(fz) & 255);
    const F64 tx = x - fx;
    const F64 tz = z - fz;

    const auto gradient = [this, cx, cz](std::size_t dx,
                                         std::size_t dz) -> const Grad2&
    {
        const std::size_t row = m_perm.at(cx + dx) + cz + dz;
        return kGrad2.at(static_cast<std::size_t>(m_perm.at(row) & 15U));
    };
    const Grad2& ga = gradient(0, 0);
    const Grad2& gb = gradient(1, 0);
    const Grad2& gc = gradient(0, 1);
    const Grad2& gd = gradient(1, 1);

    const F64 va = (ga.x * tx) + (ga.z * tz);
    const F64 vb = (gb.x * (tx - 1)) + (gb.z * tz);
    const F64 vc = (gc.x * tx) + (gc.z * (tz - 1));
    const F64 vd = (gd.x * (tx - 1)) + (gd.z * (tz - 1));

    const F64 ux = fade(tx);
    const F64 uz = fade(tz);
    // d/dt of the quintic fade: 30 t^2 (t - 1)^2.
    const F64 dux = 30.0 * tx * tx * (tx - 1) * (tx - 1);
    const F64 duz = 30.0 * tz * tz * (tz - 1) * (tz - 1);

    const F64 k = va - vb - vc + vd;
    NoiseGrad out;
    out.value = va + (ux * (vb - va)) + (uz * (vc - va)) + (ux * uz * k);
    out.dx = ga.x + (ux * (gb.x - ga.x)) + (uz * (gc.x - ga.x)) +
             (ux * uz * (ga.x - gb.x - gc.x + gd.x)) +
             (dux * ((uz * k) + vb - va));
    out.dz = ga.z + (ux * (gb.z - ga.z)) + (uz * (gc.z - ga.z)) +
             (ux * uz * (ga.z - gb.z - gc.z + gd.z)) +
             (duz * ((ux * k) + vc - va));
    out.value *= kNorm2;
    out.dx *= kNorm2;
    out.dz *= kNorm2;
    return out;
}

OctaveNoise::OctaveNoise(U64 seed, int octaves, F64 wavelength, F64 wavelengthY)
    : m_frequency(1.0 / wavelength),
      m_frequencyY(1.0 / (wavelengthY > 0.0 ? wavelengthY : wavelength))
{
    SplitMix64 rng(seed);
    F64 total = 0.0;
    F64 amplitude = 1.0;
    for (int i = 0; i < octaves; ++i)
    {
        m_octaves.emplace_back(rng.next());
        total += amplitude;
        amplitude *= 0.5;
    }
    m_norm = total > 0.0 ? 1.0 / total : 0.0;
}

F64 OctaveNoise::sample(F64 x, F64 z) const
{
    return sampleGrad(x, z).value;
}

F64 OctaveNoise::sample(F64 x, F64 y, F64 z) const
{
    F64 sum = 0.0;
    F64 frequency = 1.0;
    F64 amplitude = 1.0;
    for (const PerlinNoise& octave : m_octaves)
    {
        sum += amplitude * octave.sample(x * m_frequency * frequency,
                                         y * m_frequencyY * frequency,
                                         z * m_frequency * frequency);
        frequency *= 2.0;
        amplitude *= 0.5;
    }
    return sum * m_norm;
}

NoiseGrad OctaveNoise::sampleGrad(F64 x, F64 z) const
{
    NoiseGrad sum;
    F64 frequency = 1.0;
    F64 amplitude = 1.0;
    for (const PerlinNoise& octave : m_octaves)
    {
        const NoiseGrad n = octave.sample(x * m_frequency * frequency,
                                          z * m_frequency * frequency);
        sum.value += amplitude * n.value;
        // amplitude * frequency is 1 for every octave, so the per-block
        // derivative of each octave is just its lattice derivative times the
        // first octave's frequency.
        sum.dx += n.dx;
        sum.dz += n.dz;
        frequency *= 2.0;
        amplitude *= 0.5;
    }
    sum.value *= m_norm;
    sum.dx *= m_norm * m_frequency;
    sum.dz *= m_norm * m_frequency;
    return sum;
}

Gully gullyNoise(U64 seed, F64 px, F64 pz, F64 dirX, F64 dirZ, F64 stripes)
{
    constexpr F64 kTwoPi = 2.0 * std::numbers::pi;
    // exp(-kWindow * d^2): about 0.5 cells of standard deviation.
    constexpr F64 kWindow = 2.0;

    const F64 perpX = -dirZ;
    const F64 perpZ = dirX;
    const F64 cellX = std::floor(px);
    const F64 cellZ = std::floor(pz);
    const F64 frequency = kTwoPi * stripes;

    F64 weightSum = 0.0;
    F64 valueSum = 0.0;
    F64 dxSum = 0.0;
    F64 dzSum = 0.0;
    for (int j = -1; j <= 1; ++j)
    {
        for (int i = -1; i <= 1; ++i)
        {
            const F64 cx = cellX + i;
            const F64 cz = cellZ + j;
            const U64 h =
                hashColumn(seed, static_cast<I32>(cx), static_cast<I32>(cz));
            const F64 ox = px - (cx + hashUnit(h));
            const F64 oz = pz - (cz + hashUnit(mix64(h)));

            const F64 weight = std::exp(-kWindow * ((ox * ox) + (oz * oz)));
            const F64 phase = frequency * ((ox * perpX) + (oz * perpZ));
            const F64 slope = -std::sin(phase) * frequency;
            weightSum += weight;
            valueSum += weight * std::cos(phase);
            dxSum += weight * slope * perpX;
            dzSum += weight * slope * perpZ;
        }
    }

    const F64 inv = 1.0 / weightSum;
    return {.value = valueSum * inv, .dx = dxSum * inv, .dz = dzSum * inv};
}

} // namespace ekrixi::world

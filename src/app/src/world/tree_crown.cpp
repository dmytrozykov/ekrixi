#include "world/tree_crown.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "world/noise.hpp"

namespace ekrixi::world
{

namespace
{

using core::F32;
using core::F64;
using core::U16;
using core::U32;
using core::U64;

using Vec = std::array<F64, 3>;

constexpr F64 kPi = std::numbers::pi;
constexpr F64 kGoldenAngle = 2.39996322972865332; // 137.5 degrees, in radians
constexpr F64 kTaper = 0.55;                      // end radius / start radius
// Two blobs closer than this many radii are one blob.
constexpr F64 kMergeDistance = 0.6;
constexpr F64 kMinRadius = 0.05;
constexpr F64 kMaxRadius = 0.3;
constexpr F64 kTrunkRadius = 0.5;

Vec operator+(const Vec& a, const Vec& b)
{
    return {a.at(0) + b.at(0), a.at(1) + b.at(1), a.at(2) + b.at(2)};
}

Vec operator*(const Vec& a, F64 s)
{
    return {a.at(0) * s, a.at(1) * s, a.at(2) * s};
}

F64 dot(const Vec& a, const Vec& b)
{
    return (a.at(0) * b.at(0)) + (a.at(1) * b.at(1)) + (a.at(2) * b.at(2));
}

Vec cross(const Vec& a, const Vec& b)
{
    return {(a.at(1) * b.at(2)) - (a.at(2) * b.at(1)),
            (a.at(2) * b.at(0)) - (a.at(0) * b.at(2)),
            (a.at(0) * b.at(1)) - (a.at(1) * b.at(0))};
}

Vec normalized(const Vec& a)
{
    const F64 length = std::sqrt(dot(a, a));
    return length > 1e-9 ? a * (1.0 / length) : Vec{0.0, 1.0, 0.0};
}

F64 distance(const Vec& a, const Vec& b)
{
    const Vec d = a + (b * -1.0);
    return std::sqrt(dot(d, d));
}

F64 lerp(F64 a, F64 b, F64 t)
{
    return a + (t * (b - a));
}

F32 toF32(F64 value)
{
    return static_cast<F32>(value);
}

std::array<F32, 3> toF32(const Vec& v)
{
    return {toF32(v.at(0)), toF32(v.at(1)), toF32(v.at(2))};
}

// Turns `dir` by `angle` away from itself, towards azimuth `phi` around it.
Vec deflect(const Vec& dir, F64 angle, F64 phi)
{
    const Vec helper =
        std::abs(dir.at(1)) < 0.9 ? Vec{0.0, 1.0, 0.0} : Vec{1.0, 0.0, 0.0};
    const Vec u = normalized(cross(helper, dir));
    const Vec v = cross(dir, u);
    const Vec side = (u * std::cos(phi)) + (v * std::sin(phi));
    return normalized((dir * std::cos(angle)) + (side * std::sin(angle)));
}

struct Grower
{
    Grower(U64 seed, const TreeCrownParams& settings)
        : params(settings), rng(seed)
    {
    }

    TreeCrownParams params;
    SplitMix64 rng;
    TreeCrown crown;
    Vec base{};
    F64 height = 0.0;

    F64 unit() { return rng.nextUnit(); }

    F64 range(F64 lo, F64 hi) { return lerp(lo, hi, unit()); }

    [[nodiscard]] Vec top() const
    {
        return {base.at(0), base.at(1) + height, base.at(2)};
    }

    // Keeps a point inside the reach of the crown.
    [[nodiscard]] Vec clamped(Vec point) const
    {
        const F64 side = kCrownReachSide;
        point.at(0) =
            std::clamp(point.at(0), base.at(0) - side, base.at(0) + side);
        point.at(2) =
            std::clamp(point.at(2), base.at(2) - side, base.at(2) + side);
        point.at(1) = std::clamp(point.at(1), base.at(1),
                                 base.at(1) + height + kCrownReachUp);
        return point;
    }

    // A branch of `segments` straight pieces bending towards +Y, from `start`
    // going `dir`. The points and directions of the pieces are appended to
    // `joints` (the start first) and `dirs` (one per piece).
    struct Limb
    {
        std::vector<Vec> joints;
        std::vector<Vec> dirs;
        F64 length = 0.0;
        F64 startRadius = 0.0;
        F64 endRadius = 0.0;

        [[nodiscard]] F64 radiusAt(F64 along) const
        {
            return lerp(startRadius, endRadius, along);
        }
    };

    Limb growLimb(const Vec& start, Vec dir, F64 length, F64 radius,
                  int segments)
    {
        Limb limb{.joints = {start},
                  .dirs = {},
                  .length = length,
                  .startRadius = radius,
                  .endRadius = std::max(radius * kTaper, kMinRadius * kTaper)};
        const auto twist = static_cast<U16>(rng.next() & 0xFFFFU);
        const F64 piece = length / segments;
        for (int i = 0; i < segments; ++i)
        {
            const F64 from = static_cast<F64>(i) / segments;
            const F64 to = static_cast<F64>(i + 1) / segments;
            const Vec end = clamped(limb.joints.back() + (dir * piece));
            crown.branches.push_back({.start = toF32(limb.joints.back()),
                                      .end = toF32(end),
                                      .startRadius = toF32(limb.radiusAt(from)),
                                      .endRadius = toF32(limb.radiusAt(to)),
                                      .twist = twist});
            limb.joints.push_back(end);
            limb.dirs.push_back(dir);
            dir =
                normalized(dir + Vec{0.0, params.upwardCurve / segments, 0.0});
        }
        return limb;
    }

    void addBlob(const Vec& at, F64 radius, F64 shade)
    {
        for (const LeafBlob& other : crown.blobs)
        {
            const Vec o = {other.centre.at(0), other.centre.at(1),
                           other.centre.at(2)};
            if (distance(o, at) <
                kMergeDistance * static_cast<F64>(other.radius))
            {
                return;
            }
        }
        crown.blobs.push_back({.centre = toF32(at),
                               .radius = toF32(radius),
                               .squash = toF32(range(0.7, 0.9)),
                               .shade = toF32(shade),
                               .seed = static_cast<U16>(rng.next() & 0xFFFFU)});
    }

    // Lower leaves are darker, as if the ones above shaded them.
    [[nodiscard]] F64 shadeAt(F64 y) const
    {
        const F64 low = base.at(1) + (height * params.branchStart);
        const F64 span = (height * (1.0 - params.branchStart)) + 2.0;
        return std::clamp(0.7 + (0.3 * ((y - low) / span)), 0.7, 1.0);
    }

    void addTipBlob(const Limb& limb)
    {
        const F64 size = std::clamp(
            std::sqrt(limb.length / std::max(params.branchLength, 0.1)), 0.6,
            1.1);
        const Vec tip = limb.joints.back();
        addBlob(tip, params.blobRadius * range(0.75, 1.25) * size,
                shadeAt(tip.at(1)));
    }

    void growChildren(const Limb& parent, int count)
    {
        const auto pieces = static_cast<int>(parent.dirs.size());
        for (int c = 0; c < count; ++c)
        {
            // Somewhere along the outer half of the parent.
            const F64 along = range(0.5, 0.95);
            const F64 scaled = along * pieces;
            const int piece = std::min(static_cast<int>(scaled), pieces - 1);
            const F64 within = scaled - piece;
            const auto index = static_cast<std::size_t>(piece);
            const Vec& from = parent.joints.at(index);
            const Vec& to = parent.joints.at(index + 1);
            const Vec start = (from * (1.0 - within)) + (to * within);

            Vec dir =
                deflect(parent.dirs.at(index), range(40.0, 60.0) * kPi / 180.0,
                        range(0.0, 2.0 * kPi));
            dir = normalized(dir + Vec{0.0, 0.15, 0.0});

            const F64 length =
                parent.length * params.childRatio * range(0.8, 1.2);
            const F64 parentRadius = parent.radiusAt(along);
            const F64 radius =
                std::clamp(parentRadius * std::pow(length / parent.length, 1.5),
                           kMinRadius, kMaxRadius);
            addTipBlob(growLimb(start, dir, length, radius, 1));
        }
    }

    void grow(const std::array<F32, 3>& at, int trunkHeight)
    {
        base = {at.at(0), at.at(1), at.at(2)};
        height = std::max(trunkHeight, 1);

        // The crown of the trunk's own top first, so it is never merged away.
        const Vec topOfTrunk = top();
        addBlob(topOfTrunk + Vec{0.0, 0.3, 0.0}, params.blobRadius * 1.1,
                shadeAt(topOfTrunk.at(1)));

        const int lowest = std::max(params.minBranches, 0);
        const int highest = std::max(params.maxBranches, lowest);
        const int count =
            lowest + static_cast<int>(rng.next() %
                                      static_cast<U64>((highest - lowest) + 1));
        const F64 azimuth = range(0.0, 2.0 * kPi);
        for (int i = 0; i < count; ++i)
        {
            // 0 at the lowest branch, 1 at the highest.
            const F64 t = std::clamp(
                (static_cast<F64>(i) + 0.5 + range(-0.3, 0.3)) / count, 0.0,
                1.0);
            const F64 fraction = lerp(params.branchStart, 1.0, t);
            const F64 y = std::min(base.at(1) + (height * fraction),
                                   base.at(1) + height - 0.25);
            const Vec start = {base.at(0), y, base.at(2)};

            const F64 angle =
                lerp(params.downAngleMax, params.downAngleMin, t) +
                range(-8.0, 8.0);
            const F64 phi = azimuth + (kGoldenAngle * i) + range(-0.3, 0.3);
            const Vec dir =
                deflect(Vec{0.0, 1.0, 0.0}, angle * kPi / 180.0, phi);

            // The lower branches are longer, which rounds the crown.
            const F64 length =
                params.branchLength * lerp(1.2, 0.7, t) * range(0.8, 1.2);
            const F64 radius =
                std::clamp(kTrunkRadius * std::pow(length / height, 1.5), 0.07,
                           kMaxRadius);
            const int segments = length > 3.0 ? 3 : 2;
            const Limb limb = growLimb(start, dir, length, radius, segments);
            addTipBlob(limb);

            const int children =
                params.maxChildren > 0
                    ? static_cast<int>(rng.next() %
                                       static_cast<U64>(params.maxChildren + 1))
                    : 0;
            growChildren(limb, children);
        }
    }
};

} // namespace

TreeCrown growCrown(U64 seed, const std::array<F32, 3>& base, int height,
                    const TreeCrownParams& params)
{
    Grower grower(seed, params);
    grower.grow(base, height);
    return std::move(grower.crown);
}

U32 packCrownPoint(const std::array<F32, 3>& point)
{
    const auto axis = [](F32 value, unsigned shift)
    {
        const F32 scaled = std::round((value + kCrownPackOrigin) * 16.0F);
        return static_cast<U32>(std::clamp(scaled, 0.0F, 1023.0F)) << shift;
    };
    return axis(point.at(0), 0) | axis(point.at(1), 10) | axis(point.at(2), 20);
}

std::array<F32, 3> unpackCrownPoint(U32 word)
{
    const auto axis = [word](unsigned shift)
    {
        return (static_cast<F32>((word >> shift) & 1023U) / 16.0F) -
               kCrownPackOrigin;
    };
    return {axis(0), axis(10), axis(20)};
}

void packCrown(const TreeCrown& crown, U16 barkLayer, U16 leafLayer,
               std::vector<U32>& branchWords, std::vector<U32>& blobWords)
{
    const auto byte = [](F32 value, F32 scale)
    {
        return static_cast<U32>(
            std::clamp(std::round(value * scale), 0.0F, 255.0F));
    };

    for (const BranchSegment& branch : crown.branches)
    {
        branchWords.push_back(packCrownPoint(branch.start));
        branchWords.push_back(packCrownPoint(branch.end));
        branchWords.push_back(byte(branch.startRadius, 256.0F) |
                              (byte(branch.endRadius, 256.0F) << 8U) |
                              (static_cast<U32>(barkLayer) << 16U));
        branchWords.push_back(branch.twist);
    }
    for (const LeafBlob& blob : crown.blobs)
    {
        blobWords.push_back(packCrownPoint(blob.centre));
        blobWords.push_back(byte(blob.radius, 32.0F) |
                            (byte(blob.squash, 255.0F) << 8U) |
                            (static_cast<U32>(blob.seed) << 16U));
        blobWords.push_back(static_cast<U32>(leafLayer) |
                            (byte(blob.shade, 255.0F) << 16U));
    }
}

} // namespace ekrixi::world

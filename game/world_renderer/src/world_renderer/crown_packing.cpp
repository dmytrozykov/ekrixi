#include "world_renderer/crown_packing.hpp"

#include <algorithm>
#include <cmath>

namespace ekrixi::world_renderer
{

using namespace ekrixi::world;

using core::F32;
using core::U16;
using core::U32;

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

void packTreeSprite(const TreeCrown& crown, const std::array<int, 3>& base,
                    int trunkHeight, U16 barkLayer, U16 leafLayer,
                    std::vector<U32>& words)
{
    const F32 centreX = static_cast<F32>(base.at(0)) + 0.5F;
    const F32 centreZ = static_cast<F32>(base.at(2)) + 0.5F;
    F32 top = static_cast<F32>(trunkHeight);
    F32 radius = 0.0F;
    for (const LeafBlob& blob : crown.blobs)
    {
        top = std::max(top, blob.centre.at(1) + (blob.radius * blob.squash) -
                                static_cast<F32>(base.at(1)));
        radius = std::max(radius, std::hypot(blob.centre.at(0) - centreX,
                                             blob.centre.at(2) - centreZ) +
                                      blob.radius);
    }

    const auto bits = [](F32 value, U32 max, unsigned shift)
    {
        return static_cast<U32>(
                   std::clamp(std::round(value), 0.0F, static_cast<F32>(max)))
               << shift;
    };
    const auto axis = [&](std::size_t i, unsigned shift)
    {
        return bits(static_cast<F32>(base.at(i) + kTreePackOrigin), 1023U,
                    shift);
    };
    words.push_back(axis(0, 0) | axis(1, 10) | axis(2, 20));
    words.push_back(bits(static_cast<F32>(trunkHeight), 255U, 0) |
                    bits(std::ceil(top), 255U, 8) |
                    bits(radius * 4.0F, 255U, 16));
    words.push_back(static_cast<U32>(leafLayer) |
                    (static_cast<U32>(barkLayer) << 16U));
}

} // namespace ekrixi::world_renderer

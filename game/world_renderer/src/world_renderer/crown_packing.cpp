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

} // namespace ekrixi::world_renderer

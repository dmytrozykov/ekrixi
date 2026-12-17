#include "render/depth_pyramid.hpp"

#include <algorithm>
#include <cassert>
#include <limits>

namespace ekrixi::render
{

using core::F32;
using core::U32;

namespace
{

// Corners closer to the eye plane than this can't be projected.
constexpr F32 kMinW = 1e-4F;

// How much farther than the recorded depth a box must be, so that rounding
// can't hide a surface that lies on its own front face.
constexpr F32 kDepthBias = 5e-7F;

} // namespace

void DepthPyramid::build(std::span<const F32> texels, U32 width, U32 height,
                         U32 stride, const Mat4& viewProj,
                         DepthConvention convention)
{
    m_levels = 0;
    if (width == 0 || height == 0)
    {
        return;
    }
    assert(stride >= width);
    assert(texels.size() >=
           (static_cast<std::size_t>(height - 1) * stride) + width);
    m_viewProj = viewProj;
    m_convention = convention;

    const auto add = [this](U32 w, U32 h) -> Level&
    {
        if (m_levels == m_storage.size())
        {
            m_storage.emplace_back();
        }
        Level& level = m_storage.at(m_levels);
        ++m_levels;
        level.width = w;
        level.height = h;
        level.depth.resize(static_cast<std::size_t>(w) * h);
        return level;
    };

    Level& base = add(width, height);
    for (U32 y = 0; y < height; ++y)
    {
        std::ranges::copy(
            texels.subspan(static_cast<std::size_t>(y) * stride, width),
            base.depth.begin() + static_cast<std::ptrdiff_t>(y) * width);
    }

    while (width > 1 || height > 1)
    {
        width = (width + 1) / 2;
        height = (height + 1) / 2;
        Level& next = add(width, height);
        // Taken after add(), which may move the levels.
        const Level& prev = m_storage.at(m_levels - 2);
        for (U32 y = 0; y < height; ++y)
        {
            const std::size_t top =
                static_cast<std::size_t>(y * 2) * prev.width;
            const std::size_t bottom = static_cast<std::size_t>(std::min(
                                           (y * 2) + 1, prev.height - 1)) *
                                       prev.width;
            for (U32 x = 0; x < width; ++x)
            {
                const U32 left = x * 2;
                const U32 right = std::min(left + 1, prev.width - 1);
                next.depth[(static_cast<std::size_t>(y) * width) + x] =
                    std::max({prev.depth[top + left], prev.depth[top + right],
                              prev.depth[bottom + left],
                              prev.depth[bottom + right]});
            }
        }
    }
}

bool DepthPyramid::occluded(const bx::Vec3& min, const bx::Vec3& max) const
{
    if (empty())
    {
        return false;
    }

    const auto& m = m_viewProj.m;
    F32 lowX = std::numeric_limits<F32>::max();
    F32 lowY = lowX;
    F32 nearest = lowX;
    F32 highX = std::numeric_limits<F32>::lowest();
    F32 highY = highX;
    for (U32 corner = 0; corner < 8; ++corner)
    {
        const F32 x = (corner & 1U) != 0U ? max.x : min.x;
        const F32 y = (corner & 2U) != 0U ? max.y : min.y;
        const F32 z = (corner & 4U) != 0U ? max.z : min.z;
        const F32 w = (x * m[3]) + (y * m[7]) + (z * m[11]) + m[15];
        if (w <= kMinW)
        {
            return false;
        }
        const F32 ndcX = ((x * m[0]) + (y * m[4]) + (z * m[8]) + m[12]) / w;
        const F32 ndcY = ((x * m[1]) + (y * m[5]) + (z * m[9]) + m[13]) / w;
        F32 depth = ((x * m[2]) + (y * m[6]) + (z * m[10]) + m[14]) / w;
        if (m_convention.homogeneousDepth)
        {
            depth = (depth * 0.5F) + 0.5F;
        }
        lowX = std::min(lowX, ndcX);
        highX = std::max(highX, ndcX);
        lowY = std::min(lowY, ndcY);
        highY = std::max(highY, ndcY);
        nearest = std::min(nearest, depth);
    }

    // Outside the captured view nothing is known. A NaN fails these too.
    const bool inside = lowX >= -1.0F && highX <= 1.0F && lowY >= -1.0F &&
                        highY <= 1.0F && nearest >= 0.0F;
    if (!inside)
    {
        return false;
    }

    const Level& base = m_storage.front();
    const F32 u0 = (lowX * 0.5F) + 0.5F;
    const F32 u1 = (highX * 0.5F) + 0.5F;
    F32 v0 = (lowY * 0.5F) + 0.5F;
    F32 v1 = (highY * 0.5F) + 0.5F;
    if (!m_convention.originBottomLeft)
    {
        const F32 bottom = 1.0F - v0;
        v0 = 1.0F - v1;
        v1 = bottom;
    }

    const auto texel = [](F32 at, U32 size)
    {
        return std::min(static_cast<U32>(at * static_cast<F32>(size)),
                        size - 1);
    };
    U32 x0 = texel(u0, base.width);
    U32 x1 = texel(u1, base.width);
    U32 y0 = texel(v0, base.height);
    U32 y1 = texel(v1, base.height);

    // The finest level where the rect spans at most two texels per axis.
    std::size_t level = 0;
    while (level + 1 < m_levels && (x1 - x0 > 1 || y1 - y0 > 1))
    {
        ++level;
        x0 /= 2;
        x1 /= 2;
        y0 /= 2;
        y1 /= 2;
    }

    const Level& coarse = m_storage.at(level);
    for (U32 y = y0; y <= y1; ++y)
    {
        for (U32 x = x0; x <= x1; ++x)
        {
            if (nearest <=
                coarse.depth[(static_cast<std::size_t>(y) * coarse.width) + x] +
                    kDepthBias)
            {
                return false;
            }
        }
    }
    return true;
}

} // namespace ekrixi::render

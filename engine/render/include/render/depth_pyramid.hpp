#ifndef EKRIXI_RENDER_DEPTH_PYRAMID_HPP
#define EKRIXI_RENDER_DEPTH_PYRAMID_HPP

#include <span>
#include <vector>

#include <bx/math.h>

#include "core/core.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

// How the device that wrote a depth texture stores it.
struct DepthConvention
{
    // NDC depth is in [-1, 1] rather than [0, 1].
    bool homogeneousDepth = false;
    // Row 0 of a texture is the bottom of the screen.
    bool originBottomLeft = false;
};

// The max depth of a frame, coarsened, to tell boxes that frame showed hidden.
// Empty until built: hides nothing. Pure math.
class DepthPyramid
{
public:
    // `texels`: width x height window depths in [0, 1] (row 0 as the texture
    // stores it), rows `stride` apart; `viewProj` is that frame's matrix.
    void build(std::span<const core::F32> texels, core::U32 width,
               core::U32 height, core::U32 stride, const Mat4& viewProj,
               DepthConvention convention);

    void clear() { m_levels = 0; }

    [[nodiscard]] bool empty() const { return m_levels == 0; }

    // True only when the box is in front of the near plane, fully inside the
    // captured view, and its nearest depth is behind the farthest depth
    // recorded over every texel its screen rect covers.
    [[nodiscard]] bool occluded(const bx::Vec3& min, const bx::Vec3& max) const;

private:
    struct Level
    {
        core::U32 width = 0;
        core::U32 height = 0;
        std::vector<core::F32> depth;
    };

    // Kept past m_levels, so rebuilding doesn't allocate.
    std::vector<Level> m_storage;
    std::size_t m_levels = 0;
    Mat4 m_viewProj;
    DepthConvention m_convention;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_DEPTH_PYRAMID_HPP

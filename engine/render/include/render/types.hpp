#ifndef EKRIXI_RENDER_TYPES_HPP
#define EKRIXI_RENDER_TYPES_HPP

#include <array>

#include "core/core.hpp"

namespace ekrixi::render
{

// Value of a resource handle that refers to nothing. Render resources store
// the backend's 16-bit handle index and use this when empty.
constexpr core::U16 kInvalidHandle = 0xFFFF;

struct Color
{
    core::U8 r = 0;
    core::U8 g = 0;
    core::U8 b = 0;
    core::U8 a = 255;

    // 0xRRGGBBAA.
    [[nodiscard]] static constexpr Color fromRgba(core::U32 rgba)
    {
        return {.r = static_cast<core::U8>(rgba >> 24U),
                .g = static_cast<core::U8>(rgba >> 16U),
                .b = static_cast<core::U8>(rgba >> 8U),
                .a = static_cast<core::U8>(rgba)};
    }

    // 0xRRGGBBAA.
    [[nodiscard]] constexpr core::U32 toRgba() const
    {
        return (static_cast<core::U32>(r) << 24U) |
               (static_cast<core::U32>(g) << 16U) |
               (static_cast<core::U32>(b) << 8U) | static_cast<core::U32>(a);
    }
};

struct Vec4
{
    core::F32 x = 0.0F;
    core::F32 y = 0.0F;
    core::F32 z = 0.0F;
    core::F32 w = 0.0F;
};

// A 4x4 transform in bgfx's layout (what Camera writes too): translation in
// elements 12..14.
struct Mat4
{
    std::array<core::F32, 16> m{};

    [[nodiscard]] static constexpr Mat4 identity()
    {
        return {.m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    }

    [[nodiscard]] static constexpr Mat4 translation(core::F32 x, core::F32 y,
                                                    core::F32 z)
    {
        return {.m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1}};
    }
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_TYPES_HPP

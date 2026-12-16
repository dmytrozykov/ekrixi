#ifndef EKRIXI_RENDER_RENDER_STATE_HPP
#define EKRIXI_RENDER_RENDER_STATE_HPP

#include "core/core.hpp"

namespace ekrixi::render
{

// Front faces wind clockwise seen from outside (the left-handed convention
// world_renderer::meshChunk emits), so Back culls the counter-clockwise ones.
enum class CullMode : core::U8
{
    None,
    Back,
    Front,
};

enum class DepthTest : core::U8
{
    Always,
    Less,
    LessEqual,
};

enum class BlendMode : core::U8
{
    Opaque,
    Alpha,
};

// The fixed-function state a Material draws with.
struct RenderState
{
    CullMode cull = CullMode::Back;
    DepthTest depth = DepthTest::Less;
    bool depthWrite = true;
    BlendMode blend = BlendMode::Opaque;
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_RENDER_STATE_HPP

#ifndef EKRIXI_WORLD_RENDERER_WORLD_RENDER_RESOURCES_HPP
#define EKRIXI_WORLD_RENDERER_WORLD_RENDER_RESOURCES_HPP

#include <bx/math.h>

#include "content/block_registry.hpp"
#include "core/core.hpp"
#include "render/render.hpp"
#include "world_renderer/chunk_mesher.hpp"

namespace ekrixi::world_renderer
{

// Must match the chunk shader: a quad record is kQuadWords words, and the
// shader makes 6 vertices out of it (12 edge ends in the wireframe view).
inline constexpr render::PullLayout kQuadLayout = {
    .wordsPerItem = kQuadWords, .triangleVertices = 6, .lineVertices = 12};

// Must match shaders/vs_hex.sc: 20 triangles per run (6 sides of 2, and 4 for
// each cap), or their 60 edges in the wireframe view.
inline constexpr render::PullLayout kHexLayout = {
    .wordsPerItem = kHexWords, .triangleVertices = 60, .lineVertices = 120};

inline constexpr core::F32 kNoWater = -1.0e9F;
// How far water is drawn below the top of its block. Keep in step with
// CHUNK_Y_OFFSET in shaders/vs_water.sc.
inline constexpr core::F32 kWaterSurfaceDrop = 0.125F;

inline constexpr core::F32 kNoFog = 1.0e9F;

// Where the water is, for the tint of everything seen through it, and the
// distance fog over the far world.
struct WaterView
{
    // Y of the water surface; water fills everything below it. A very low
    // value means no water.
    core::F32 level = kNoWater;
    bx::Vec3 camera{0.0F, 0.0F, 0.0F};
    // Blocks, horizontally from the camera (see FogRange). kNoFog means none.
    core::F32 fogStart = kNoFog;
    core::F32 fogEnd = kNoFog;
};

// The value of the u_water uniform for `water`.
[[nodiscard]] inline render::Vec4 waterUniform(const WaterView& water)
{
    return {.x = water.level,
            .y = water.camera.x,
            .z = water.camera.y,
            .w = water.camera.z};
}

// Sets the uniforms of shaders/fog.sh on `material`.
inline void setWaterUniforms(render::Material& material, const WaterView& water)
{
    material.setVector("u_water", waterUniform(water));
    material.setVector(
        "u_fog",
        {.x = water.fogStart, .y = water.fogEnd, .z = 0.0F, .w = 0.0F});
}

// What more than one of the world's renderers draws with: the block texture
// array, the pool their pulled quads live in and the shaders they share. Must
// outlive them, as their materials and buffers refer to it.
class WorldRenderResources
{
public:
    WorldRenderResources() = default;
    ~WorldRenderResources() = default;

    WorldRenderResources(const WorldRenderResources&) = delete;
    WorldRenderResources& operator=(const WorldRenderResources&) = delete;
    WorldRenderResources(WorldRenderResources&&) = delete;
    WorldRenderResources& operator=(WorldRenderResources&&) = delete;

    // Builds the shared shaders and the block texture array (layer 0 is the
    // "missing texture" checker, layer i + 1 is registry.textureNames()[i],
    // and the crack pictures follow). Returns false, and logs why, if one
    // can't be created or the device can't run pulled draws.
    bool init(const content::BlockRegistry& registry);

    [[nodiscard]] const render::Shader& chunkShader() const
    {
        return m_chunkShader;
    }

    [[nodiscard]] const render::Shader& hexShader() const
    {
        return m_hexShader;
    }

    [[nodiscard]] const render::Shader& waterShader() const
    {
        return m_waterShader;
    }

    [[nodiscard]] const render::Shader& debrisShader() const
    {
        return m_debrisShader;
    }

    [[nodiscard]] const render::Texture& textures() const { return m_textures; }

    [[nodiscard]] render::BufferPool& pool() { return m_pool; }

    // The layer of crack picture `stage` in textures().
    [[nodiscard]] core::U32 crackLayer(int stage) const
    {
        return m_firstCrackLayer + static_cast<core::U32>(stage);
    }

    // Number of crack pictures: assets/textures/blocks/crack_<stage>.png.
    static constexpr int kCrackStages = 10;

private:
    render::Shader m_chunkShader;
    render::Shader m_hexShader;
    render::Shader m_waterShader;
    render::Shader m_debrisShader;
    render::Texture m_textures;
    render::BufferPool m_pool;
    core::U32 m_firstCrackLayer = 0;
};

} // namespace ekrixi::world_renderer

#endif // EKRIXI_WORLD_RENDERER_WORLD_RENDER_RESOURCES_HPP

#ifndef EKRIXI_RENDER_OCCLUSION_PASS_HPP
#define EKRIXI_RENDER_OCCLUSION_PASS_HPP

#include <vector>

#include <bgfx/bgfx.h>
#include <bx/math.h>

#include "core/core.hpp"
#include "render/depth_pyramid.hpp"
#include "render/shader.hpp"
#include "render/types.hpp"

namespace ekrixi::render
{

// The GPU side of occlusion culling: an offscreen target for the main view,
// whose depth is reduced and read back into a DepthPyramid a few frames later,
// and whose colour is copied to the backbuffer.
class OcclusionPass
{
public:
    OcclusionPass();
    ~OcclusionPass() = default;

    OcclusionPass(const OcclusionPass&) = delete;
    OcclusionPass& operator=(const OcclusionPass&) = delete;
    OcclusionPass(OcclusionPass&&) = delete;
    OcclusionPass& operator=(OcclusionPass&&) = delete;

    [[nodiscard]] static bool supported();

    bool init();

    // Frees the GPU resources. Call before bgfx::shutdown(), and destroy the
    // object after it: a pending read-back still writes into it until then.
    void destroy();

    // What the main view draws into.
    [[nodiscard]] bgfx::FrameBufferHandle target() const { return m_target; }

    // After the last draw of the main view: presents its colour and, with
    // `captureDepth`, captures its depth unless the last capture is still on
    // its way.
    void finish(core::U32 width, core::U32 height, const Mat4& viewProj,
                const bx::Vec3& eye, bool captureDepth);

    // With the frame bgfx::frame() returned: builds `pyramid` from the capture
    // if it has arrived.
    void collect(core::U32 frame, DepthPyramid& pyramid);

    // Drops the capture on its way, if any.
    void discard() { m_discard = m_pending; }

    // Where the camera was for the capture last collected.
    [[nodiscard]] const bx::Vec3& eye() const { return m_eye; }

private:
    // Longer side of the image that is read back.
    static constexpr core::U16 kSize = 256;

    void capture(core::U32 width, core::U32 height, const Mat4& viewProj,
                 const bx::Vec3& eye);

    Shader m_presentShader;
    bgfx::ProgramHandle m_reduceProgram = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_depthSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_sceneSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_sizeUniform = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_color = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_depth = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_target = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_reduced = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_readBack = BGFX_INVALID_HANDLE;

    // bgfx writes into this after readTexture(), so it is never resized.
    std::vector<core::F32> m_texels;

    // The capture on its way.
    bool m_pending = false;
    bool m_discard = false;
    core::U32 m_readyFrame = 0;
    core::U32 m_width = 0;
    core::U32 m_height = 0;
    Mat4 m_viewProj;
    bx::Vec3 m_pendingEye{0.0F, 0.0F, 0.0F};

    bx::Vec3 m_eye{0.0F, 0.0F, 0.0F};
};

} // namespace ekrixi::render

#endif // EKRIXI_RENDER_OCCLUSION_PASS_HPP

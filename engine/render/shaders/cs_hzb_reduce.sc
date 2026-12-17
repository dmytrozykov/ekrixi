#include <bgfx_compute.sh>

// The first step of the depth pyramid of occlusion culling (see
// src/render/occlusion_pass.cpp): each texel of the output takes the farthest
// depth of the source texels it covers, so it never hides more than they do.
SAMPLER2D(s_depth, 0);
IMAGE2D_WO(s_reduced, r32f, 1);

// xy: size of the depth texture, zw: size of the used part of the output.
uniform vec4 u_hzbSize;

NUM_THREADS(8, 8, 1)
void main()
{
    ivec2 src = ivec2(u_hzbSize.xy);
    ivec2 dst = ivec2(u_hzbSize.zw);
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    if (texel.x >= dst.x || texel.y >= dst.y)
    {
        return;
    }

    // Integer math, so neighbouring footprints leave no source texel out.
    ivec2 first = ivec2((texel.x * src.x) / dst.x, (texel.y * src.y) / dst.y);
    ivec2 end = ivec2(((texel.x + 1) * src.x + dst.x - 1) / dst.x,
                      ((texel.y + 1) * src.y + dst.y - 1) / dst.y);

    float farthest = 0.0;
    for (int y = first.y; y < end.y; ++y)
    {
        for (int x = first.x; x < end.x; ++x)
        {
            farthest = max(farthest, texelFetch(s_depth, ivec2(x, y), 0).x);
        }
    }
    imageStore(s_reduced, texel, vec4(farthest, 0.0, 0.0, 0.0));
}

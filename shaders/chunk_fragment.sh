#ifndef EKRIXI_CHUNK_FRAGMENT_SH
#define EKRIXI_CHUNK_FRAGMENT_SH

#include <bgfx_shader.sh>
#include "water_fog.sh"

// The opaque fragment shader, shared by the cube chunks (fs_chunk.sc) and the
// hexagonal blocks (fs_hex.sc).

// xy: tiling UV, z: layer in the block texture array.
SAMPLER2DARRAY(s_texColor, 0);

void main()
{
    vec4 color = texture2DArray(s_texColor, v_texcoord0) * v_color0;
    gl_FragColor = vec4(applyWaterFog(color.rgb, v_worldPos), 1.0);
}

#endif // EKRIXI_CHUNK_FRAGMENT_SH

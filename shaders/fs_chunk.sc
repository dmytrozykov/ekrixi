$input v_texcoord0, v_color0

#include <bgfx_shader.sh>

// xy: tiling UV, z: layer in the block texture array.
SAMPLER2DARRAY(s_texColor, 0);

void main()
{
    gl_FragColor = texture2DArray(s_texColor, v_texcoord0) * v_color0;
}

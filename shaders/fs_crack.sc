$input v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>

// xy: tiling UV, z: layer in the block texture array (a crack picture).
SAMPLER2DARRAY(s_texColor, 0);

void main()
{
    gl_FragColor = texture2DArray(s_texColor, v_texcoord0);
}

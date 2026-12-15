$input v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "water_fog.sh"

// xy: tiling UV, z: layer in the block texture array.
SAMPLER2DARRAY(s_texColor, 0);

// How much of the surface covers what is behind it.
#define WATER_ALPHA 0.55

void main()
{
    vec4 color = texture2DArray(s_texColor, v_texcoord0) * v_color0;
    gl_FragColor = vec4(applyWaterFog(color.rgb, v_worldPos), WATER_ALPHA);
}

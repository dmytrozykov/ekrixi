#include <bgfx_shader.sh>

// Copies the offscreen scene to the backbuffer pixel for pixel. Both count
// rows from the same edge, so no backend needs a flip.
SAMPLER2D(s_scene, 0);

void main()
{
    gl_FragColor = texelFetch(s_scene, ivec2(gl_FragCoord.xy), 0);
}

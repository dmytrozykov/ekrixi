$input v_texcoord0, v_color0

#include <bgfx_shader.sh>

SAMPLER2D(s_tex, 0);

// Both the vertex colour and the textures are premultiplied by alpha.
void main()
{
    gl_FragColor = texture2D(s_tex, v_texcoord0.xy) * v_color0;
}

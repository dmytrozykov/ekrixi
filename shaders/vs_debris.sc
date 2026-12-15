$input a_position, a_texcoord0, a_color0
$output v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>

// Pieces of a broken block: ordinary vertex-buffer meshes, since each has its
// own shape and its own patch of the block texture.
void main()
{
    vec4 world = mul(u_model[0], vec4(a_position, 1.0));
    gl_Position = mul(u_viewProj, world);
    v_texcoord0 = a_texcoord0;
    v_color0 = a_color0;
    v_worldPos = world.xyz;
}

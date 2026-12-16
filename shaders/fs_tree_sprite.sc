$input v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "water_fog.sh"

// The shape of a far tree (see vs_tree_sprite.sc): an ellipse of leaves over a
// thin trunk.

SAMPLER2DARRAY(s_texColor, 0);

#define TRUNK_HALF_WIDTH 0.45

void main()
{
    float across = v_texcoord0.x;
    float above = v_texcoord0.y;
    float radius = max(v_color0.x, 0.001);
    float trunk = v_color0.y;
    float top = v_color0.z;

    // The crown starts about half way up the trunk.
    float bottom = trunk * 0.5;
    float halfHeight = max((top - bottom) * 0.5, 0.001);
    vec2 e = vec2(across / radius, (above - bottom - halfHeight) / halfHeight);

    float layer = v_texcoord0.z;
    float shade = 0.65 + 0.25 * clamp(e.y * 0.5 + 0.5, 0.0, 1.0);
    if (dot(e, e) > 1.0)
    {
        if (abs(across) > TRUNK_HALF_WIDTH || above > trunk)
        {
            discard;
        }
        layer = v_color0.w;
        shade = 0.75;
    }

    vec4 color = texture2DArray(s_texColor, vec3(across, -above, floor(layer + 0.5)));
    gl_FragColor = vec4(applyWaterFog(color.rgb * shade, v_worldPos), 1.0);
}

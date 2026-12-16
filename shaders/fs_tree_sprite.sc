$input v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "water_fog.sh"

// The shape of a far tree (see vs_tree_sprite.sc): a lumpy ellipse of light and
// dark clumps of leaves over a thin trunk.

SAMPLER2DARRAY(s_texColor, 0);

#define TRUNK_HALF_WIDTH 0.45
// The crown, as a fraction of the box around its blobs, which they don't fill.
#define CROWN_SCALE 0.8
// Repeats of the leaf texture per block, so the leaves look small.
#define LEAF_REPEAT 2.0
// How far the outline moves in and out, as a fraction of the crown.
#define LUMPINESS 0.6
// Brightness of the darkest and lightest clumps. Larger than a texel, so they
// still show where the mips have averaged the texture out.
#define CLUMP_DARK 0.75
#define CLUMP_LIGHT 1.15

float cellHash(vec2 cell)
{
    return fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
}

// Smooth noise in [0, 1) with one value per unit of p.
float valueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(cellHash(i), cellHash(i + vec2(1.0, 0.0)), f.x),
               mix(cellHash(i + vec2(0.0, 1.0)), cellHash(i + vec2(1.0, 1.0)), f.x),
               f.y);
}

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
    vec2 e = vec2(across / radius, (above - bottom - halfHeight) / halfHeight) /
             CROWN_SCALE;

    float layer = v_texcoord0.z;
    float repeat = LEAF_REPEAT;
    float shade = 0.65 + 0.25 * clamp(e.y * 0.5 + 0.5, 0.0, 1.0);
    float bark = floor(v_color0.w + 0.001);
    vec2 p = vec2(across, above) + fract(v_color0.w + 0.001) * 100.0;
    if (length(e) > 1.0 + (valueNoise(p * 0.9) - 0.5) * LUMPINESS)
    {
        if (abs(across) > TRUNK_HALF_WIDTH || above > trunk)
        {
            discard;
        }
        layer = bark;
        repeat = 1.0;
        shade = 0.75;
    }
    else
    {
        float clump = smoothstep(0.3, 0.7, valueNoise(p * 2.6 + 17.0));
        shade *= mix(CLUMP_DARK, CLUMP_LIGHT, clump);
    }

    vec4 color = texture2DArray(s_texColor, vec3(across * repeat, -above * repeat, floor(layer + 0.5)));
    gl_FragColor = vec4(applyWaterFog(color.rgb * shade, v_worldPos), 1.0);
}

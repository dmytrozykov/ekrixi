// Fading with distance by screen-door dithering: more and more pixels are
// discarded, in a 4x4 Bayer pattern, so nothing has to be sorted or blended.
#ifndef EKRIXI_LOD_FADE_SH
#define EKRIXI_LOD_FADE_SH

// x: distance in blocks at which the fade starts, y: where nothing is left.
uniform vec4 u_fade;

// The 2x2 Bayer matrix, as values in [0, 1).
float bayer2(vec2 cell)
{
    vec2 c = floor(cell);
    return fract(c.x * 0.5 + c.y * c.y * 0.75);
}

void applyLodFade(vec3 position, vec2 pixel)
{
    vec3 camera = mul(u_invView, vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    float left = (u_fade.y - length(position - camera)) / max(u_fade.y - u_fade.x, 0.001);
    float threshold = bayer2(0.5 * pixel) * 0.25 + bayer2(pixel) + 1.0 / 32.0;
    if (left < threshold)
    {
        discard;
    }
}

#endif // EKRIXI_LOD_FADE_SH

#ifndef EKRIXI_PROP_SH
#define EKRIXI_PROP_SH

#include <bgfx_shader.sh>
#include "pull.sh"

// Props (pebbles, sticks, tufts of tall grass), by vertex pulling like the
// chunk quads, shared by vs_prop.sc and vs_prop_low.sc. A record of b_pull is
// one prop, as described at kPropWords in world_renderer/chunk_mesher.hpp; keep
// the two in step. Every kind is PROP_TRIANGLES triangles (3 vertices each, or
// 6 in the wireframe view): 12 for the whole shape, 4 for the simpler one drawn
// further away. The variant bits of the record are the only source of
// randomness, so a prop looks the same every time, near or far.
//
// The triangles are shaded flat, from their own normal, and drawn from both
// sides.
//
// Define PROP_TRIANGLES before including this.

// x and y as in lod_fade.sh; z: the distance in blocks beyond which a prop has
// the simpler shape. Each prop is drawn by one of the two shaders only, picked
// by the distance to its own block, so the choice does not depend on chunks.
uniform vec4 u_fade;

#define PROP_TAU 6.2831853
#define PROP_HEX_STEP 1.0471976

// A float in [0, 1) for number `k` of a prop.
float propRand(uint seed, uint k)
{
    uint h = seed * 747796405u + k * 2891336453u + 12345u;
    h = h ^ (h >> 16u);
    h = h * 2246822519u;
    h = h ^ (h >> 13u);
    h = h * 3266489917u;
    h = h ^ (h >> 16u);
    return float(h & 0xFFFFFu) / 1048576.0;
}

// A flat, squashed stone: two six-sided pyramids base to base. Triangles 0 to
// 5 are the upper ones, 6 to 11 the lower ones; corner 0 is the apex.
vec3 pebblePoint(uint seed, uint tri, uint corner)
{
#if PROP_TRIANGLES == 4
    // The upper pyramid only, on four sides.
    uint sides = 4u;
    float sideStep = 1.5707963;
    uint upperTriangles = 4u;
#else
    uint sides = 6u;
    float sideStep = PROP_HEX_STEP;
    uint upperTriangles = 6u;
#endif
    float rx = 0.13 + 0.09 * propRand(seed, 0u);
    float rz = rx * (0.65 + 0.35 * propRand(seed, 1u));
    float h = 0.08 + 0.09 * propRand(seed, 2u);
    float yaw = propRand(seed, 3u) * PROP_TAU;
    vec2 centre = vec2(0.3 + 0.4 * propRand(seed, 4u),
                       0.3 + 0.4 * propRand(seed, 5u));

    bool upper = tri < upperTriangles;
    uint side = upper ? tri : tri - upperTriangles;
    vec3 p = vec3(0.0, upper ? h : 0.0, 0.0);
    if (corner != 0u)
    {
        uint k = (side + corner - 1u) % sides;
        float angle = float(k) * sideStep;
        float wobble = 0.8 + 0.4 * propRand(seed, 8u + k);
        p = vec3(cos(angle) * rx * wobble, h * 0.4, sin(angle) * rz * wobble);
    }

    float c = cos(yaw);
    float s = sin(yaw);
    return vec3(centre.x + p.x * c - p.z * s, p.y,
                centre.y + p.x * s + p.z * c);
}

// A thin box lying flat. Triangle t is half of face t / 2: faces come in pairs
// along (0), across (1) and up (2), the second of each pair on the far side.
vec3 stickPoint(uint seed, uint tri, uint corner)
{
    float stickLen = 0.6 + 0.3 * propRand(seed, 1u);
    float halfWidth = 0.035;
    float yaw = propRand(seed, 3u) * PROP_TAU;
    vec2 centre = vec2(0.35 + 0.3 * propRand(seed, 4u),
                       0.35 + 0.3 * propRand(seed, 5u));

#if PROP_TRIANGLES == 4
    // The top (face 5) and one long side (face 2).
    uint face = tri < 2u ? 5u : 2u;
#else
    uint face = tri / 2u;
#endif
    uint axisOfFace = face / 2u;
    float farSide = float(face & 1u);
    // The quad's corners: 0 (0, 0), 1 (1, 0), 2 (1, 1), 3 (0, 1), split into
    // (0 1 2) and (0 2 3).
    uint q = (tri & 1u) == 0u ? corner : (corner == 0u ? 0u : corner + 1u);
    float qu = (q == 1u || q == 2u) ? 1.0 : 0.0;
    float qv = q >= 2u ? 1.0 : 0.0;

    vec3 b = vec3(farSide, qu, qv);
    if (axisOfFace == 1u)
    {
        b = vec3(qu, farSide, qv);
    }
    else if (axisOfFace == 2u)
    {
        b = vec3(qu, qv, farSide);
    }

    float along = (b.x - 0.5) * stickLen;
    float across = (b.y - 0.5) * 2.0 * halfWidth;
    float up = b.z * 2.0 * halfWidth;
    float c = cos(yaw);
    float s = sin(yaw);
    return vec3(centre.x + along * c - across * s, up,
                centre.y + along * s + across * c);
}

// Six blades (two in the simpler shape), each a quad (two triangles) that narrows toward its tip and leans
// a little. The tuft's height comes from the variant: tufts are 0.35 to 0.95
// blocks tall, and each blade is a bit shorter or taller than that.
vec3 grassPoint(uint seed, uint tri, uint corner)
{
    uint blade = tri / 2u;
    uint base = 16u + blade * 8u;
    float tuft = 0.35 + 0.6 * propRand(seed, 0u);
    float height = tuft * (0.6 + 0.4 * propRand(seed, base));
    float angle = propRand(seed, base + 1u) * PROP_TAU;
    float radius = 0.28 * propRand(seed, base + 2u);
    float yaw = propRand(seed, base + 3u) * PROP_TAU;
    float lean = propRand(seed, base + 4u) * PROP_TAU;
    float bend = 0.1 + 0.25 * propRand(seed, base + 5u);

    uint q = (tri & 1u) == 0u ? corner : (corner == 0u ? 0u : corner + 1u);
    float side = (q == 1u || q == 2u) ? 1.0 : -1.0;
    float v = q >= 2u ? 1.0 : 0.0;

    float width = 0.07 * (1.0 - 0.75 * v);
    vec2 root = vec2(0.5 + cos(angle) * radius, 0.5 + sin(angle) * radius);
    vec2 offset = vec2(cos(yaw), sin(yaw)) * side * width +
                  vec2(cos(lean), sin(lean)) * bend * tuft * v;
    return vec3(root.x + offset.x, v * height, root.y + offset.y);
}

vec3 propPoint(uint kind, uint seed, uint tri, uint corner)
{
    // One return: FXC warns that an early one leaves the result uninitialized.
    vec3 p;
    if (kind == 1u)
    {
        p = stickPoint(seed, tri, corner);
    }
    else if (kind == 2u)
    {
        p = grassPoint(seed, tri, corner);
    }
    else
    {
        p = pebblePoint(seed, tri, corner);
    }
    return p;
}

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perProp = uint(PROP_TRIANGLES) * (wire ? 6u : 3u);
    uint vertex = uint(gl_VertexID);
    uint prop = vertex / perProp;
    uint i = vertex - prop * perProp;

    uint slot = i;
    if (wire)
    {
        uint edge = i / 2u;
        slot = (edge / 3u) * 3u + (edge % 3u + (i & 1u)) % 3u;
    }

    uint first = uint(u_pull.x) + prop * 2u;
    uint word0 = b_pull[first];
    float layer = float(b_pull[first + 1u] & 0xFFFFu);

    vec3 origin = vec3(float(word0 & 31u),
                       float((word0 >> 5u) & 31u),
                       float((word0 >> 10u) & 31u));
    uint kind = (word0 >> 15u) & 3u;
    uint seed = word0 >> 17u;

    uint tri = slot / 3u;
    uint corner = slot - tri * 3u;

    vec3 a = propPoint(kind, seed, tri, 0u);
    vec3 b = propPoint(kind, seed, tri, 1u);
    vec3 c = propPoint(kind, seed, tri, 2u);
    vec3 local = corner == 0u ? a : (corner == 1u ? b : c);

    vec3 normal = cross(b - a, c - a);
    float len = sqrt(dot(normal, normal));
    float light = len > 1e-8 ? abs(dot(normal / len, normalize(vec3(0.3, 0.9, 0.4)))) : 1.0;
    float shade = 0.6 + 0.4 * light;
    if (kind == 2u)
    {
        // Darker toward the roots.
        shade = shade * (0.55 + 0.45 * clamp(local.y / 0.6, 0.0, 1.0));
    }

    vec3 position = origin + local;
    vec3 camera = mul(u_invView, vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    vec3 centre = mul(u_model[0], vec4(origin + vec3(0.5, 0.0, 0.5), 1.0)).xyz;
    bool isFar = length(centre - camera) > u_fade.z;
#if PROP_TRIANGLES == 4
    bool drawn = isFar;
#else
    bool drawn = !isFar;
#endif
    // A prop the other shader draws is moved out of the clip volume whole.
    gl_Position = drawn ? mul(u_modelViewProj, vec4(position, 1.0))
                        : vec4(2.0, 2.0, 2.0, 1.0);
    v_texcoord0 = vec3(local.x * 2.0 + local.y * 3.0, local.z * 2.0 + local.y * 3.0, layer);
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

#endif // EKRIXI_PROP_SH

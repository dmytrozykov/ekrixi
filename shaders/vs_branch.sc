$output v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "pull.sh"

// Branches of tree crowns, by vertex pulling. A record of b_pull is a tapered
// hexagonal tube from one point to another, as described at kBranchWords in
// world_renderer/crown_packing.hpp; keep the two in step. Like a trunk (vs_hex.sc) it is 6
// sides of 2 triangles and a fan of 4 triangles for each end: 20 triangles,
// 60 vertices, or 120 in the wireframe view.
//
// Front faces are clockwise seen from outside, like the chunk quads.

#define HEX_STEP 1.0471976 // 60 degrees
#define TWO_PI 6.2831853

// A point of the record: 10 bits per axis, 1/16 blocks, from -16.
vec3 unpackPoint(uint word)
{
    return vec3(float(word & 1023u),
                float((word >> 10u) & 1023u),
                float((word >> 20u) & 1023u)) / 16.0 - 16.0;
}

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perRun = wire ? 120u : 60u;
    uint vertex = uint(gl_VertexID);
    uint run = vertex / perRun;
    uint i = vertex - run * perRun;

    // Which of the 60 triangle corners this vertex is (see chunk_vertex.sh for
    // the wireframe).
    uint slot = i;
    if (wire)
    {
        uint edge = i / 2u;
        slot = (edge / 3u) * 3u + (edge % 3u + (i & 1u)) % 3u;
    }

    uint first = uint(u_pull.x) + run * 4u;
    uint word2 = b_pull[first + 2u];
    vec3 start = unpackPoint(b_pull[first]);
    vec3 end = unpackPoint(b_pull[first + 1u]);
    float startRadius = float(word2 & 255u) / 256.0;
    float endRadius = float((word2 >> 8u) & 255u) / 256.0;
    float layer = float(word2 >> 16u);
    float twist = float(b_pull[first + 3u] & 0xFFFFu) / 65536.0 * TWO_PI;

    vec3 axis = end - start;
    float reach = max(sqrt(dot(axis, axis)), 0.0001);
    axis /= reach;
    // A frame round the axis. u x v = -axis, which makes the corners wind like
    // the trunk's.
    vec3 helper = abs(axis.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 u = normalize(cross(helper, axis));
    vec3 v = cross(u, axis);

    uint tri = slot / 3u;
    uint corner = slot - tri * 3u;

    vec3 position;
    vec3 uvw;
    float shade;

    if (tri < 12u)
    {
        // Side s joins corners s and s + 1. Its quad corners are
        // 0 = start s, 1 = start s + 1, 2 = end s + 1, 3 = end s, split into
        // (0 2 1) and (0 3 2).
        uint side = tri / 2u;
        uint corners = (tri & 1u) == 0u ? 0x120u : 0x230u;
        uint q = (corners >> (4u * corner)) & 15u;
        uint k = side + (((q + 1u) >> 1u) & 1u);
        float up = float(q >> 1u);

        float angle = float(k) * HEX_STEP + twist;
        vec3 ring = u * cos(angle) + v * sin(angle);
        position = mix(start + ring * startRadius, end + ring * endRadius, up);
        // The bark wraps once round each side; v runs from the end back.
        uvw = vec3(float(((q + 1u) >> 1u) & 1u), (1.0 - up) * reach, layer);

        float mid = (float(side) + 0.5) * HEX_STEP + twist;
        vec3 normal = u * cos(mid) + v * sin(mid);
        shade = 0.62 + 0.38 * clamp(normal.y * 0.5 + 0.5, 0.0, 1.0);
    }
    else
    {
        // A fan round corner 0: triangle j is corners 0, j, j + 1 (the end
        // one reversed to wind outwards).
        bool isEnd = tri < 16u;
        uint j = (isEnd ? tri - 12u : tri - 16u) + 1u;
        uint k = 0u;
        if (corner == 1u)
        {
            k = isEnd ? j + 1u : j;
        }
        else if (corner == 2u)
        {
            k = isEnd ? j : j + 1u;
        }

        float angle = float(k) * HEX_STEP + twist;
        vec3 ring = u * cos(angle) + v * sin(angle);
        position = isEnd ? end + ring * endRadius : start + ring * startRadius;
        uvw = vec3(0.5 + 0.5 * cos(angle), 0.5 + 0.5 * sin(angle), layer);
        shade = isEnd ? 1.0 : 0.5;
    }

    gl_Position = mul(u_modelViewProj, vec4(position, 1.0));
    v_texcoord0 = uvw;
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

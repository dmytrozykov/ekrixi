$output v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "pull.sh"

// Hexagonal blocks (tree trunks), by vertex pulling like the chunk quads. A
// record of b_pull is a vertical run of one block, as described at kHexWords
// in world_renderer/chunk_mesher.hpp; keep the two in step. The run is a prism with
// 6 sides of 2 triangles and a fan of 4 triangles for each cap: 20 triangles,
// 60 vertices, or 120 in the wireframe view. The hexagon stands in the middle
// of its cell, as wide as the cell along X. A hidden cap collapses to a point.
//
// Front faces are clockwise seen from outside, like the chunk quads.

#define HEX_STEP 1.0471976 // 60 degrees

// Corner k of the hexagon (k counts 60 degrees from +X), in cell units.
vec2 hexCorner(uint k)
{
    float angle = float(k) * HEX_STEP;
    return vec2(0.5 + 0.5 * cos(angle), 0.5 + 0.5 * sin(angle));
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

    uint first = uint(u_pull.x) + run * 3u;
    uint word0 = b_pull[first];
    uint word1 = b_pull[first + 1u];
    uint word2 = b_pull[first + 2u];

    vec3 origin = vec3(float(word0 & 31u),
                       float((word0 >> 5u) & 31u),
                       float((word0 >> 10u) & 31u));
    float height = float(((word0 >> 15u) & 31u) + 1u);
    bool topCap = ((word0 >> 20u) & 1u) != 0u;
    bool bottomCap = ((word0 >> 21u) & 1u) != 0u;
    float sideLayer = float(word1 & 0xFFFFu);
    float topLayer = float(word1 >> 16u);
    float bottomLayer = float(word2 & 0xFFFFu);

    uint tri = slot / 3u;
    uint corner = slot - tri * 3u;

    vec3 local;
    vec3 uvw;
    float shade;

    if (tri < 12u)
    {
        // Side s joins corners s and s + 1. Its quad corners are
        // 0 = bottom s, 1 = bottom s + 1, 2 = top s + 1, 3 = top s, split into
        // (0 2 1) and (0 3 2).
        uint side = tri / 2u;
        uint corners = (tri & 1u) == 0u ? 0x120u : 0x230u;
        uint q = (corners >> (4u * corner)) & 15u;
        uint k = side + (((q + 1u) >> 1u) & 1u);
        float up = float(q >> 1u);

        vec2 c = hexCorner(k);
        local = vec3(c.x, up * height, c.y);
        // The bark wraps once round each side; v runs top to bottom.
        uvw = vec3(float(((q + 1u) >> 1u) & 1u), (1.0 - up) * height, sideLayer);

        float facing = cos((float(side) + 0.5) * HEX_STEP);
        shade = (179.0 + 25.0 * facing * facing) / 255.0;
    }
    else
    {
        // A fan round corner 0: triangle j is corners 0, j, j + 1 (the top
        // one reversed to wind outwards).
        bool isTop = tri < 16u;
        uint j = (isTop ? tri - 12u : tri - 16u) + 1u;
        uint k = 0u;
        if (corner == 1u)
        {
            k = isTop ? j + 1u : j;
        }
        else if (corner == 2u)
        {
            k = isTop ? j : j + 1u;
        }

        vec2 c = hexCorner(k);
        local = vec3(c.x, isTop ? height : 0.0, c.y);
        uvw = vec3(c.x, c.y, isTop ? topLayer : bottomLayer);
        shade = isTop ? 1.0 : 128.0 / 255.0;
        if (!(isTop ? topCap : bottomCap))
        {
            local = vec3(0.0, 0.0, 0.0);
        }
    }

    vec3 position = origin + local;
    gl_Position = mul(u_modelViewProj, vec4(position, 1.0));
    v_texcoord0 = uvw;
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

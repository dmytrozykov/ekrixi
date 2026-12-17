#ifndef EKRIXI_CHUNK_VERTEX_SH
#define EKRIXI_CHUNK_VERTEX_SH

#include <bgfx_shader.sh>
#include "pull.sh"

// Vertex pulling: a chunk has no vertex or index buffer. Its range of b_pull
// holds one record of two words per greedy quad, and the draw has 6 vertices
// per quad (two triangles), or 12 in the wireframe view (the edges of those
// triangles). This works out which corner of which quad gl_VertexID is.
//
// The record is described at kQuadWords in world_renderer/chunk_mesher.hpp. Keep the
// two in step, and the corner order and winding with what the mesher used to
// emit: corners (u, v) = (0,0) (1,0) (1,1) (0,1), front faces clockwise
// seen from outside.

// Everything is moved by this much along Y; the water pass lowers its surface.
#ifndef CHUNK_Y_OFFSET
#define CHUNK_Y_OFFSET 0.0
#endif

// Unit vector along axis a (0 = x, 1 = y, 2 = z).
vec3 unitAxis(uint a)
{
    return vec3(float(a == 0u), float(a == 1u), float(a == 2u));
}

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perQuad = wire ? 12u : 6u;
    uint vertex = uint(gl_VertexID);
    uint quad = vertex / perQuad;
    uint i = vertex - quad * perQuad;

    // Which of the quad's 6 triangle corners this vertex is. A wireframe
    // vertex is the start or end of an edge of a triangle.
    uint slot = i;
    if (wire)
    {
        uint edge = i / 2u;
        slot = (edge / 3u) * 3u + (edge % 3u + (i & 1u)) % 3u;
    }

    uint first = uint(u_pull.x) + quad * 2u;
    uint word0 = b_pull[first];
    uint word1 = b_pull[first + 1u];

    uint col = word0 & 31u;
    uint row = (word0 >> 5u) & 31u;
    uint slice = (word0 >> 10u) & 31u;
    uint width = ((word0 >> 15u) & 31u) + 1u;
    uint height = ((word0 >> 20u) & 31u) + 1u;
    uint face = (word0 >> 25u) & 7u;
    float layer = float(word1 & 0xFFFFu);
    // Cells of far tiles are several blocks wide.
    float scale = float(1u << ((word1 >> 16u) & 7u));

    // Face: PosX, NegX, PosY, NegY, PosZ, NegZ. n is the normal's axis; u
    // and v the axes the quad grows along (v is Y on the side faces).
    uint n = face >> 1u;
    bool positive = (face & 1u) == 0u;
    uint uAxis = n == 0u ? 2u : 0u;
    uint vAxis = n == 1u ? 2u : 1u;

    // Triangles (0 1 2) (0 2 3) wind outward on the positive faces of the
    // right-handed (u, v, n) triple, which only Z is; the others are
    // flipped (0 2 1) (0 3 2).
    bool forward = (n == 2u) == positive;
    uint corners = forward ? 0x320210u : 0x230120u;
    uint corner = (corners >> (4u * slot)) & 15u;
    uint cu = ((corner + 1u) >> 1u) & 1u;
    uint cv = corner >> 1u;

    vec3 position = unitAxis(n) * (float(slice) + float(positive))
                  + unitAxis(uAxis) * float(col + cu * width)
                  + unitAxis(vAxis) * float(row + cv * height);
    position *= scale;
    position.y += CHUNK_Y_OFFSET;
    gl_Position = mul(u_modelViewProj, vec4(position, 1.0));

    // Tile once per block. +Z and -X would run u right to left seen from
    // outside, so flip it there to keep textures from mirroring, and side
    // faces run v top to bottom.
    bool flipU = face == 4u || face == 1u;
    float uStep = float(flipU ? 1u - cu : cu);
    float vStep = float(n != 1u ? 1u - cv : cv);
    v_texcoord0 = vec3(vec2(uStep * float(width), vStep * float(height)) * scale, layer);

    // Shade baked per face so they read as 3D without a lighting pass.
    float shade = n == 0u ? 204.0 / 255.0
                : n == 2u ? 179.0 / 255.0
                : positive ? 1.0 : 128.0 / 255.0;
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

#endif // EKRIXI_CHUNK_VERTEX_SH

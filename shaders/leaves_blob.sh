#ifndef EKRIXI_LEAVES_BLOB_SH
#define EKRIXI_LEAVES_BLOB_SH

// The ball of leaves shared by vs_leaves.sc (the whole ball) and
// vs_leafcore.sc (a smaller, darker one inside the individual leaves of
// vs_foliage.sc). Define BLOB_SCALE (the radius, as a fraction of the record's)
// and BLOB_SHADE (a brightness factor) before including it.

#include <bgfx_shader.sh>
#include "pull.sh"

// Blobs of leaves on tree crowns, by vertex pulling. A record of b_pull is a
// ball, as described at kBlobWords in world_renderer/crown_packing.hpp; keep the two in
// step. The ball is an octahedron with each of its 8 faces cut into
// SUBDIVISIONS^2 triangles (an octasphere): 3 by default, which is 72 triangles,
// 216 vertices (432 in the wireframe view), or 2 or 1 further away, which is 32
// or 8. Every point of the lattice is pushed onto a sphere, then in
// or out by a random amount taken from the integer lattice position, so the two
// faces that share a point move it together and the surface has no cracks.
// Faces are flat shaded.
//
// Front faces are clockwise seen from outside, like the chunk quads.

#ifndef SUBDIVISIONS
#define SUBDIVISIONS 3
#endif
#define LUMPINESS 0.28 // how much a point may move, as a fraction of the radius

// A point of the record: 10 bits per axis, 1/16 blocks, from -16.
vec3 unpackPoint(uint word)
{
    return vec3(float(word & 1023u),
                float((word >> 10u) & 1023u),
                float((word >> 20u) & 1023u)) / 16.0 - 16.0;
}

// [0, 1) from a lattice position (each part is 0..6) and the blob's seed.
float lumpHash(uvec3 p, uint seed)
{
    uint h = p.x * 73856093u ^ p.y * 19349663u ^ p.z * 83492791u ^
             (seed + 1u) * 2654435761u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    return float(h & 0xFFFFu) / 65536.0;
}

// Point (i, j) of a face's lattice, as lattice coordinates (a, b, c) with
// a + b + c = SUBDIVISIONS.
uvec3 latticePoint(uint i, uint j)
{
    return uvec3(uint(SUBDIVISIONS) - i - j, i, j);
}

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perFace = uint(SUBDIVISIONS * SUBDIVISIONS);
    uint perRun = perFace * (wire ? 48u : 24u);
    uint vertex = uint(gl_VertexID);
    uint run = vertex / perRun;
    uint n = vertex - run * perRun;

    uint slot = n;
    if (wire)
    {
        uint edge = n / 2u;
        slot = (edge / 3u) * 3u + (edge % 3u + (n & 1u)) % 3u;
    }

    uint first = uint(u_pull.x) + run * 3u;
    uint word1 = b_pull[first + 1u];
    uint word2 = b_pull[first + 2u];
    vec3 centre = unpackPoint(b_pull[first]);
    float radius = float(word1 & 255u) / 32.0;
    float squash = float((word1 >> 8u) & 255u) / 255.0;
    uint seed = word1 >> 16u;
    float layer = float(word2 & 0xFFFFu);
    float crownShade = float((word2 >> 16u) & 255u) / 255.0;

    uint tri = slot / 3u;
    uint corner = slot - tri * 3u;
    uint face = tri / perFace;
    uint t = tri - face * perFace;

    // The signs of the face: which octant it is in.
    vec3 signs = vec3((face & 1u) == 0u ? 1.0 : -1.0,
                      (face & 2u) == 0u ? 1.0 : -1.0,
                      (face & 4u) == 0u ? 1.0 : -1.0);

    // The three lattice points of the triangle: the upright ones (i + j <
    // SUBDIVISIONS), then those upside down. UP_I and UP_J hold the i and j of
    // the upright ones, 2 bits each.
#if SUBDIVISIONS == 2
    uint upright = 3u;
    uint upI = 0x4u;
    uint upJ = 0x10u;
#else
    uint upright = 6u;
    uint upI = 0x124u;
    uint upJ = 0x940u;
#endif
    uint li[3];
    uint lj[3];
    if (t < upright)
    {
        uint i0 = (upI >> (2u * t)) & 3u;
        uint j0 = (upJ >> (2u * t)) & 3u;
        li[0] = i0;      lj[0] = j0;
        li[1] = i0 + 1u; lj[1] = j0;
        li[2] = i0;      lj[2] = j0 + 1u;
    }
    else
    {
        uint d = t - upright;
        uint i0 = (0x4u >> (2u * d)) & 3u;
        uint j0 = (0x10u >> (2u * d)) & 3u;
        li[0] = i0 + 1u; lj[0] = j0;
        li[1] = i0 + 1u; lj[1] = j0 + 1u;
        li[2] = i0;      lj[2] = j0 + 1u;
    }

    // Winding, decided on the smooth sphere: the octant's parity flips it, as
    // does the lattice order above, so test it instead of working it out.
    vec3 flat0 = normalize(signs * vec3(latticePoint(li[0], lj[0])));
    vec3 flat1 = normalize(signs * vec3(latticePoint(li[1], lj[1])));
    vec3 flat2 = normalize(signs * vec3(latticePoint(li[2], lj[2])));
    // Front faces have cross(e1, e2) pointing outwards, in the order the
    // corners are emitted (see vs_hex.sc).
    bool flip = dot(cross(flat1 - flat0, flat2 - flat0), flat0 + flat1 + flat2) < 0.0;

    vec3 points[3];
    for (uint c = 0u; c < 3u; ++c)
    {
        uvec3 lattice = latticePoint(li[c], lj[c]);
        // Shared between faces: a zero part has the same sign everywhere, and
        // the others carry the sign of the face.
        uvec3 key = uvec3(ivec3(signs * vec3(lattice)) + ivec3(3, 3, 3));
        float lump = 1.0 + LUMPINESS * (2.0 * lumpHash(key, seed) - 1.0);
        vec3 direction = normalize(signs * vec3(lattice));
        direction.y *= squash;
        points[c] = centre + direction * (radius * lump * BLOB_SCALE);
    }
    if (flip)
    {
        vec3 tmp = points[1];
        points[1] = points[2];
        points[2] = tmp;
    }

    vec3 normal = normalize(cross(points[1] - points[0], points[2] - points[0]));
    vec3 position = points[corner];

    // The leaf texture, projected along the axis the face looks along most.
    vec3 a = abs(normal);
    vec2 uv = (a.x >= a.y && a.x >= a.z) ? position.zy
            : (a.y >= a.z) ? position.xz : position.xy;

    float shade = (0.7 + 0.3 * clamp(normal.y * 0.5 + 0.5, 0.0, 1.0)) * crownShade * BLOB_SHADE;

    gl_Position = mul(u_modelViewProj, vec4(position, 1.0));
    v_texcoord0 = vec3(uv, layer);
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

#endif // EKRIXI_LEAVES_BLOB_SH

#ifndef EKRIXI_FOLIAGE_SH
#define EKRIXI_FOLIAGE_SH

#include <bgfx_shader.sh>
#include "pull.sh"

// Individual leaves on tree crowns, by vertex pulling: the "Mesh" leaf style.
// A record of b_pull is the same blob record vs_leaves.sc draws as a ball (see
// kBlobWords in world_renderer/crown_packing.hpp), but here it becomes LEAVES small, nearly
// round leaves lying on and around the ball. Each leaf is a hexagon stretched
// a little along one axis, a fan of 4 triangles: 12 vertices, or 24 in the
// wireframe view. The leaves are seen from both sides, so the material doesn't
// cull. Keep LEAVES in step with world_renderer/crown_packing.hpp.
//
// Every number about a leaf comes from a hash of the blob's seed and the
// leaf's index, so a crown looks the same on every frame and in every mesh.

// LEAVES and LEAF_SIZE come from the including shader.
#define HEX_STEP 1.0471976 // 60 degrees
#define GOLDEN_ANGLE 2.3999632
#define TWO_PI 6.2831853
// LEAF_SIZE is the radius of a leaf, as a fraction of the blob's radius (before
// its own variation); LEAF_NARROW how much narrower than long it is.
#define LEAF_NARROW 0.75

// A point of the record: 10 bits per axis, 1/16 blocks, from -16.
vec3 unpackPoint(uint word)
{
    return vec3(float(word & 1023u),
                float((word >> 10u) & 1023u),
                float((word >> 20u) & 1023u)) / 16.0 - 16.0;
}

// [0, 1) from the blob's seed, a leaf and which of its numbers it is.
float leafHash(uint seed, uint leaf, uint which)
{
    uint h = (seed + 1u) * 2654435761u ^ (leaf + 1u) * 73856093u ^
             (which + 1u) * 19349663u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    return float(h & 0xFFFFu) / 65536.0;
}

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perLeaf = wire ? 24u : 12u;
    uint vertex = uint(gl_VertexID);
    uint leaf = vertex / perLeaf;
    uint n = vertex - leaf * perLeaf;
    uint run = leaf / LEAVES;
    leaf = leaf - run * LEAVES;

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

    // Where the leaf is: spread evenly over the ball (a Fibonacci spiral),
    // then moved about so it doesn't look combed.
    float y = 1.0 - 2.0 * (float(leaf) + 0.5) / float(LEAVES);
    float ring = sqrt(max(1.0 - y * y, 0.0));
    float phi = float(leaf) * GOLDEN_ANGLE + leafHash(seed, 0u, 0u) * TWO_PI;
    vec3 direction = vec3(ring * cos(phi), y, ring * sin(phi));
    direction = normalize(direction + 0.3 * vec3(leafHash(seed, leaf, 1u) - 0.5,
                                                leafHash(seed, leaf, 2u) - 0.5,
                                                leafHash(seed, leaf, 3u) - 0.5));
    // Mostly on the surface of the ball, some of them poking out or sunk in.
    float depth = 0.9 + 0.25 * leafHash(seed, leaf, 4u);
    vec3 mid = centre + vec3(direction.x, direction.y * squash, direction.z) *
                            (radius * depth);

    // Which way it faces: outwards, tipped about so the leaves overlap like
    // scales rather than lying flat as a shell.
    vec3 normal = normalize(direction + 0.5 * vec3(leafHash(seed, leaf, 5u) - 0.5,
                                                   leafHash(seed, leaf, 6u) - 0.5,
                                                   leafHash(seed, leaf, 7u) - 0.5));
    vec3 helper = abs(normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 u = normalize(cross(helper, normal));
    vec3 v = cross(normal, u);
    float turn = leafHash(seed, leaf, 8u) * TWO_PI;
    vec3 along = u * cos(turn) + v * sin(turn);
    vec3 across = cross(normal, along);
    float size = radius * LEAF_SIZE * (0.75 + 0.5 * leafHash(seed, leaf, 9u));

    // A fan round corner 0: triangle j is corners 0, j, j + 1.
    uint tri = slot / 3u;
    uint corner = slot - tri * 3u;
    uint j = tri + 1u;
    uint k = corner == 0u ? 0u : (corner == 1u ? j : j + 1u);
    float angle = float(k) * HEX_STEP;
    vec3 position = mid + (along * cos(angle) + across * (LEAF_NARROW * sin(angle))) * size;

    // A patch of the leaf texture, a different one for each leaf.
    vec2 patch = vec2(leafHash(seed, leaf, 10u), leafHash(seed, leaf, 11u)) * 0.5;
    vec2 uv = patch + 0.5 * vec2(0.5 + 0.5 * cos(angle), 0.5 + 0.5 * sin(angle));

    float shade = (0.65 + 0.35 * clamp(normal.y * 0.5 + 0.5, 0.0, 1.0)) *
                  (0.8 + 0.2 * leafHash(seed, leaf, 12u)) * crownShade;

    gl_Position = mul(u_modelViewProj, vec4(position, 1.0));
    v_texcoord0 = vec3(uv, layer);
    v_color0 = vec4(shade, shade, shade, 1.0);
    v_worldPos = mul(u_model[0], vec4(position, 1.0)).xyz;
}

#endif // EKRIXI_FOLIAGE_SH

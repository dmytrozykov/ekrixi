$output v_texcoord0, v_color0, v_worldPos

#include <bgfx_shader.sh>
#include "pull.sh"

// A far tree as one quad that turns around Y to face the camera, by vertex
// pulling. A record of b_pull is one tree, as described at kTreeWords in
// world_renderer/crown_packing.hpp; keep the two in step. 6 vertices, or 12 in
// the wireframe view.
//
// v_texcoord0: x blocks across from the trunk, y blocks above its base, z the
// layer of the leaves. v_color0: radius of the crown, height of the trunk, top
// of the crown (blocks), layer of the bark plus, as the fraction, a seed for the
// shape of the crown.

void main()
{
    bool wire = u_pull.y > 0.5;
    uint perTree = wire ? 12u : 6u;
    uint vertex = uint(gl_VertexID);
    uint tree = vertex / perTree;
    uint i = vertex - tree * perTree;

    uint slot = i;
    if (wire)
    {
        uint edge = i / 2u;
        slot = (edge / 3u) * 3u + (edge % 3u + (i & 1u)) % 3u;
    }

    uint first = uint(u_pull.x) + tree * 3u;
    uint word0 = b_pull[first];
    uint word1 = b_pull[first + 1u];
    uint word2 = b_pull[first + 2u];

    vec3 base = vec3(float(word0 & 1023u),
                     float((word0 >> 10u) & 1023u),
                     float((word0 >> 20u) & 1023u)) - 256.0 + vec3(0.5, 0.0, 0.5);
    float trunk = float(word1 & 255u);
    float top = float((word1 >> 8u) & 255u);
    float radius = float((word1 >> 16u) & 255u) / 4.0;

    // Corners (0 0) (1 0) (1 1) (0 0) (1 1) (0 1).
    float cu = (slot == 1u || slot == 2u || slot == 4u) ? 1.0 : 0.0;
    float cv = (slot == 2u || slot >= 4u) ? 1.0 : 0.0;

    vec3 origin = mul(u_model[0], vec4(base, 1.0)).xyz;
    vec3 camera = mul(u_invView, vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    vec2 toCamera = camera.xz - origin.xz;
    float len = length(toCamera);
    vec2 right = len > 0.001 ? vec2(-toCamera.y, toCamera.x) / len : vec2(1.0, 0.0);

    float across = (cu * 2.0 - 1.0) * radius;
    vec3 position = origin + vec3(right.x * across, cv * top, right.y * across);
    gl_Position = mul(u_viewProj, vec4(position, 1.0));
    v_texcoord0 = vec3(across, cv * top, float(word2 & 0xFFFFu));
    float seed = float((word0 ^ (word0 >> 10u) ^ (word0 >> 20u)) % 64u) / 128.0;
    v_color0 = vec4(radius, trunk, top, float(word2 >> 16u) + seed);
    v_worldPos = position;
}

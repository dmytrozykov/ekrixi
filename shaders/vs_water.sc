$output v_texcoord0, v_color0, v_worldPos

// Water sits lower than a full block so its surface is visibly below the
// shore. Every water vertex moves down alike, so neighbouring water stays
// joined and the bottom sinks into the solid block under it. Keep in step with
// WorldRenderSystem::kWaterSurfaceDrop.
#define CHUNK_Y_OFFSET (-0.125)

// The chunk vertex shader, shared by the opaque and the water pass.
#include "chunk_vertex.sh"

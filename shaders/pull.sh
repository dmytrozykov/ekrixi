// What a vertex shader needs to pull its vertices from a BufferPool range
// instead of reading vertex attributes. Renderer::drawPulled sets both.
//
// The storage buffer stage must match kPullStage in renderer.cpp. GL promises
// 8 storage buffer bindings, so it stays below that.
#ifndef EKRIXI_PULL_SH
#define EKRIXI_PULL_SH

#include <bgfx_compute.sh>

BUFFER_RO(b_pull, uint, 7);

// x: the first word of this draw's range in b_pull,
// y: 1 when the draw is the wireframe view (edges, not triangles).
uniform vec4 u_pull;

#endif // EKRIXI_PULL_SH

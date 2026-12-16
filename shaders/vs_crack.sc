$output v_texcoord0, v_color0, v_worldPos

// The crack overlay is a cube of block-sized quads like any other chunk
// geometry, so it reuses the chunk vertex shader as it is.
#include "chunk_vertex.sh"

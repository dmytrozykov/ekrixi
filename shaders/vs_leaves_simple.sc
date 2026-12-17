$output v_texcoord0, v_color0, v_worldPos

// Leaves further from the viewer: 8 triangles a ball.
#define SUBDIVISIONS 1
#define BLOB_SCALE 1.0
#define BLOB_SHADE 1.0
#include "leaves_blob.sh"

$output v_texcoord0, v_color0, v_worldPos

// The core of a crown drawn with individual leaves: it fills the gaps between
// them, a little smaller and darker, as the shade inside foliage is.
#define BLOB_SCALE 0.8
#define BLOB_SHADE 0.7
#include "leaves_blob.sh"

#include <bgfx_shader.sh>

// One triangle that covers the screen, from gl_VertexID alone.
void main()
{
    int vertex = int(gl_VertexID);
    float x = vertex == 1 ? 3.0 : -1.0;
    float y = vertex == 2 ? 3.0 : -1.0;
    gl_Position = vec4(x, y, 0.0, 1.0);
}

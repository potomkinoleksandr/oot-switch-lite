#version 460
#extension GL_NV_viewport_array2 : require
// GPU bench geometry shader (src/runtime/nvn_bench.c): a pass-through
// geometry shader as the offline translator writes it (each triangle again,
// its viewport mask with every vertex), to 4 viewport(s).

layout (triangles) in;
layout (triangle_strip, max_vertices = 3) out;

void main()
{
    for (int i = 0; i < 3; i++) {
        gl_ViewportMask[0] = 15;
        gl_Position = gl_in[i].gl_Position;
        EmitVertex();
    }
    EndPrimitive();
}

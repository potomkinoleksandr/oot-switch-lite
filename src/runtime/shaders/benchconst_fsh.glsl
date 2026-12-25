#version 460
// GPU bench fragment shader (src/runtime/nvn_bench.c): no inputs.

layout (location = 0) out vec4 out_colour;

void main()
{
    out_colour = vec4(0.25, 0.5, 0.75, 1.0);
}

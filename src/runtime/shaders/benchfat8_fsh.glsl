#version 460
// GPU bench fragment shader (src/runtime/nvn_bench.c): reads all 8 inputs of
// benchfat8_vsh.

layout (location = 0) in vec4 i0;
layout (location = 1) in vec4 i1;
layout (location = 2) in vec4 i2;
layout (location = 3) in vec4 i3;
layout (location = 4) in vec4 i4;
layout (location = 5) in vec4 i5;
layout (location = 6) in vec4 i6;
layout (location = 7) in vec4 i7;

layout (location = 0) out vec4 out_colour;

void main()
{
    out_colour = (i0 + i1 + i2 + i3 + i4 + i5 + i6 + i7) * 0.125;
}

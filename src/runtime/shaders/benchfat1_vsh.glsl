#version 460
// GPU bench vertex shader (src/runtime/nvn_bench.c): the 11 inputs of
// benchfat8_vsh summed into one output, read by selftest_fsh.

layout (location = 0) in vec4 a0;
layout (location = 1) in vec4 a1;
layout (location = 2) in vec4 a2;
layout (location = 3) in vec4 a3;
layout (location = 4) in vec4 a4;
layout (location = 5) in vec4 a5;
layout (location = 6) in vec4 a6;
layout (location = 7) in vec4 a7;
layout (location = 8) in vec4 a8;
layout (location = 9) in vec4 a9;
layout (location = 10) in vec4 a10;

layout (location = 0) out vec4 o0;

layout (std140, binding = 0) uniform Transform
{
    vec4 scale_offset;
} u;

void main()
{
    gl_Position = vec4(a0.xy * u.scale_offset.xy + u.scale_offset.zw, a0.z, 1.0);
    o0 = a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10;
}

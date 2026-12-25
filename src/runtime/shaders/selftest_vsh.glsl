#version 460
// GPU bench vertex shader (src/runtime/nvn_bench.c). Same interface as
// the vertex layout the bench draws with: position, colour and texture
// coordinate at locations 0..2, a scale and offset in uniform buffer 0.

layout (location = 0) in vec4 in_pos;
layout (location = 1) in vec4 in_colour;
layout (location = 2) in vec4 in_tex;

layout (location = 0) out vec4 out_colour;
layout (location = 1) out vec4 out_tex;

layout (std140, binding = 0) uniform Transform
{
    vec4 scale_offset;
} u;

void main()
{
    gl_Position = vec4(in_pos.xy * u.scale_offset.xy + u.scale_offset.zw, in_pos.z, 1.0);
    out_colour = in_colour;
    out_tex = in_tex;
}

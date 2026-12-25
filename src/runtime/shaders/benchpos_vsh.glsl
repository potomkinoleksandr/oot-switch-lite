#version 460
// GPU bench vertex shader (src/runtime/nvn_bench.c): one input, no outputs
// but the position, like a game's shadow map vertex shader.

layout (location = 0) in vec4 in_pos;

layout (std140, binding = 0) uniform Transform
{
    vec4 scale_offset;
} u;

void main()
{
    gl_Position = vec4(in_pos.xy * u.scale_offset.xy + u.scale_offset.zw, in_pos.z, 1.0);
}

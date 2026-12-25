#version 460
#extension GL_NV_viewport_array2 : require
// GPU bench vertex shader (src/runtime/nvn_bench.c): benchpos_vsh.glsl that
// also sends each triangle to 4 viewports itself (NV_viewport_array2's
// gl_ViewportMask in a vertex shader), with no geometry shader.

layout (location = 0) in vec4 in_pos;

layout (std140, binding = 0) uniform Transform
{
    vec4 scale_offset;
} u;

void main()
{
    gl_ViewportMask[0] = 15;
    gl_Position = vec4(in_pos.xy * u.scale_offset.xy + u.scale_offset.zw, in_pos.z, 1.0);
}

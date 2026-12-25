// Replacement for the game's FSR 1 RCAS sharpening pass c94b184594ceb593
// (shader_swap in patches/40-upscaling.ini): a plain copy. Compute, 64
// threads, 4 output pixels each. Same bindings and pixel layout as the
// original; data[4].x == 1 squares the output, as the original does.
#version 450 core
#extension GL_ARB_gpu_shader_int64 : enable
#extension GL_ARB_shader_ballot : enable
#extension GL_ARB_shader_group_vote : enable
#extension GL_EXT_shader_image_load_formatted : enable
#extension GL_EXT_texture_shadow_lod : enable
#extension GL_ARB_compute_shader : enable
#extension GL_NV_viewport_array2 : enable
#pragma optionNV(fastmath off)

const int undef = 0;

layout (binding = 0, std140) uniform _support_buffer
{
    uint alpha_test;
    uint is_bgra[8];
    precise vec4 viewport_inverse;
    precise vec4 viewport_size;
    int frag_scale_count;
    precise float render_scale[73];
    ivec4 tfe_offset;
    int tfe_vertex_count;
} support_buffer;

layout (binding = 1, std140) uniform _cp_c3
{
    precise vec4 data[4096];
} cp_c3;

layout (binding = 0) uniform sampler2D cp_t_tcb_8;
layout (binding = 0, rgba8) uniform image2D cp_i_tcb_48_rgba8;
layout (local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
void main()
{
    uint lx = gl_LocalInvocationID.x;
    ivec2 ip = ivec2(int(gl_WorkGroupID.x) * 16, int(gl_WorkGroupID.y) * 16) +
               ivec2(int(bitfieldExtract(lx >> 1u, 0, 3)),
                     int((lx & 1u) | (bitfieldExtract(lx >> 3u, 0, 3) & ~1u)));
    // The original's four pixels, written in its order.
    vec3 c0 = texelFetch(cp_t_tcb_8, ip, 0).xyz;
    vec3 c1 = texelFetch(cp_t_tcb_8, ip + ivec2(8, 0), 0).xyz;
    vec3 c2 = texelFetch(cp_t_tcb_8, ip + ivec2(8, 8), 0).xyz;
    vec3 c3 = texelFetch(cp_t_tcb_8, ip + ivec2(0, 8), 0).xyz;
    if (floatBitsToInt(cp_c3.data[4].x) == 1) {
        c0 *= c0;
        c1 *= c1;
        c2 *= c2;
        c3 *= c3;
    }
    imageStore(cp_i_tcb_48_rgba8, ip, vec4(c0, 1.0));
    imageStore(cp_i_tcb_48_rgba8, ip + ivec2(8, 0), vec4(c1, 1.0));
    imageStore(cp_i_tcb_48_rgba8, ip + ivec2(8, 8), vec4(c2, 1.0));
    imageStore(cp_i_tcb_48_rgba8, ip + ivec2(0, 8), vec4(c3, 1.0));
}

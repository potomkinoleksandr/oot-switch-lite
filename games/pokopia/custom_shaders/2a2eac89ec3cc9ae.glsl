// Replacement for the game's ambient occlusion pass 45afc24df093ab72
// (shader_swap in patches/75-ambient-occlusion.ini, ao:off): no occlusion.
// The original writes clamp(1 - occlusion, 0, 1) to all four outputs of a
// one-channel target; the depth-aware blur after it (85446a6753300fc8)
// divides a weighted sum by the sum of the same weights, so a constant 1
// stays 1. Same bindings as the original; none of them is read.
#version 450 core
#extension GL_ARB_gpu_shader_int64 : enable
#extension GL_ARB_shader_ballot : enable
#extension GL_ARB_shader_group_vote : enable
#extension GL_EXT_shader_image_load_formatted : enable
#extension GL_EXT_texture_shadow_lod : enable
#extension GL_ARB_fragment_shader_interlock : enable
#extension GL_NV_viewport_array2 : enable
#pragma optionNV(fastmath off)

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

layout (binding = 1, std140) uniform _fp_c3
{
    precise vec4 data[4096];
} fp_c3;

layout (binding = 0) uniform sampler2D fp_t_tcb_8;
layout (binding = 1) uniform sampler2D fp_t_tcb_A;
layout (binding = 2) uniform sampler2D fp_t_tcb_C;
layout (location = 0) in vec4 in_attr0;

layout (location = 0) out vec4 out_attr0;

void main()
{
    out_attr0 = vec4(1.0);
}

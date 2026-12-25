// Replacement for the game's FSR 1 EASU pass 97770f7d096c3f6e (shader_swap in
// patches/40-upscaling.ini): a plain bilinear stretch. Compute, 64 threads,
// 4 output pixels each. Same bindings, constants and pixel layout as the
// original: cp_c3.data[0] = con0 (input/output scale, offset), data[1] = con1
// (1/texture size), data[4].x == 1 squares the output, as the original does.
// Taps stay inside the input viewport (con0.xy * output size).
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
vec3 stretch(ivec2 ip, vec4 con0, vec2 rcp, vec2 last)
{
    // Input position with texel centres at whole numbers.
    vec2 pp = clamp(vec2(ip) * con0.xy + con0.zw, vec2(0.0), last);
    vec2 fp = floor(pp);
    vec2 f = pp - fp;
    vec2 uv = (fp + 1.0) * rcp; // the corner shared by texels fp and fp + 1
    vec4 r = textureGather(cp_t_tcb_8, uv, 0);
    vec4 g = textureGather(cp_t_tcb_8, uv, 1);
    vec4 b = textureGather(cp_t_tcb_8, uv, 2);
    // Gather order: x (0,1), y (1,1), z (1,0), w (0,0).
    vec3 top = mix(vec3(r.w, g.w, b.w), vec3(r.z, g.z, b.z), f.x);
    vec3 bottom = mix(vec3(r.x, g.x, b.x), vec3(r.y, g.y, b.y), f.x);
    return mix(top, bottom, f.y);
}

void main()
{
    uint lx = gl_LocalInvocationID.x;
    ivec2 ip = ivec2(int(gl_WorkGroupID.x) << 4, int(gl_WorkGroupID.y) << 4) +
               ivec2(int(bitfieldExtract(lx >> 1u, 0, 3)),
                     int((lx & 1u) | (bitfieldExtract(lx >> 3u, 0, 3) & ~1u)));
    vec4 con0 = cp_c3.data[0];
    vec2 rcp = cp_c3.data[1].xy;
    vec2 last = max(con0.xy * vec2(gl_NumWorkGroups.xy * 16u) - 1.0, vec2(0.0));
    // The original's four pixels, written in its order.
    vec3 c0 = stretch(ip, con0, rcp, last);
    vec3 c1 = stretch(ip + ivec2(8, 0), con0, rcp, last);
    vec3 c2 = stretch(ip + ivec2(8, 8), con0, rcp, last);
    vec3 c3 = stretch(ip + ivec2(0, 8), con0, rcp, last);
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

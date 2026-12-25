// Replacement for the game's exposure histogram 2118ab534fac88c6 (shader_swap
// in patches/76-exposure-histogram.ini): the same counts, fewer atomics.
// A group of 8x8 threads covers a 16x16 tile of the scene, 4 pixels a
// thread, and counts each pixel's luminance bin (64 bins, log2 scale from
// data[2].xy, only pixels inside data[2].zw and brighter than 0) in shared
// memory, then adds the 64 counts to the frame's histogram in storage
// buffer 0. The original adds 1 per pixel to shared memory; the pixels of a
// tile fall in a few bins, so most of those adds hit the same word at once
// and wait for each other. Here each warp adds once per bin it found: the
// first pending lane's bin, the number of lanes with that bin. The sums are
// integers, so the histogram is the same. Same bindings, pixel layout,
// luminance weights and bin arithmetic as the original; a bin's global add
// is left out when its count is 0, as the translator does for the original.
#version 450 core
#extension GL_ARB_gpu_shader_int64 : enable
#extension GL_ARB_shader_ballot : enable
#extension GL_ARB_shader_group_vote : enable
#extension GL_EXT_shader_image_load_formatted : enable
#extension GL_EXT_texture_shadow_lod : enable
#extension GL_ARB_compute_shader : enable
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

layout (binding = 1, std140) uniform _cp_c5
{
    precise vec4 data[4096];
} cp_c5;

layout (binding = 2, std140) uniform _cp_c0
{
    precise vec4 data[4096];
} cp_c0;

layout (binding = 0, std430) buffer _cp_s0
{
    uint data[];
} cp_s0;

layout (binding = 0) uniform sampler2D cp_t_tcb_8;
layout (local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

shared uint shared_memory[64];

// The pixel's bin, or 64 when it is outside the tile's bounds or not
// brighter than 0 (a luminance below the smallest normal float counts as 0).
uint pixel_bin(int x, int y, bool inside)
{
    if (!inside) {
        return 64u;
    }
    precise vec3 c = texelFetch(cp_t_tcb_8, ivec2(x, y), 0).xyz;
    precise float lum = fma(c.z, 0.0713300034, fma(c.x, 0.222014993, c.y * 0.706655025));
    if (!((abs(lum) < 1.17549435E-38 ? 0.0 : lum) > 0.0)) {
        return 64u;
    }
    precise float t = clamp(fma(log2(lum), cp_c5.data[2].x, cp_c5.data[2].y), 0.0, 1.0) * 63.0;
    return uint(max(trunc(t), 0.0));
}

// One shared add per distinct bin of the warp. The loop runs the same
// number of times in every lane (its mask comes from a ballot).
void count_bin(uint bin)
{
    uint lane = gl_SubGroupInvocationARB;
    uint pending = unpackUint2x32(ballotARB(bin < 64u)).x;
    while (pending != 0u) {
        uint first = uint(findLSB(pending));
        uint b = readInvocationARB(bin, first);
        uint same = unpackUint2x32(ballotARB(bin == b)).x;
        if (lane == first) {
            atomicAdd(shared_memory[b], uint(bitCount(same)));
        }
        pending &= ~same;
    }
}

void main()
{
    int t = int(gl_LocalInvocationID.y) * 8 + int(gl_LocalInvocationID.x);
    shared_memory[t] = 0u;
    uint w = uint(max(trunc(cp_c5.data[2].z), 0.0));
    uint h = uint(max(trunc(cp_c5.data[2].w), 0.0));
    int dx = ((t >> 4) & 1) * 4 + ((t >> 2) & 1) * 2 + (t & 1);
    int dy = ((t >> 5) & 1) * 4 + ((t >> 3) & 1) * 2 + ((t >> 1) & 1);
    int x0 = int(gl_WorkGroupID.x) * 16 + dx, x1 = x0 + 8;
    int y0 = int(gl_WorkGroupID.y) * 16 + dy, y1 = y0 + 8;
    bool in_x0 = uint(x0) < w, in_x1 = uint(x1) < w;
    bool in_y0 = uint(y0) < h, in_y1 = uint(y1) < h;
    memoryBarrier();
    barrier();
    count_bin(pixel_bin(x0, y0, in_x0 && in_y0));
    count_bin(pixel_bin(x1, y0, in_x1 && in_y0));
    count_bin(pixel_bin(x0, y1, in_x0 && in_y1));
    count_bin(pixel_bin(x1, y1, in_x1 && in_y1));
    memoryBarrier();
    barrier();
    uint n = shared_memory[t];
    if (n != 0u) {
        atomicAdd(cp_s0.data[t], n);
    }
}

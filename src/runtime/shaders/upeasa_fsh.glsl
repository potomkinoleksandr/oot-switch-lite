#version 460
// FSR 1's first pass, part one (o2n/upscale.h): the edge analysis of EASU
// (AMD FidelityFX FSR 1, MIT, notice in LICENSE-FSR1.txt) for each texel of
// the crop. EASU adds, for each of the four texels nearest an output
// pixel, that texel's direction and edge length weighted by the pixel's
// bilinear weights; both depend only on the texel and its four neighbours.
// So they are made here once per source texel, and the second part reads
// the four of them blended with one bilinear fetch instead of working them
// out again for each output pixel. Output (RGBA16F): x, y the direction, z
// the edge length squared (x and y parts summed), for the crop and a ring
// of one texel around it: EASU clamps each of its twelve texels to the
// crop, so near the edge its four nearest can lie outside, with the
// clamped texels' colours (the ring gives them, as the fetches here clamp
// each texel too).

layout (location = 0) out vec4 out_colour;
layout (binding = 0) uniform sampler2D src;
layout (std140, binding = 0) uniform Up {
    vec4 frag; // output position: x = fc.x + frag.x, y = fc.y * frag.y + frag.z
    vec4 map;  // source texel coordinate = output position * map.xy + map.zw
    vec4 lim;  // texel centres of the crop's edges
    vec4 misc; // xy: 1 / texture size, z: RCAS strength
    ivec4 box; // first and last texel of the crop
};

#ifdef O2N_TM
// The tone-mapped variant (o2n/upscale.h; app/Makefile defines O2N_TM):
// the source is linear light, read through c / (1 + max(r, g, b)).
vec3 tonemap(vec3 c)
{
    c = max(c, vec3(0.0));
    return c / (1.0 + max(max(c.r, c.g), c.b));
}
#endif

float luma2(vec3 c)
{
    return c.b * 0.5 + (c.r * 0.5 + c.g);
}

float lum(ivec2 p)
{
#ifdef O2N_TM
    return luma2(tonemap(texelFetch(src, clamp(p, box.xy, box.zw), 0).rgb));
#else
    return luma2(texelFetch(src, clamp(p, box.xy, box.zw), 0).rgb);
#endif
}

void main()
{
    vec2 o = vec2(gl_FragCoord.x + frag.x, gl_FragCoord.y * frag.y + frag.z);
    ivec2 p = ivec2(floor(o * map.xy + map.zw));
    // c the texel, a above, b left, d right, e below.
    float la = lum(p + ivec2(0, -1)), lb = lum(p + ivec2(-1, 0)), lc = lum(p);
    float ld = lum(p + ivec2(1, 0)), le = lum(p + ivec2(0, 1));
    float dirx = ld - lb;
    float lenx = max(abs(ld - lc), abs(lc - lb));
    lenx = clamp(abs(dirx) / max(lenx, 1.0 / 65536.0), 0.0, 1.0);
    float diry = le - la;
    float leny = max(abs(le - lc), abs(lc - la));
    leny = clamp(abs(diry) / max(leny, 1.0 / 65536.0), 0.0, 1.0);
    out_colour = vec4(dirx, diry, lenx * lenx + leny * leny, 0.0);
}

/* Ordered-dither tables in a shader's own constants. See o2n/dither.h. */

#include "o2n/dither.h"

#include <string.h>

/* The n floats at f, sorted, are base + i * step (within a small margin)
   for one of the known tables, and their order is not sorted (a ramp is
   not a dither table). */
static int is_table(const float *f, uint32_t n)
{
    float v[64];
    memcpy(v, f, n * sizeof(float));
    int ascending = 1;
    for (uint32_t i = 1; i < n; i++) {
        ascending &= v[i] >= v[i - 1];
    }
    if (ascending) {
        return 0;
    }
    for (uint32_t i = 1; i < n; i++) { /* insertion sort: n is 16 or 64 */
        float x = v[i];
        uint32_t j = i;
        for (; j > 0 && v[j - 1] > x; j--) {
            v[j] = v[j - 1];
        }
        v[j] = x;
    }
    const float fn = (float)n;
    const float bases[3][2] = {
        {0.5f / fn, 1.0f / fn},          /* (i + 0.5) / N */
        {0.0f, 1.0f / fn},               /* i / N */
        {1.0f / (fn + 1), 1.0f / (fn + 1)}, /* (i + 1) / (N + 1) */
    };
    for (uint32_t b = 0; b < 3; b++) {
        int ok = 1;
        for (uint32_t i = 0; i < n && ok; i++) {
            float want = bases[b][0] + (float)i * bases[b][1];
            float d = v[i] - want;
            ok = d < 1e-5f && d > -1e-5f;
        }
        if (ok) {
            return 1;
        }
    }
    return 0;
}

uint32_t o2n_dither_flatten(uint8_t *c, uint32_t n, uint32_t *first)
{
    uint32_t found = 0;
    for (uint32_t off = 0; off + 64 <= n;) {
        float f[64];
        uint32_t take = 0;
        if (off + 256 <= n) {
            memcpy(f, c + off, 256);
            if (is_table(f, 64)) {
                take = 64;
            }
        }
        if (!take) {
            memcpy(f, c + off, 64);
            if (is_table(f, 16)) {
                take = 16;
            }
        }
        if (!take) {
            off += 16;
            continue;
        }
        if (!found && first) {
            *first = off;
        }
        found++;
        const float flat = O2N_DITHER_THRESHOLD;
        for (uint32_t i = 0; i < take; i++) {
            memcpy(c + off + i * 4, &flat, 4);
        }
        off += take * 4;
    }
    return found;
}

/* The wind of Zelda's plants (gpu_wind, o2n/config.h). The scene's uniform
   buffer (0x700 bytes, bound by every shader that moves leaves, grass or
   trees) holds at vector 7 the wind's strength, its clock and the lengths of
   two gusts, and at vector 8 their two directions. The shaders make
   from the strength s, with the clock c (0 to 2, then over):
     clamp(s - 0.3) * 0.057 * sin(200 turns a unit of c)   the leaves' flutter
     clamp(min(s, 1 - s) * 2) ...                          the slow sway
   so a strength of at most 0.3 has no flutter and 0 has no wind at all;
   what the player pushes aside moves as before. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define O2N_WIND_SIZE 0x700u   /* the buffer */
#define O2N_WIND_AT 0x70u      /* vector 7 */
#define O2N_WIND_GAME 100u     /* gpu_wind's percentage that changes nothing */
#define O2N_WIND_CLOCK 2.0f    /* where the clock starts over */

/* Whether v (vectors 7 and 8) can be the wind: the strength and the clock in
   their ranges, both directions of length 1. */
static inline bool o2n_wind_is(const float v[8])
{
    for (uint32_t i = 0; i < 8; i++) {
        if (!isfinite(v[i])) {
            return false;
        }
    }
    const float a = v[4] * v[4] + v[5] * v[5], b = v[6] * v[6] + v[7] * v[7];
    return v[0] >= 0.0f && v[0] <= 4.0f && v[1] >= 0.0f && v[1] <= O2N_WIND_CLOCK + 0.01f &&
           fabsf(a - 1.0f) < 0.02f && fabsf(b - 1.0f) < 0.02f;
}

/* The strength to write for the game's s, at most percent / 100. */
static inline float o2n_wind_cap(float s, uint32_t percent)
{
    const float c = (float)percent / 100.0f;
    return percent < O2N_WIND_GAME && s > c ? c : s;
}

/* How fast the clock runs: fed once a frame with its value and the time. */
typedef struct {
    bool on;
    float last;
    uint64_t last_ns;
    double units, seconds;
} O2nWindClock;

static inline void o2n_wind_clock(O2nWindClock *k, float c, uint64_t ns)
{
    if (k->on && ns > k->last_ns) {
        float d = c - k->last;
        if (d < 0.0f) {
            d += O2N_WIND_CLOCK;
        }
        if (d < O2N_WIND_CLOCK / 4 && ns - k->last_ns < 1000000000ull) { /* no jump, no pause */
            k->units += d;
            k->seconds += (double)(ns - k->last_ns) / 1e9;
        }
    }
    k->on = true;
    k->last = c;
    k->last_ns = ns;
}

/* Which maps are copied instead of made, and where the newest one lies
 * (o2n/mapkeep.h, tests/test_map_keep.py). */

#include "o2n/mapkeep.h"

#include <stdio.h>
#include <stdlib.h>

static int g_bad;
#define CHECK(c)                                              \
    do {                                                      \
        if (!(c)) {                                           \
            printf("line %d: %s\n", __LINE__, #c);            \
            g_bad++;                                          \
        }                                                     \
    } while (0)

#define N 32
typedef struct {
    int c[N][N]; /* the world column and row a cell shows (row * 100000 + column) */
    int made;    /* the frame its map was made in */
} Tex;

/* A game that moves its map with the player: each frame reads one texture of
   the pair and writes the other. Returns how many rounds ran. */
static uint32_t play(uint32_t every, uint32_t frames, bool unknown, uint32_t *oldest)
{
    static Tex t[2];
    memset(t, 0, sizeof(t));
    O2nKeep k = {.every = every};
    const O2nKeepTex id[2] = {{7, 70}, {9, 90}};
    int ox = 1000, oy = 1000;
    uint32_t ran = 0;
    *oldest = 0;
    for (uint32_t f = 0; f < frames; f++) {
        const uint32_t rd = f & 1u, wr = rd ^ 1u;
        const int dx = f % 5 == 3 ? 4 : f % 7 == 2 ? -3 : 0, dy = f % 3 == 1 ? -2 : f % 11 == 4 ? 5 : 0;
        ox += dx;
        oy += dy;
        const O2nKeepTex seen = unknown && f % 6 == 5 ? (O2nKeepTex){0, 0} : id[wr];
        const bool skip = o2n_keep_first(&k, id[rd], 1, true, dx, dy, false);
        CHECK(o2n_keep_rest(&k, 1) == skip && !o2n_keep_rest(&k, 0));
        O2nKeepTex from = {0, 0}, to = {0, 0};
        CHECK(o2n_keep_last(&k, seen, 1, &from, &to) == skip);
        if (skip) {
            CHECK(o2n_keep_same(from, id[rd]) && o2n_keep_same(to, id[wr]));
            O2nKeepRect r[3];
            const uint32_t n = o2n_keep_rects(N, dx, dy, r);
            for (uint32_t i = 0; i < n; i++) {
                for (uint32_t y = 0; y < r[i].h; y++) {
                    for (uint32_t x = 0; x < r[i].w; x++) {
                        t[wr].c[r[i].dy + y][r[i].dx + x] = t[rd].c[r[i].sy + y][r[i].sx + x];
                    }
                }
            }
            t[wr].made = t[rd].made;
        } else {
            for (int y = 0; y < N; y++) {
                for (int x = 0; x < N; x++) {
                    t[wr].c[y][x] = (oy + y) * 100000 + ox + x;
                }
            }
            t[wr].made = (int)f;
            ran++;
        }
        /* What the plants read: the middle shows the right place in every
           frame, and the map is never older than the one before it. */
        for (int y = 14; y < 18; y++) {
            for (int x = 14; x < 18; x++) {
                CHECK(t[wr].c[y][x] == (oy + y) * 100000 + ox + x);
            }
        }
        CHECK(t[wr].made >= t[rd].made);
        *oldest = f - (uint32_t)t[wr].made > *oldest ? f - (uint32_t)t[wr].made : *oldest;
    }
    return ran;
}

/* Every cell of the new map is written exactly once, inside both. */
static void rects(void)
{
    for (int dx = -9; dx <= 9; dx++) {
        for (int dy = -9; dy <= 9; dy++) {
            O2nKeepRect r[3];
            int hit[N][N] = {{0}};
            const uint32_t n = o2n_keep_rects(N, dx, dy, r);
            for (uint32_t i = 0; i < n; i++) {
                CHECK(r[i].w && r[i].h && r[i].sx + r[i].w <= N && r[i].sy + r[i].h <= N &&
                      r[i].dx + r[i].w <= N && r[i].dy + r[i].h <= N);
                for (uint32_t y = 0; y < r[i].h; y++) {
                    for (uint32_t x = 0; x < r[i].w; x++) {
                        hit[r[i].dy + y][r[i].dx + x]++;
                    }
                }
            }
            for (int i = 0; i < N * N; i++) {
                CHECK(hit[i / N][i % N] == 1);
            }
        }
    }
}

static uint32_t ripples(O2nRipple *r, uint32_t n)
{
    uint32_t ran = 0;
    CHECK(!o2n_ripple_skip(r, 0xeacb0fb5db476ba8ull, 1));
    for (uint32_t i = 0; i < n; i++) {
        const bool left = o2n_ripple_skip(r, 0xe7798c202c2c1c44ull, 1);
        CHECK(!left || i >= ran); /* only the last ones are left out */
        ran += !left;
    }
    CHECK(!o2n_ripple_skip(r, 0x1dfb379ab782b247ull, 1));
    return ran;
}

int main(void)
{
    uint32_t map, old;
    CHECK(o2n_keep_step(0x1c2548f4c2ad048aull, &map) == O2N_KEEP_FIRST && map == O2N_KEEP_FLOW);
    CHECK(o2n_keep_step(0x04dcc00044aadd02ull, &map) == O2N_KEEP_MID && map == O2N_KEEP_FLOW);
    CHECK(o2n_keep_step(0x69c96afef37c6010ull, &map) == O2N_KEEP_LAST && map == O2N_KEEP_FLOW);
    CHECK(o2n_keep_step(0x6a251c855f56acecull, &map) == O2N_KEEP_FIRST && map == O2N_KEEP_MIST);
    CHECK(o2n_keep_step(0xa5aec04a23b2a7f7ull, &map) == O2N_KEEP_LAST && map == O2N_KEEP_MIST);
    CHECK(o2n_keep_step(0xeacb0fb5db476ba8ull, &map) == O2N_KEEP_NONE);

    CHECK(play(1, 100, false, &old) == 100 && old == 0);
    CHECK(play(0, 100, false, &old) == 100 && old == 0);
    /* The pair is known after two rounds. */
    CHECK(play(2, 101, false, &old) == 51 && old == 1);
    CHECK(play(4, 101, false, &old) == 26 && old == 3);
    /* A texture the registry does not know in some frames. */
    play(4, 100, true, &old);
    CHECK(old <= 3);
    rects();

    /* The two maps are not made in the same frame, once both are known. */
    for (uint32_t every = 2; every <= 4; every += 2) {
        O2nKeep a = {.every = every}, b = {.every = every};
        const O2nKeepTex id[2] = {{1, 1}, {2, 2}};
        O2nKeepTex x, y;
        uint32_t both = 0, ra = 0, rb = 0;
        for (uint32_t f = 0; f < 80; f++) {
            const bool sa = o2n_keep_first(&a, id[f & 1], 1, true, 0, 0, false);
            o2n_keep_last(&a, id[~f & 1], 1, &x, &y);
            const bool sb = o2n_keep_first(&b, id[f & 1], 1, true, 0, 0, !sa);
            o2n_keep_last(&b, id[~f & 1], 1, &x, &y);
            both += f > 8 && !sa && !sb;
            ra += !sa;
            rb += !sb;
        }
        CHECK(!both && ra <= 80 / every + 2 && rb <= 80 / every + 2 && rb >= 80 / every - 2);
    }

    /* Another texture than the newest, or one made anew: the round runs. */
    O2nKeep k = {.every = 4};
    O2nKeepTex f, t;
    const O2nKeepTex a = {1, 1}, b = {2, 2}, b2 = {2, 3};
    CHECK(!o2n_keep_first(&k, a, 1, true, 0, 0, false) && !o2n_keep_last(&k, b, 1, &f, &t));
    CHECK(!o2n_keep_first(&k, b, 1, true, 0, 0, false) && !o2n_keep_last(&k, a, 1, &f, &t));
    CHECK(o2n_keep_first(&k, a, 1, true, 0, 0, false) && o2n_keep_last(&k, b, 1, &f, &t));
    CHECK(!o2n_keep_first(&k, b2, 1, true, 0, 0, false) && !o2n_keep_last(&k, a, 1, &f, &t));
    CHECK(!o2n_keep_first(&k, a, 1, false, 0, 0, false) && !o2n_keep_last(&k, b, 1, &f, &t));
    CHECK(o2n_keep_first(&k, b, 1, true, 0, 0, false));
    o2n_keep_last(&k, a, 1, &f, &t);
    o2n_keep_lost(&k);
    CHECK(!o2n_keep_first(&k, a, 1, true, 0, 0, false));

    /* The constants. */
    uint32_t w[O2N_KEEP_WORDS] = {O2N_KEEP_CELLS};
    int32_t dx = 9, dy = 9;
    CHECK(o2n_keep_move(w, &dx, &dy) && dx == 0 && dy == 0);
    float m[2] = {-32.0f, 32.0f};
    memcpy(&w[20], m, sizeof(m));
    CHECK(o2n_keep_move(w, &dx, &dy) && dx == -32 && dy == 32);
    static const float k_bad[] = {0.5f, 129.0f, -129.0f, INFINITY, NAN};
    for (uint32_t i = 0; i < 5; i++) {
        m[1] = k_bad[i];
        memcpy(&w[20], m, sizeof(m));
        CHECK(!o2n_keep_move(w, &dx, &dy));
    }
    m[1] = 0;
    memcpy(&w[20], m, sizeof(m));
    w[0] = 256;
    CHECK(!o2n_keep_move(w, &dx, &dy));

    /* Ripples: an even number left out, whatever the count's parity. */
    for (uint32_t limit = 0; limit <= 7; limit++) {
        O2nRipple r = {.limit = limit};
        CHECK(ripples(&r, 11) == 11); /* the count is not known yet */
        static const uint32_t k_n[] = {11, 17, 3, 1, 25, 11};
        for (uint32_t i = 0; i < 6; i++) {
            const uint32_t ran = ripples(&r, k_n[i]);
            const uint32_t most = limit ? limit | 1u : k_n[i];
            CHECK(ran == (k_n[i] < most ? k_n[i] : most) && ((k_n[i] - ran) & 1u) == 0);
        }
        CHECK(r.uneven == 0);
        ripples(&r, 10);
        CHECK(((10 - ripples(&r, 10)) & 1u) == 0);
    }
    if (!g_bad) {
        printf("map keep passed\n");
    }
    return g_bad != 0;
}

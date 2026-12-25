/*
 * Zelda's compute maps that need not be made anew in every frame (nvn_dk.c,
 * gpu_flow_keep, gpu_mist_keep, gpu_ripple_steps). Portable: tested on the host
 * (tests/map_keep.c).
 *
 * The air's velocity (five dispatches) and the low mist over the ground (two)
 * are maps of 512x512 cells around the player, each in a pair of textures that
 * take turns: a frame reads the one the frame before wrote and writes the
 * other. The plants read both (the velocity, and in its fourth channel the
 * mist's height). gpu_flow_half left dispatches out and nothing else, so the
 * texture whose turn it was kept an older map and the plants jumped between the
 * two. Here a frame that is left out gets a copy of the newest map in the
 * texture whose turn it is, moved by the whole cells the map's origin moved in
 * that frame, as the shaders do: every frame finds the newest map.
 *
 * The ripples on water (256x256 cells) are made by a first dispatch, a number of
 * equal steps that grows with the time a frame takes, and a last one. The steps
 * write a pair of textures in turns. A limit leaves out the last steps, always
 * an even number of them, so the result lies in the texture the last
 * dispatch reads.
 */
#ifndef O2N_MAPKEEP_H
#define O2N_MAPKEEP_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define O2N_KEEP_CELLS 512u
#define O2N_KEEP_MOVE_MAX 128 /* cells an origin may move with a copy */
#define O2N_KEEP_WORDS 24u    /* of the maps' constants, for o2n_keep_move */

enum { O2N_KEEP_FLOW = 0, O2N_KEEP_MIST = 1, O2N_KEEP_MAPS = 2 };

/* What a dispatch is to a map. */
enum { O2N_KEEP_NONE = 0, O2N_KEEP_FIRST, O2N_KEEP_MID, O2N_KEEP_LAST };
static inline uint32_t o2n_keep_step(uint64_t key, uint32_t *map)
{
    *map = O2N_KEEP_FLOW;
    switch (key) {
    case 0x1c2548f4c2ad048aull: return O2N_KEEP_FIRST; /* carried along, pushed */
    case 0x04942f42cae10d0full:                        /* divergence */
    case 0xf4a0f6e622caa08dull:                        /* pressure, along x */
    case 0x04dcc00044aadd02ull: return O2N_KEEP_MID;   /* and along y */
    case 0x69c96afef37c6010ull: return O2N_KEEP_LAST;  /* velocity without it */
    default: break;
    }
    *map = O2N_KEEP_MIST;
    return key == 0x6a251c855f56acecull   ? O2N_KEEP_FIRST /* carried along */
           : key == 0xa5aec04a23b2a7f7ull ? O2N_KEEP_LAST  /* shaped */
                                          : O2N_KEEP_NONE;
}

/* A texture: its slot and that texture's number (NvnTexHost gen); slot 0 none. */
typedef struct {
    uint32_t slot, gen;
} O2nKeepTex;

static inline bool o2n_keep_same(O2nKeepTex a, O2nKeepTex b)
{
    return a.slot && a.slot == b.slot && a.gen == b.gen;
}

typedef struct {
    uint32_t every;       /* a map is made in one frame of this many; 0, 1: all */
    uint32_t since;       /* rounds left out since one ran */
    uint32_t queue;
    O2nKeepTex newest;    /* the texture with the newest map */
    O2nKeepTex other;     /* the pair's other one */
    bool open;            /* between a round's first dispatch and its last */
    bool skip;            /* this round is left out */
    int32_t dx, dy;       /* the cells its origin moved */
    uint64_t rounds, left, moved, unsure; /* since the last summary */
} O2nKeep;

/* The cells the map's origin moves in this frame (vector 5's x and y: the new
   map at p is the old one at p + move). False: not the maps' constants, a part
   of a cell, or too far: the round runs. */
static inline bool o2n_keep_move(const uint32_t w[O2N_KEEP_WORDS], int32_t *dx, int32_t *dy)
{
    float f[2];
    if (w[0] != O2N_KEEP_CELLS) {
        return false;
    }
    memcpy(f, &w[20], sizeof(f));
    for (uint32_t i = 0; i < 2; i++) {
        if (!(fabsf(f[i]) <= (float)O2N_KEEP_MOVE_MAX) || truncf(f[i]) != f[i]) {
            return false;
        }
    }
    *dx = (int32_t)f[0];
    *dy = (int32_t)f[1];
    return true;
}

/* A round's first dispatch, which reads `src` (slot 0: not known): whether
   the round is left out. move_ok: o2n_keep_move's answer; busy: the other
   map is made in this frame, so this one waits a frame to spread the cost. */
static inline bool o2n_keep_first(O2nKeep *k, O2nKeepTex src, uint32_t queue, bool move_ok,
                                  int32_t dx, int32_t dy, bool busy)
{
    const uint32_t every = k->every > 1u ? k->every : 1u;
    k->rounds++;
    k->open = true;
    k->queue = queue;
    const bool sure = move_ok && k->other.slot && o2n_keep_same(src, k->newest);
    k->unsure += every > 1u && !sure;
    k->skip = every > 1u && sure &&
              (k->since + 1u < every || (busy && k->since + 1u < 2u * every));
    k->since = k->skip ? k->since + 1u : 0;
    k->left += k->skip;
    k->dx = dx;
    k->dy = dy;
    k->moved += k->skip && (dx || dy);
    return k->skip;
}

/* The round's other dispatches: whether this one is left out. */
static inline bool o2n_keep_rest(const O2nKeep *k, uint32_t queue)
{
    return k->open && k->skip && queue == k->queue;
}

/* Its last one, which writes `dst` (slot 0: not known). In a round left out,
   returns true with the copy to make: from *from into *to. In one that runs,
   notes the pair. */
static inline bool o2n_keep_last(O2nKeep *k, O2nKeepTex dst, uint32_t queue, O2nKeepTex *from,
                                 O2nKeepTex *to)
{
    const bool skip = o2n_keep_rest(k, queue);
    k->open = false;
    if (!skip) {
        if (dst.slot && !o2n_keep_same(dst, k->newest)) {
            k->other = k->newest;
        }
        if (!dst.slot) {
            k->other = dst; /* the next round runs */
        }
        k->newest = dst;
        return false;
    }
    *from = k->newest;
    *to = dst.slot && !o2n_keep_same(dst, k->newest) ? dst : k->other;
    k->other = *from;
    k->newest = *to;
    return true;
}

/* The copy could not be made: the next round runs. */
static inline void o2n_keep_lost(O2nKeep *k)
{
    k->newest = k->other = (O2nKeepTex){0, 0};
}

/* The rectangles of a copy that moves a map by dx, dy cells (|dx|, |dy| <
   cells): new(p) = old(p + move). The cells that come in at the edge, for
   which there is no old one, take the old ones at their own place until the
   map is made again. At most 3; returns how many. */
typedef struct {
    uint32_t sx, sy, dx, dy, w, h;
} O2nKeepRect;
static inline uint32_t o2n_keep_rects(uint32_t cells, int32_t dx, int32_t dy, O2nKeepRect r[3])
{
    const uint32_t ax = (uint32_t)(dx < 0 ? -dx : dx), ay = (uint32_t)(dy < 0 ? -dy : dy);
    const uint32_t w = cells - ax, h = cells - ay;
    uint32_t n = 0;
    r[n++] = (O2nKeepRect){dx > 0 ? ax : 0, dy > 0 ? ay : 0, dx < 0 ? ax : 0, dy < 0 ? ay : 0, w, h};
    if (ax) { /* the full height */
        const uint32_t x = dx > 0 ? w : 0;
        r[n++] = (O2nKeepRect){x, 0, x, 0, ax, cells};
    }
    if (ay) { /* the rest of the width */
        const uint32_t x = dx < 0 ? ax : 0, y = dy > 0 ? h : 0;
        r[n++] = (O2nKeepRect){x, y, x, y, w, ay};
    }
    return n;
}

typedef struct {
    uint32_t limit; /* steps a frame, 0: the game's */
    uint32_t n;     /* steps seen since the first dispatch */
    uint32_t last;  /* and in the frame before, 0: not known */
    uint32_t ran;
    uint32_t queue;
    bool open;
    uint64_t rounds, steps, left, uneven; /* since the last summary */
} O2nRipple;

/* Whether the dispatch of shader key on that queue is left out. */
static inline bool o2n_ripple_skip(O2nRipple *r, uint64_t key, uint32_t queue)
{
    if (key == 0xeacb0fb5db476ba8ull) {
        r->open = true;
        r->queue = queue;
        r->n = r->ran = 0;
        return false;
    }
    if (key == 0x1dfb379ab782b247ull) {
        if (r->open && queue == r->queue) {
            r->rounds++;
            r->uneven += ((r->n - r->ran) & 1u) != 0;
            r->last = r->n;
        }
        r->open = false;
        return false;
    }
    if (key != 0xe7798c202c2c1c44ull || !r->open || queue != r->queue) {
        return false;
    }
    r->n++;
    r->steps++;
    /* As many as leave an even number out, if this frame has as many as the
       last one, or two, four... more or fewer. */
    const uint32_t limit = r->limit + ((r->last ^ r->limit) & 1u);
    if (!r->limit || !r->last || r->n <= limit) {
        r->ran++;
        return false;
    }
    r->left++;
    return true;
}

#endif

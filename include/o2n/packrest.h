/*
 * When the supervisor's packing and its reclaim passes rest (memory_pack_rest
 * in game.ini; src/runtime/reclaim.c rest_tick).
 *
 * On a console with 4 GB Zelda plays with 130 to 230 MiB free, always under
 * RECLAIM_BELOW and memory_pack_steady, so packing never stopped: in calm play
 * 40 to 84% of the chunks it packed came back within 30 s, each with the game
 * paused, while no more than 0 to 29 MiB of the working set were missing at
 * any time. With memory_pack_rest nothing is packed and no pass runs while
 * that much is free, until less is. A map that found no memory, the minute
 * after one, and a scene that loads (the free memory falls fast) end the rest
 * at once. Portable: tested on the host.
 */
#ifndef O2N_PACKREST_H
#define O2N_PACKREST_H

#include <stdbool.h>
#include <stdint.h>

/* A rest starts only with this much more free than it ends at, so it does not
   start and end with every chunk. */
#define O2N_PACK_REST_MARGIN (32ull << 20)

/* Whether to rest now. was: it rested at the last tick; left: free memory;
   rest: memory_pack_rest in bytes, 0 never; busy: a map failed lately, or the
   free memory falls fast. */
static inline bool o2n_pack_rests(bool was, uint64_t left, uint64_t rest, bool busy)
{
    if (!rest || busy) {
        return false;
    }
    return left >= (was ? rest : rest + O2N_PACK_REST_MARGIN);
}

#endif

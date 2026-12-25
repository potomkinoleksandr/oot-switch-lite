#pragma once

/*
 * NVN entry points that only read or write the game's own objects: the
 * state objects (blend, colour, channel mask, depth-stencil, multisample,
 * polygon, vertex attribute and vertex stream state) and the getters of
 * builders and objects (src/common/nvn_state.c).
 *
 * Portable: a host program can look them up by name and call them, as the game
 * does through nvnDeviceGetProcAddress. src/runtime/nvn.c searches this
 * table after its own.
 */

#include <stddef.h>

typedef struct {
    const char *name;
    void *fn;
} O2nNvnEntry;

extern const O2nNvnEntry o2n_nvn_state_entries[];
extern const size_t o2n_nvn_state_count;

/* The entry point for name, or NULL. */
void *o2n_nvn_state_lookup(const char *name);

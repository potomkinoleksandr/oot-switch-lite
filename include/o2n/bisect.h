#ifndef O2N_BISECT_H
#define O2N_BISECT_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Shader bisect (game.ini gpu_bisect, a diagnostic): draws whose shaders are
 * in a list are left out in phases that follow each other in time, so one
 * screen recording shows which listed shader draws a glitch. Phase 0 leaves
 * nothing out. For each bit b of a shader's index in the list, phase 1 + 2b
 * leaves out the shaders whose index has bit b set and phase 2 + 2b those
 * whose index has it clear. A glitch that one listed shader draws is gone in
 * exactly one phase of each pair; the phases it is gone in spell its index.
 */

#define O2N_BISECT_MAX 256u

/* Phases of one cycle for n listed shaders (1 + 2 * the index bits). */
uint32_t o2n_bisect_phases(uint32_t n);

/* Whether phase leaves out the shader at index. */
bool o2n_bisect_skips(uint32_t phase, uint32_t index);

/* Adds the 16-digit hexadecimal keys of s (separated by spaces or commas) to
   keys[*n..max). False for a word that is not a key or past max; keys before
   it are kept. */
bool o2n_bisect_add_keys(const char *s, uint64_t *keys, uint32_t *n, uint32_t max);

#endif

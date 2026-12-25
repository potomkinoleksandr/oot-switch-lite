/* Ordered-dither tables in a shader's own constants (gpu_ordered_dither).
 *
 * A screen-door fade discards a pixel when a threshold picked by the
 * pixel's position in a 4x4 or 8x8 tile reaches the object's opacity. The
 * thresholds are a table in the shader's constants: the 16 (or 64) values
 * (i + 0.5) / N, i / N or (i + 1) / (N + 1) in a scattered order. At a high
 * resolution, or with a temporal filter, the pattern reads as transparency;
 * at a low one without that filter, every surviving pixel is a dot that
 * moves as the opacity changes. Setting every threshold of such a table to
 * just under one half turns the fade into a switch at half opacity.
 *
 * Portable: it builds on the PC as is.
 */
#pragma once

#include <stdint.h>

/* The value every threshold of a flattened table gets: just under one half,
   so that two crossfading objects (opacities a and 1 - a) both stay at
   exactly one half. */
#define O2N_DITHER_THRESHOLD 0.499f

/* Flattens each ordered-dither table found at a 16-byte boundary of the
   n bytes at c (a shader's constants); returns how many it flattened and
   the byte offset of the first in *first (when any). */
uint32_t o2n_dither_flatten(uint8_t *c, uint32_t n, uint32_t *first);

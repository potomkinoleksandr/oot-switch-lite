#pragma once

/*
 * Text on a 32-bit pixel buffer, for the runtime's on-screen status.
 *
 * The font is a 16x16 one-bit font laid out like libnx's console font: per
 * glyph 16 rows of one uint16_t each, bit 15 the leftmost column.
 */

#include <stddef.h>
#include <stdint.h>

#define O2N_GLYPH_W 16u
#define O2N_GLYPH_H 16u

typedef struct {
    const uint16_t *glyphs; /* count * O2N_GLYPH_H rows */
    uint32_t first;         /* character code of glyphs[0] */
    uint32_t count;
} O2nFont;

/* Fills the part of the rectangle that lies inside width x height. stride is
   in pixels. */
void o2n_fill_rect(uint32_t *px, uint32_t stride, uint32_t width, uint32_t height, uint32_t x,
                   uint32_t y, uint32_t w, uint32_t h, uint32_t colour);

/* Draws one line of text at (x, y): fg on bg in every character cell, cut at
   the buffer's right and bottom edges. Bytes the font has no glyph for (and
   control characters) are drawn as '?'. Returns the number of cells drawn. */
uint32_t o2n_draw_text(uint32_t *px, uint32_t stride, uint32_t width, uint32_t height,
                       uint32_t x, uint32_t y, const char *s, const O2nFont *font, uint32_t fg,
                       uint32_t bg);

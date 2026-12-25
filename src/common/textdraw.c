#include "o2n/textdraw.h"

void o2n_fill_rect(uint32_t *px, uint32_t stride, uint32_t width, uint32_t height, uint32_t x,
                   uint32_t y, uint32_t w, uint32_t h, uint32_t colour)
{
    if (x >= width || y >= height) {
        return;
    }
    uint32_t x1 = w > width - x ? width : x + w;
    uint32_t y1 = h > height - y ? height : y + h;
    for (uint32_t yy = y; yy < y1; yy++) {
        uint32_t *row = px + (size_t)yy * stride;
        for (uint32_t xx = x; xx < x1; xx++) {
            row[xx] = colour;
        }
    }
}

static const uint16_t *glyph(const O2nFont *font, unsigned char c)
{
    if (c < 0x20 || c == 0x7f || c < font->first || c - font->first >= font->count) {
        c = '?';
        if (c < font->first || c - font->first >= font->count) {
            return NULL;
        }
    }
    return font->glyphs + (size_t)(c - font->first) * O2N_GLYPH_H;
}

uint32_t o2n_draw_text(uint32_t *px, uint32_t stride, uint32_t width, uint32_t height,
                       uint32_t x, uint32_t y, const char *s, const O2nFont *font, uint32_t fg,
                       uint32_t bg)
{
    uint32_t cells = 0;
    if (y >= height) {
        return 0;
    }
    uint32_t rows = height - y < O2N_GLYPH_H ? height - y : O2N_GLYPH_H;
    for (; *s && x < width; s++, x += O2N_GLYPH_W, cells++) {
        const uint16_t *g = glyph(font, (unsigned char)*s);
        uint32_t cols = width - x < O2N_GLYPH_W ? width - x : O2N_GLYPH_W;
        for (uint32_t r = 0; r < rows; r++) {
            uint32_t bits = g ? g[r] : 0;
            uint32_t *row = px + (size_t)(y + r) * stride + x;
            for (uint32_t c = 0; c < cols; c++) {
                row[c] = (bits & (0x8000u >> c)) ? fg : bg;
            }
        }
    }
    return cells;
}

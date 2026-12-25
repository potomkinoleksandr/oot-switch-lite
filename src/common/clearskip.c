/* Repeated clears: see o2n/clearskip.h. */
#include "o2n/clearskip.h"

#include <string.h>

void o2n_cs_reset(O2nClearSkip *s)
{
    s->armed = false;
}

void o2n_cs_bind(O2nClearSkip *s, const void *targets, uint32_t size)
{
    if (s->armed &&
        (size != s->targets_size || memcmp(targets, s->targets, size) != 0)) {
        s->armed = false;
    }
}

bool o2n_cs_clear(O2nClearSkip *s, const void *targets, uint32_t targets_size,
                  const void *values, uint32_t values_size, bool have_scissor, uint32_t x,
                  uint32_t y, uint32_t w, uint32_t h)
{
    uint64_t x0 = x, y0 = y, x1 = (uint64_t)x + w, y1 = (uint64_t)y + h;
    if (s->armed && have_scissor && targets_size == s->targets_size &&
        values_size == s->values_size && memcmp(targets, s->targets, targets_size) == 0 &&
        memcmp(values, s->values, values_size) == 0 && x0 >= s->x0 && y0 >= s->y0 &&
        x1 <= s->x1 && y1 <= s->y1) {
        return true;
    }
    s->armed = false;
    if (!have_scissor || targets_size > O2N_CS_TARGETS_MAX || values_size > O2N_CS_VALUES_MAX) {
        return false;
    }
    memcpy(s->targets, targets, targets_size);
    memcpy(s->values, values, values_size);
    s->targets_size = targets_size;
    s->values_size = values_size;
    s->x0 = x0;
    s->y0 = y0;
    s->x1 = x1;
    s->y1 = y1;
    s->armed = true;
    return false;
}

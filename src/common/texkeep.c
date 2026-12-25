/* Finalized textures kept for commands recorded before (o2n/texkeep.h). */

#include "o2n/texkeep.h"

uint32_t o2n_tex_keep_add(O2nTexKeep *k, uint32_t slot)
{
    uint32_t *e = &k->slot[k->n % O2N_TEX_KEEP];
    uint32_t out = *e;
    *e = slot;
    k->n++;
    return out;
}

uint32_t o2n_tex_keep_drop(O2nTexKeep *k, bool (*drop)(uint32_t slot, void *arg), void *arg)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < O2N_TEX_KEEP; i++) {
        if (k->slot[i] && drop(k->slot[i], arg)) {
            k->slot[i] = 0;
            n++;
        }
    }
    return n;
}

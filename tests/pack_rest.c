/* memory_pack_rest's rule (o2n/packrest.h), and a made-up walk through a forest. */
#include <stdio.h>
#include <stdlib.h>

#include "o2n/packrest.h"

#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #c); \
            exit(1);                                                     \
        }                                                                \
    } while (0)
#define M (1ull << 20)

int main(void)
{
    const uint64_t R = 128 * M;
    CHECK(!o2n_pack_rests(false, 1024 * M, 0, false)); /* off */
    CHECK(!o2n_pack_rests(true, 1024 * M, 0, false));  /* switched off while it rested */
    CHECK(!o2n_pack_rests(false, 159 * M, R, false));
    CHECK(o2n_pack_rests(false, 160 * M, R, false));
    CHECK(o2n_pack_rests(true, 128 * M, R, false));
    CHECK(!o2n_pack_rests(true, 128 * M - 1, R, false));
    CHECK(!o2n_pack_rests(true, 1024 * M, R, true)); /* a scene loads, or a map failed */
    /* The free memory falls 3 MiB a tick at rest and rises 1 while packing: it
       never goes far below the limit, and it does not switch every tick. */
    uint64_t left = 180 * M, low = left;
    bool r = false;
    uint32_t flips = 0;
    for (uint32_t i = 0; i < 10000; i++) {
        const bool n = o2n_pack_rests(r, left, R, false);
        flips += n != r;
        r = n;
        left = r ? left - 3 * M : left + M;
        low = left < low ? left : low;
    }
    CHECK(low >= R - 3 * M);
    CHECK(flips < 10000 / 20);
    printf("pack rest passed\n");
    return 0;
}

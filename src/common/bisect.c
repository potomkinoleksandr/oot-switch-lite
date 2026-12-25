#include "o2n/bisect.h"

static uint32_t index_bits(uint32_t n)
{
    uint32_t bits = 1;
    while (bits < 31 && (1u << bits) < n) {
        bits++;
    }
    return bits;
}

uint32_t o2n_bisect_phases(uint32_t n)
{
    return 1 + 2 * index_bits(n);
}

bool o2n_bisect_skips(uint32_t phase, uint32_t index)
{
    if (phase == 0) {
        return false;
    }
    uint32_t b = (phase - 1) / 2;
    if (b >= 32) {
        return false;
    }
    bool set = (index >> b) & 1u;
    return (phase - 1) % 2 == 0 ? set : !set;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

bool o2n_bisect_add_keys(const char *s, uint64_t *keys, uint32_t *n, uint32_t max)
{
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == ',') {
            s++;
        }
        if (!*s) {
            return true;
        }
        uint64_t k = 0;
        uint32_t digits = 0;
        for (; *s && *s != ' ' && *s != '\t' && *s != ','; s++, digits++) {
            int d = hex_digit(*s);
            if (d < 0 || digits >= 16) {
                return false;
            }
            k = k << 4 | (uint64_t)d;
        }
        if (digits != 16 || *n >= max) {
            return false;
        }
        keys[(*n)++] = k;
    }
}

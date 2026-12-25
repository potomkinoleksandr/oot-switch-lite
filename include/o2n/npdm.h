#pragma once

/* NPDM (META + ACI0 + ACID) parsing for Switch 1 and Switch 2 layouts. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t flags;           /* META +0x0C */
    bool is_64bit;
    uint8_t address_space;   /* 0 32-bit, 1 36-bit, 2 32-bit no alias, 3 39-bit */
    uint8_t main_priority;   /* META +0x0E */
    uint8_t main_core;       /* META +0x0F */
    uint32_t meta_unknown10; /* META +0x10: reserved on Switch 1, unknown meaning on Switch 2 */
    uint32_t system_resource;/* META +0x14 */
    uint32_t version;        /* META +0x18 */
    uint32_t main_stack_size;/* META +0x1C */
    char name[17];
    uint64_t program_id;     /* ACI0 +0x10 */
    uint32_t acid_sig_area;  /* 0x200 (Switch 1) or 0x300 (Switch 2) */
    bool switch2;

    /* From the ACI0 kernel capabilities. */
    bool has_thread_info;
    uint8_t lowest_priority, highest_priority, min_core, max_core;
    uint8_t syscalls[0xC0 / 8]; /* bitmap of permitted SVC numbers */
    uint32_t kernel_version;    /* raw capability bits, 0 if absent */
} O2nNpdm;

int o2n_npdm_parse(const uint8_t *data, size_t len, O2nNpdm *out, char *err, size_t errsz);

static inline bool o2n_npdm_has_svc(const O2nNpdm *n, unsigned svc)
{
    return svc < 0xC0 && (n->syscalls[svc / 8] >> (svc % 8)) & 1;
}

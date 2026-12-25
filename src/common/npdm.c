#include "o2n/npdm.h"

#include "o2n/util.h"

static int fail(char *err, size_t errsz, const char *msg)
{
    if (err && errsz) {
        o2n_strlcpy(err, msg, errsz);
    }
    return -1;
}

static void parse_kac(const uint8_t *p, size_t len, O2nNpdm *out)
{
    for (size_t off = 0; off + 4 <= len; off += 4) {
        uint32_t v = o2n_rd32(p + off);
        unsigned ones = 0;
        while (ones < 32 && ((v >> ones) & 1)) {
            ones++;
        }
        switch (ones) {
        case 3: /* ThreadInfo */
            out->has_thread_info = true;
            out->lowest_priority = (v >> 4) & 0x3F;
            out->highest_priority = (v >> 10) & 0x3F;
            out->min_core = (v >> 16) & 0xFF;
            out->max_core = (v >> 24) & 0xFF;
            break;
        case 4: { /* EnableSystemCalls */
            unsigned index = (v >> 29) & 7;
            for (unsigned bit = 0; bit < 24; bit++) {
                if ((v >> (5 + bit)) & 1) {
                    unsigned svc = index * 24 + bit;
                    if (svc < 0xC0) {
                        out->syscalls[svc / 8] |= (uint8_t)(1u << (svc % 8));
                    }
                }
            }
            break;
        }
        case 14: /* KernelVersion */
            out->kernel_version = v >> 15;
            break;
        default:
            break;
        }
    }
}

int o2n_npdm_parse(const uint8_t *d, size_t len, O2nNpdm *out, char *err, size_t errsz)
{
    o2n_memset(out, 0, sizeof(*out));
    if (len < 0x80 || o2n_memcmp(d, "META", 4) != 0) {
        return fail(err, errsz, "NPDM: no META header");
    }
    out->flags = d[0x0C];
    out->is_64bit = out->flags & 1;
    out->address_space = (out->flags >> 1) & 7;
    out->main_priority = d[0x0E];
    out->main_core = d[0x0F];
    out->meta_unknown10 = o2n_rd32(d + 0x10);
    out->system_resource = o2n_rd32(d + 0x14);
    out->version = o2n_rd32(d + 0x18);
    out->main_stack_size = o2n_rd32(d + 0x1C);
    o2n_memcpy(out->name, d + 0x20, 16);
    out->name[16] = 0;

    uint32_t aci_off = o2n_rd32(d + 0x70), aci_size = o2n_rd32(d + 0x74);
    uint32_t acid_off = o2n_rd32(d + 0x78), acid_size = o2n_rd32(d + 0x7C);
    if ((uint64_t)aci_off + aci_size > len || aci_size < 0x40) {
        return fail(err, errsz, "NPDM: ACI0 out of bounds");
    }
    const uint8_t *aci = d + aci_off;
    if (o2n_memcmp(aci, "ACI0", 4) != 0) {
        return fail(err, errsz, "NPDM: bad ACI0 magic");
    }
    out->program_id = o2n_rd64(aci + 0x10);
    uint32_t kac_off = o2n_rd32(aci + 0x30), kac_size = o2n_rd32(aci + 0x34);
    if ((uint64_t)kac_off + kac_size <= aci_size) {
        parse_kac(aci + kac_off, kac_size, out);
    }

    if ((uint64_t)acid_off + acid_size <= len) {
        const uint8_t *acid = d + acid_off;
        if (acid_size >= 0x204 && o2n_memcmp(acid + 0x200, "ACID", 4) == 0) {
            out->acid_sig_area = 0x200;
        } else if (acid_size >= 0x304 && o2n_memcmp(acid + 0x300, "ACID", 4) == 0) {
            out->acid_sig_area = 0x300;
            out->switch2 = true;
        }
    }
    if (!out->acid_sig_area) {
        return fail(err, errsz, "NPDM: ACID magic not found at 0x200 or 0x300");
    }
    return 0;
}

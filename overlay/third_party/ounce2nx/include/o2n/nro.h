#pragma once

/*
 * Modules a game loads at run time with nn::ro: NRO images, registered by
 * the SHA-256 hashes in NRR files. The runtime answers the game's ldr:ro
 * session itself (src/runtime/ro.c), because each image must be rewritten for the Cortex-A57
 * before it becomes code. This file is the portable part: the formats, the
 * registries and the order of one load or unload. Every SVC goes through
 * O2nRoOps, so it can run on a fake address space.
 *
 * Like the system's ldr:ro, a load aliases the game's own buffers: the image
 * (rewritten in place) and the bss buffer become the module's memory, with
 * svcMapProcessCodeMemory, and come back on unload. The runtime adds the
 * patch area right below the image (the rewriter's stubs and hook veneers).
 * The SDK does the rest itself, as on hardware: zeroing bss, relocation,
 * binding and the module's init.
 *
 * Profile patches (o2n/patch.h) name such a module "nro<n>": the n-th
 * distinct module (build ID) the game loads, the same name whenever it is
 * loaded again. Its game_log hooks and probes (o2n/gamelog.h) go in after
 * the rewrite and the hooks, then its patches, before the module is mapped,
 * as at boot.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "o2n/hook.h"
#include "o2n/nso.h"
#include "o2n/patch.h"
#include "o2n/rewrite.h"

/* ldr:ro's results (module 22), with the names Atmosphere's ro uses. The
   game's SDK only checks for success (nxnative's reading of its LoadModule). */
#define O2N_RO_RC(d) (((uint32_t)(d) << 9) | 22u)
#define O2N_RO_RC_OUT_OF_ADDRESS_SPACE O2N_RO_RC(2)
#define O2N_RO_RC_ALREADY_LOADED O2N_RO_RC(3)
#define O2N_RO_RC_INVALID_NRO O2N_RO_RC(4)
#define O2N_RO_RC_INVALID_NRR O2N_RO_RC(6)
#define O2N_RO_RC_TOO_MANY_NRO O2N_RO_RC(7)
#define O2N_RO_RC_TOO_MANY_NRR O2N_RO_RC(8)
#define O2N_RO_RC_INTERNAL O2N_RO_RC(1023)
#define O2N_RO_RC_INVALID_ADDRESS O2N_RO_RC(1025)
#define O2N_RO_RC_INVALID_SIZE O2N_RO_RC(1026)
#define O2N_RO_RC_NOT_LOADED O2N_RO_RC(1028)
#define O2N_RO_RC_NOT_REGISTERED O2N_RO_RC(1029)

#define O2N_RO_MAX_NRR 64
#define O2N_RO_MAX_NRO 64
/* Distinct modules named "nro<n>"; a module past them is named "nro?". */
#define O2N_RO_MAX_IDS 32
#define O2N_RO_PAGE 0x1000ull
/* Reach of a B instruction: every text word must reach every stub. */
#define O2N_RO_BRANCH_REACH (128ull << 20)
/* Map attempts per range: a reclaim pass may give back zero pages between
   the commit and the map (o2n_gate_hold closes that only for later passes). */
#define O2N_RO_MAP_TRIES 4

/* An NRO image as it lies in memory: the header's segments (offsets in the
   image), bss, build ID, and the dynamic symbol tables from MOD0 (offsets
   into the ro segment, as in an NSO header; 0 when absent). */
typedef struct {
    O2nNsoHeader hdr;
    uint64_t image_size; /* the header's size, page-aligned: text + ro + data */
} O2nNro;

/* Checks an image of nro_size bytes at img for loading with a bss buffer of
   bss_size bytes, as ldr:ro does: magic, size, contiguous page-aligned
   segments, a bss buffer large enough. Returns 0, or -1 with err set. */
int o2n_nro_parse(const uint8_t *img, uint64_t nro_size, uint64_t bss_size, O2nNro *out,
                  char *err, size_t errsz);

/* Finds the hash table of an NRR (Switch 1 layout: offset at 0x340, count at
   0x344; Switch 2, byte 5 = 1: at 0x4c0 and 0x4c4). Returns 0, or -1. */
int o2n_nrr_parse(const uint8_t *nrr, uint64_t size, uint32_t *table, uint32_t *count, char *err,
                  size_t errsz);

/* Platform calls of a load. ctx is passed back to each. */
typedef struct {
    void *ctx;
    /* Lazy memory: map every unmapped page of the range now (the kernel
       answers unmapped memory in an SVC argument with an error). 0 or the
       map's result. */
    uint32_t (*commit)(void *ctx, uint64_t addr, uint64_t size);
    /* Keeps memory reclaims away from two ranges (sizes 0: let go). */
    void (*hold)(void *ctx, uint64_t a, uint64_t a_size, uint64_t b, uint64_t b_size);
    /* True if the range is mapped as plain read-write memory (the state
       svcMapProcessCodeMemory takes) throughout. */
    bool (*plain)(void *ctx, uint64_t addr, uint64_t size);
    bool (*readable)(void *ctx, uint64_t addr, uint64_t size);
    void (*sha256)(void *ctx, const void *data, uint64_t size, uint8_t out[32]);
    /* Page-aligned, zeroed memory for a patch area; NULL if none. */
    void *(*alloc)(void *ctx, uint64_t size);
    void (*release)(void *ctx, void *p);
    /* find runs between lock(true) and lock(false), with the maps. */
    void (*lock)(void *ctx, bool on);
    uint64_t (*find)(void *ctx, uint64_t size); /* free code address space, or 0 */
    uint32_t (*map)(void *ctx, uint64_t dst, uint64_t src, uint64_t size);
    uint32_t (*unmap)(void *ctx, uint64_t dst, uint64_t src, uint64_t size);
    uint32_t (*protect)(void *ctx, uint64_t addr, uint64_t size, uint32_t perm); /* 1 r, 3 rw, 5 rx */
    /* Optional (NULL: not called): a module the game registered, as the game
       handed it over, before anything changes it; build_id is its header's,
       name "nro<n>". The runtime keeps it for the PC shader extractor. */
    void (*save)(void *ctx, const void *img, uint64_t size, const uint8_t build_id[32],
                 const char *name);
} O2nRoOps;

typedef struct {
    uint64_t addr, size; /* size 0: free */
} O2nRoNrr;

typedef struct {
    uint64_t base;  /* the module's address (MapManualLoadModuleMemory's answer); 0: free */
    uint64_t start; /* its patch area: from here, patch_size bytes (the rest up to base is free) */
    uint64_t nro_src, nro_size, bss_src, bss_size;
    void *patch_mem;
    uint64_t patch_size;
    uint64_t text_size, ro_size;
    uint8_t build_id[32];
    char name[12]; /* "nro<n>": the n-th distinct module loaded, "nro?" past O2N_RO_MAX_IDS */
} O2nRoModule;

typedef struct {
    O2nRoNrr nrr[O2N_RO_MAX_NRR];
    O2nRoModule mod[O2N_RO_MAX_NRO];
    /* Build IDs in the order the game first loaded them: ids[n] is "nro<n>". */
    uint8_t ids[O2N_RO_MAX_IDS][32];
    uint32_t nids;
    O2nRewriteOptions opt;
    /* SDK functions the runtime replaces: hooked in a module that defines
       them, as at boot. */
    const O2nHookDef *hooks;
    uint32_t hook_count;
    /* Profile patches of these modules (module "nro<n>"), checked against
       the code as rewritten and hooked, all of a module's or none. Branch
       words are encoded from the module's own address, other loaded
       modules', and text() for the boot modules and the cave. */
    const O2nPatch *patches;
    uint32_t patch_count;
    O2nPatchTextFn text;
    void *text_ctx;
    /* game.ini game_log and probe entries: those of a module are installed
       at its load with their index in these lists (the probe entry takes
       it), first word checked as a patch's old word. */
    const O2nPatch *game_log, *probe;
    uint32_t game_log_count, probe_count;
    uint64_t game_log_target, probe_target;
} O2nRo;

/* What one load did, for the log. */
typedef struct {
    O2nRewriteStats st;
    uint64_t patch_used; /* words */
    int hooks;           /* hooks installed in the module */
    int patches;         /* profile patches applied to it */
    int entries;         /* game_log hooks and probes installed in it */
    uint32_t map_retries;
    int slot; /* index into O2nRo.mod, or -1 */
} O2nRoLoadInfo;

/* RegisterModuleInfo: remembers an NRR the game keeps in its memory until it
   unregisters it. Returns 0 or an ldr:ro result (err says why). */
uint32_t o2n_ro_register(O2nRo *ro, const O2nRoOps *ops, uint64_t addr, uint64_t size, char *err,
                         size_t errsz);
uint32_t o2n_ro_unregister(O2nRo *ro, uint64_t addr);

/* MapManualLoadModuleMemory: checks the image against the registered NRRs,
   rewrites it in place, hooks it, maps patch area + image + bss and sets
   their permissions. *out is the module's address. On failure nothing stays
   mapped (the image may be rewritten already: err says so). */
uint32_t o2n_ro_map(O2nRo *ro, const O2nRoOps *ops, uint64_t nro_addr, uint64_t nro_size,
                    uint64_t bss_addr, uint64_t bss_size, uint64_t *out, O2nRoLoadInfo *info,
                    char *err, size_t errsz);

/* UnmapManualLoadModuleMemory: base is the module's address. */
uint32_t o2n_ro_unmap(O2nRo *ro, const O2nRoOps *ops, uint64_t base, int *slot, char *err,
                      size_t errsz);

/* src/runtime/ro.c, at boot after o2n_ipc_reset: serve the game's ldr:ro
   with the rewrite options of the boot modules. */
void o2n_ro_setup(const O2nRewriteOptions *opt);
/* Boot, after o2n_ro_setup: the profile patches of modules loaded at run
   time (they stay the caller's), and how to find the boot modules' and the
   cave's addresses for their branch words. */
void o2n_ro_set_patches(const O2nPatch *patches, uint32_t count, O2nPatchTextFn text, void *ctx);
/* Boot, after o2n_ro_setup: the game_log and probe lists (the caller's; all
   of them, boot installs those of boot modules itself). */
void o2n_ro_set_entries(const O2nPatch *game_log, uint32_t game_log_count, const O2nPatch *probe,
                        uint32_t probe_count);

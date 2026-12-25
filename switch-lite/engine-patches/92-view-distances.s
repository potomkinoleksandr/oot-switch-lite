// Foliage distance and fog detail at the point where a frame reads them, so that a scene's own values
// (Kokiri Forest's foliage file) are scaled too. Places: Longshot's foliage.lodDistances,
// foliage.undergrowthDistances and volumeFog.resScale (build e0f3ccfa), read again in this main.
//! base = 0x230
//! patch = @foliage:near main+0x5692fc 0x529ae148 b:{t75} Trees and leaves: 75% of the distance
//! patch = @foliage:half main+0x5692fc 0x529ae148 b:{t50} Trees and leaves: half the distance
//! patch = @foliage:quarter main+0x5692fc 0x529ae148 b:{t25} Trees and leaves: a quarter of the distance
//! patch = @foliage:near main+0x568c04 0xbd404e60 b:{u75} Undergrowth: 75% of the distance
//! patch = @foliage:half main+0x568c04 0xbd404e60 b:{u50} Undergrowth: half the distance
//! patch = @foliage:quarter main+0x568c04 0xbd404e60 b:{u25} Undergrowth: a quarter of the distance
//! patch = @foggrid:low main+0x472068 0xbd517260 b:{fog} Fog: 75% of the cells each way
    .text
    .p2align 4
t75:
    fmov    s1, #0.75              // s1 is written next by the game (fmov s1, w8)
    b       t
t50:
    fmov    s1, #0.5
    b       t
t25:
    fmov    s1, #0.25
t:
    fmul    s8, s8, s1
    fmul    s9, s9, s1
    fmul    s11, s11, s1
    fmul    s12, s12, s1
    fmul    s13, s13, s1
    fmul    s0, s0, s1
    mov     w8, #0xd70a            // the replaced instruction
    b       main_569300
u75:
    str     q16, [sp, #-16]!
    fmov    s16, #0.75
    b       u
u50:
    str     q16, [sp, #-16]!
    fmov    s16, #0.5
    b       u
u25:
    str     q16, [sp, #-16]!
    fmov    s16, #0.25
u:
    ldr     s0, [x19, #0x4c]       // the replaced instruction
    fmul    s8, s8, s16
    fmul    s0, s0, s16
    ldr     q16, [sp], #16
    b       main_568c08
fog:                               // after the test for a changed scale, before the constants are written
    stp     q16, q17, [sp, #-32]!
    mov     w9, #0x1168            // x9 is written next by the game
    add     x9, x19, x9
    fmov    v17.2s, #0.75
    ldr     d16, [x9]
    fmul    v16.2s, v16.2s, v17.2s
    str     d16, [x9]
    ldr     s0, [x9, #8]           // the replaced instruction, +0x1170
    fmul    s0, s0, s17
    str     s0, [x9, #8]
    ldp     q16, q17, [sp], #32
    b       main_47206c

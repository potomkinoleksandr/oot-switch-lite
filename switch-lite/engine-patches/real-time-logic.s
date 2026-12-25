// Ocarina of Time: real-time choices of the 30 FPS logic row. Source of
// patches/92-real-time-logic.ini: run scripts/o2n_cave.py on this file after a change.
//
// The game steps its logic by 60 / <nominal fps> a displayed frame, in two places:
// main+0x6e6cc4 (s8 = s1 / s0, the step; s1 is 60, or 30 with bit 0 of the module's +0x24f) and
// main+0x3b4eaf8 (s0 = s1 / s0, the held-input timing). The nominal rate stays 60, so below 60
// fps the game runs slow. Here the rate is the one frames really take: the time between two
// passes of the first place, smoothed over about four frames, as a whole number of fps
// (Longshot found that the step follows any whole rate and that a step of up to 4 plays).
// Slower than the choice's lowest rate, the game slows down again.
//
// The cave is read-only. The two values kept between frames are in bytes 4 to 7 of two
// __cxa_guard variables of main (+0x4e919b0, +0x4e919c8): the SDK's guard code (sdk+0x84c268,
// +0x84c2f0, +0x84c360) uses bytes 0 and 1 only, and no other code of main names them.
//   main+0x4e919b4  the counter's low 32 bits at the last pass
//   main+0x4e919cc  the smoothed frame time in seconds (float), 0 before the first pass
// They are reached from main addresses the game has in registers there: x22 = main+0x4e91920
// at the first place, x8 = main+0x4d41fc8 at the second. Free there: x16, x17, s3 to s7 (a call
// comes shortly before both); the flags are set again before they are read.
//! base = 0x160
//! option = logic:real15 off 30 FPS logic: Real time, down to 15 fps
//! option = logic:real10 off 30 FPS logic: Real time, down to 10 fps
//! note = logic:real15 Untested: normal speed at 15 to 60 fps, slower below
//! note = logic:real10 Untested: normal speed at 10 to 60 fps; big steps, physics may slip
//! patch = @logic:real15 main+0x6e6cc4 0x1e201828 b:{step_15} Logic step follows the frame time
//! patch = @logic:real10 main+0x6e6cc4 0x1e201828 b:{step_10} Logic step follows the frame time
//! patch = @logic:real15 main+0x3b4eaf8 0x1e201820 b:{input_15} Held-input timing likewise
//! patch = @logic:real10 main+0x3b4eaf8 0x1e201820 b:{input_10} Held-input timing likewise
    .text
    .p2align 4
step_15:
    fmov    s5, #15.0
    b       step
step_10:
    fmov    s5, #10.0
step:
    mrs     x16, cntpct_el0
    ldr     w17, [x22, #0x94]
    str     w16, [x22, #0x94]
    sub     w17, w16, w17           // right across a wrap of the low 32 bits
    mrs     x16, cntfrq_el0
    ucvtf   s3, w17
    ucvtf   s4, x16
    fdiv    s3, s3, s4              // this frame's time in seconds
    fmov    s4, #0.125
    fminnm  s3, s3, s4              // a load or a stop counts as 1/8 s
    ldr     s6, [x22, #0xac]
    fcmp    s6, #0.0
    b.gt    1f
    movz    w17, #0x3d08, lsl #16   // the first pass, no last time yet: 1/30 s
    movk    w17, #0x8889
    fmov    s6, w17
    fmov    s3, s6
1:
    fsub    s3, s3, s6
    fmov    s4, #0.25
    fmadd   s6, s3, s4, s6
    str     s6, [x22, #0xac]
    fmov    s4, #1.0
    fdiv    s4, s4, s6
    frinta  s4, s4                  // whole fps
    fmaxnm  s4, s4, s5
    movz    w17, #0x4270, lsl #16   // 60.0
    fmov    s5, w17
    fminnm  s4, s4, s5
    fdiv    s8, s1, s4              // the replaced instruction, with the real rate
    b       main_6e6cc8
input_15:
    fmov    s5, #15.0
    b       input
input_10:
    fmov    s5, #10.0
input:
    add     x16, x8, #0x14f, lsl #12
    ldr     s6, [x16, #0xa04]
    fcmp    s6, #0.0
    b.le    2f                      // before the first pass: the game's own rate
    fmov    s4, #1.0
    fdiv    s4, s4, s6
    frinta  s4, s4
    fmaxnm  s4, s4, s5
    movz    w17, #0x4270, lsl #16   // 60.0
    fmov    s5, w17
    fminnm  s0, s4, s5
2:
    fdiv    s0, s1, s0              // the replaced instruction
    b       main_3b4eafc

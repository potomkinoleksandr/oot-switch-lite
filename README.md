# Ocarina of Time (Switch 2) on a Switch Lite

Changes to [Ounce2NX](https://github.com/arthur-moebios/Ounce2NX) that make the Switch 2 version of
Zelda: Ocarina of Time playable on a modded Switch Lite, from your own dump. It is an experiment, not a finished port.

**No game files are included**: no dump, converted data, shader packs, movies or keys. The
only pictures are screenshots that show how it runs, the faults and the fixes. You need your own copy
of the game (update `131072`, build ID `e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348`).

## Performance

One Switch Lite, 3D at 512x288, menus at 1280x720. All pictures here are from one 39-minute run on battery (GPU at
614 MHz), played through the Great Deku Tree and on to Hyrule Castle Town, where it crashed. The number in the top left corner is
the frame rate at that moment.

| Area | Average | Range | GPU work per frame | What limits it |
|---|---|---|---|---|
| [Kokiri Forest](#kokiri-forest) | 22 fps | 14 to 28 | 40 ms | GPU |
| [Great Deku Tree](#great-deku-tree) | 32 fps | 27 to 39 | 29 ms | GPU |
| [Great Deku Tree, Gohma](#great-deku-tree) | 26 fps | 24 to 27 | 37 ms | GPU |
| [Hyrule Field](#hyrule-field) | 9 fps | 3 to 20 | 52 ms | Memory first, then the GPU |
| [Hyrule Castle Town](#hyrule-castle-town) | not playable | 2.5 to 4.9 in the pictures taken there | 75 ms | Memory, then it crashes |

*From the runtime's log, which reports the average of up to 600 frames at a time; "Range" is the lowest and highest report.
Single moments go lower and higher, as the pictures show. Loading screens and a pause with the console asleep are left out.*

### Kokiri Forest

| Village: 21.7 fps | Cutscene: 19.0 fps |
|---|---|
| ![Link and a Kokiri in the village](docs/switch-lite/perf-kokiri-village.jpg) | ![Mido and Saria in a cutscene](docs/switch-lite/perf-kokiri-scene.jpg) |

Plants and fog keep the GPU busy for almost the whole frame. On a charger, where the GPU runs at 768 MHz, an
earlier run in the forest gave 25 to 29 fps, 27 on average.

### Great Deku Tree

| 29.5 fps | 33.0 fps |
|---|---|
| ![A wooden bridge inside the tree](docs/switch-lite/perf-deku-bridge.jpg) | ![A Skulltula fight](docs/switch-lite/perf-deku-skulltula.jpg) |
| **34.2 fps** | **Gohma, close up: 16.9 fps** |
| ![A torch room](docs/switch-lite/perf-deku-torches.jpg) | ![The fight with Gohma](docs/switch-lite/perf-deku-gohma.jpg) |

The best area so far. Closed rooms with few plants stay around 30 fps on battery, from start to end. The boss is
heavier, mostly when it fills the screen.

### Hyrule Field

| Leaving the forest: 20.1 fps | Running through grass: 15.0 fps |
|---|---|
| ![The path into Hyrule Field](docs/switch-lite/perf-field-exit.jpg) | ![Link running through grass](docs/switch-lite/perf-field-grass.jpg) |
| **Cutscene: 4.5 fps** | **During a freeze: 0.6 fps** |
| ![Link in the opening cutscene](docs/switch-lite/perf-field-scene.jpg) | ![The picture standing still](docs/switch-lite/perf-field-freeze.jpg) |

Two problems at once:

- **The GPU** needs 52 ms a frame, so even with nothing else in the way this would be about 19 fps.
- **Memory is full** (3,285 of 3,285 MB), so the game keeps waiting for room. The longest freeze took 14.3 seconds. In that
  one frame the log counts 17,703 waits for memory and 566 reads from the SD card.

### Hyrule Castle Town

| At the drawbridge: 8.5 fps | Through the gate: 3.9 fps |
|---|---|
| ![The drawbridge](docs/switch-lite/perf-town-drawbridge.jpg) | ![Link looking into the town](docs/switch-lite/perf-town-gate.jpg) |
| **The opening scene: 4.9 fps** | **Seconds later** |
| ![The Hyrule Castle Town title](docs/switch-lite/perf-town-title.jpg) | ![The software was closed because an error occurred](docs/switch-lite/perf-town-crash.jpg) |

The town loads and its opening scene starts, then the game closes. The cause is in
[Crash in Hyrule Castle Town](#10-crash-in-hyrule-castle-town).

## What is changed

- **Settings change while you play**, from an overlay menu (`overlay/`) or by saving `settings.ini`.
- **Sharp menus:** menus are drawn at 1280x720 while the 3D stays small.
- **Less work for the GPU:** the mist and air maps are made less often and copied in between, the water ripples take
  fewer steps, there is a cheaper upscaler ("Light (soft)"), and foliage distance and fog detail can go lower.
- **Faster shaders:** the build tools pick the cheapest form of each shader (from the `perf/mesh-emul` branch).
- **Movies at 30 fps** instead of 60, so they keep up with their music.
- **Fixes:** white doors, ivy and ropes; flashing leaves; plants jumping between two positions.
- **Normal speed at a low frame rate:** the game's logic follows the real frame time, down to 15 or 10 fps.
- **Memory cleanup rests in play** (`memory_pack_rest`): meant for steadier frames. **Not tried on a console yet.**
- **The game's SD card reads go first** (`memory_pack_card_first`, after commit `1b454fc` by arthur-moebios): the
  runtime's own writes wait for them. **Not tried on a console yet.**

The next section shows each problem, how it was found and what fixed it.

## Problems, proof and fixes

Everything here was seen on one Switch Lite, all but the crash in Kokiri Forest. The pictures are its own screenshots or frames of a phone
video of its screen. "Log" is the runtime's `last.log`.

| Problem | Cause | State |
|---|---|---|
| [White doors, ropes and ivy](#1-white-doors-ropes-and-ivy) | A skip list named one shader too many | Fixed |
| [Dark rectangles](#2-dark-rectangles) | Lighting read before the GPU had finished it | Fixed |
| [Leaves flashing black and green](#3-leaves-flashing-black-and-green) | One random light probe per leaf | Fixed |
| [Plants jumping between two positions](#4-plants-jumping-between-two-positions) | One of two copies of the air map went stale | Fixed |
| [Spikes in the ground, pink textures](#5-spikes-in-the-ground-and-pink-textures) | Too little texture memory | Avoided by a setting |
| [Blurry menus](#6-blurry-menus) | Menus shared the low 3D resolution | Fixed |
| [Slow motion, late cutscenes](#7-slow-motion-and-late-cutscenes) | Fixed game step, 60 fps movies | Fixed down to 15 or 10 fps |
| [Low frame rate](#8-low-frame-rate) | The GPU is the limit | Better, not a stable 30 |
| [Freezes to 4-6 fps](#9-freezes-to-4-6-fps) | Memory is full | **Not fixed** |
| [Crash in Hyrule Castle Town](#10-crash-in-hyrule-castle-town) | A buffer got no graphics memory | **Not fixed** |

### 1. White doors, ropes and ivy

| Before | After, same places |
|---|---|
| ![White door and ivy stems](docs/switch-lite/doors-before.jpg) | ![The door and ivy drawn normally](docs/switch-lite/doors-after.jpg) |
| ![White ropes on a wooden gate](docs/switch-lite/ropes-before.jpg) | ![The ropes drawn normally](docs/switch-lite/ropes-after.jpg) |

**Proof.** The game draws these objects twice: first their depth, then their colour. In a captured frame the doorway,
fence and floor were all there, but the door's colour was never drawn, so the bright sky showed through. The option
"Plants: Off" skips a list of plant shaders, and one of them, `3439aaa071d868ae`, also colours ordinary objects.

**Fix.** That one shader is off the skip list (`gpu_skip` in `game.ini`). All three faults went away together.

**What did not work.** Loosening the depth test. It let hidden parts through and broke the drawing order:

![The same place with the depth test loosened](docs/switch-lite/doors-wrong-test.jpg)

### 2. Dark rectangles

| Frame 1 | Frame 2, up to a second later | Frame 3 |
|---|---|---|
| ![Dark rectangles near Link](docs/switch-lite/rectangles-1.jpg) | ![Rectangles in other places](docs/switch-lite/rectangles-2.jpg) | ![No rectangles](docs/switch-lite/rectangles-none.jpg) |

**Proof.** The camera stands still, yet the rectangles change from frame to frame. Their edges lie on a 16x16 pixel grid,
and inside them sunlit things lose their light. That points to light lists for screen tiles being read too early.

**Fix.** `gpu_barrier_l2 = on` and `gpu_l2_wait = lists`, which already existed in Ounce2NX, make the GPU finish that work
first. The rectangles were not seen again. Cost: about 0.9 ms a frame at 768 MHz, measured by switching the fix on and
off while standing still. There is no "after" picture of exactly this spot.

### 3. Leaves flashing black and green

| Lit | A moment later |
|---|---|
| ![A leaf in light](docs/switch-lite/leaf-lit.jpg) | ![The same leaf almost black](docs/switch-lite/leaf-dark.jpg) |

*Frames of a phone video, brightened. The leaf above the middle one goes dark, but its outline stays.*

**Proof.** The leaf is still drawn, only its light changes. To save time, plant shaders read one of eight light probes,
picked from the exact bits of the plant's position. Tree leaves move a little in every frame, so they kept getting
another probe: in a simulation, in about 70% of frames.

**Fix.** Always taking the strongest probe was not enough (the pictures above are from after that try): a leaf between a
bright and a dark probe still flipped. `tools/shaders/o2n_probe.py` now blends the probes that matter, about three per
leaf, and fades each one in and out.

**What did not work.** Turning the wind off. A menu row for it exists, but the wind was not the cause.

### 4. Plants jumping between two positions

| The screen, from a 240 fps phone video | What differs between odd and even game frames |
|---|---|
| ![Clover, leaves and rocks](docs/switch-lite/plants-video.jpg) | ![Only the plants light up](docs/switch-lite/plants-difference.jpg) |

**Proof.** The right picture is white where odd and even frames differ. The clover and leaves light up. Rocks, Link and
the map hardly do. So plants alternate between two states, which wind would not do.

**Cause.** `gpu_flow_half = quarter` updated the map of moving air in one frame of four. The game keeps two copies of that
map and swaps them every frame, so one copy was never updated, and the plants' positions are read from it.

**Fix.** `gpu_flow_half = off`. To win the time back, the map is still made less often, but the result is now copied into
the other copy as well (`include/o2n/mapkeep.h`, menu row "Plant air map").

### 5. Spikes in the ground and pink textures

| Texture memory 512 | Texture memory 768, same place |
|---|---|
| ![Pointed shapes right of the lantern house](docs/switch-lite/spikes-512.jpg) | ![Flat ground](docs/switch-lite/spikes-768.jpg) |

**Proof.** With 512, textures also turned pink for a moment, and the log shows the game making them again and again:

| Texture memory | Textures made | Data | Most in use |
|---|---|---|---|
| 512 | 32,465 | 3,483 MiB | 526 MiB |
| 768 | 4,753 | 570 MiB | 768 MiB |

The ground is flat here with 768, with 1024 and in the PC version. That 512 causes the spikes is the likely explanation,
not a proven one: an early run with 768 had spikes in other places.

**Fix.** Keep Texture memory at 768. Going down to 512 freed only about 34 MiB.

### 6. Blurry menus

![Equipment menu at 1280x720](docs/switch-lite/menu-720p.jpg)

**Proof.** Status Monitor shows the menu at 1280x720, while the 3D runs at 512x288. Menus were 960x540 before, and no
picture of that was kept.

**Fix.** The row "Menu resolution" sets the menu size, and two patches scale the 3D back so that it stays small. The first try
missed that: the 3D grew to 683x384 and the game fell to 15-20 fps.

### 7. Slow motion and late cutscenes

**Proof.** The game moves its logic forward by a fixed step per frame. The speeds below come from running the patch's code
with simulated frame times:

| Frame rate | "30 FPS logic: On" | Real time, down to 15 fps | Real time, down to 10 fps |
|---|---|---|---|
| 20 fps | 67% speed | 100% | 100% |
| 12 fps | 40% | 80% | 100% |
| 10 fps | 33% | 67% | 100% |

**Fix.** `switch-lite/engine-patches/real-time-logic.s` takes the step from the real frame time. The opening movies were
60 fps videos that fell behind their music. All 26 are now encoded at 30 fps.

### 8. Low frame rate

| First session: 10.8 fps, 614 MHz, 720x405 | Later, on the charger: 28.5 fps, 768 MHz, 512x288 |
|---|---|
| ![Status Monitor showing 10.8 fps](docs/switch-lite/speed-first.jpg) | ![Status Monitor showing 28.5 fps](docs/switch-lite/speed-now.jpg) |

*Different places, clocks and resolutions, so this shows how it plays, not what one change is worth.*

**Proof that the GPU is the limit.** Its load is 92 to 97% in most screenshots of normal play, and only its clock changes here:

| Battery: 18.1 fps, 614 MHz | Charger: 24.5 fps, 768 MHz |
|---|---|
| ![Bridge on battery](docs/switch-lite/bridge-battery.jpg) | ![Bridge on the charger](docs/switch-lite/bridge-charger.jpg) |

**Fixes and what they gave:**

| Change | Measured |
|---|---|
| Faster shader forms (`shaders.fix.pack`) | Same view, 768 MHz: 21.0 to 23.3 fps |
| Upscaler "Light (soft)" for FSR 1 | 3.6 ms down to about 1.1 ms a frame at 614 MHz |
| Water ripples | 11 steps down to 3 |
| Foliage distance Half, fog detail Lower | GPU 36.1 ms a frame, 24-28 fps |
| Foliage distance Quarter, object detail Lowest | GPU 33.3 ms a frame, 25-29 fps |

The last two rows are walks on different routes. No change was seen in houses or trees.

### 9. Freezes to 4-6 fps

| Just before: 31.0 fps, GPU load 95% | A moment later: 5.7 fps, GPU load 0.6% |
|---|---|
| ![Normal speed](docs/switch-lite/stall-before.jpg) | ![The GPU idles](docs/switch-lite/stall-during.jpg) |

**Proof.** The GPU has nothing to do, so this is not graphics. The game's memory is full: 3,283 of 3,285 MB. In this run
the log counts 5,951 waits for memory and 3,060 reads of packed memory from the SD card, 18.4 seconds in all.

**State.** Not fixed. In Kokiri Forest it comes mostly in the first two minutes after loading. In
[Hyrule Field](#hyrule-field) it is worse and does not stop. Two newer changes aim
at the smaller hitches in normal play, and **neither has run on a console yet**: `memory_pack_rest` stops the memory
cleanup while enough is free, and `memory_pack_card_first` lets the game's reads of the SD card go before the runtime's
writes. In four runs 12 to 16% of the reads began behind such a write and took 44 to 56% of all the reading time.

### 10. Crash in Hyrule Castle Town

**Proof.** The end of the log shows it step by step:

1. The game has 3,276 of its 3,285 MB in use.
2. It asks for a buffer of 8.4 MB. The graphics driver returns an error twice, so the buffer has no memory
   and its address becomes 0.
3. The next work for the GPU fails with a page fault: "write at 0x0".
4. The game sees that the GPU has failed and stops itself.

Two links are not proven, though everything else in the log fits them: that full memory made the driver refuse, and that
the failed write was meant for this very buffer.

**Why here.** The memory mapped to the GPU for textures kept growing on the way: 1,172 MB in the Great Deku Tree,
1,764 MB on entering Hyrule Field, up to 2,004 MB in the town. In Hyrule Field and the town, 30 to 140 MB of it held no texture in use.

**State.** Not fixed. Two ideas, neither built yet: give back the memory of textures no longer in use, and try again
after a memory cleanup when a buffer gets no memory.

## What is where

| Path | What |
|---|---|
| `src/`, `include/`, `tools/`, `tests/` | Ounce2NX with the changes above |
| `overlay/` | the in-game settings menu (Ultrahand/Tesla overlay) |
| `switch-lite/game.ini`, `settings.ini` | the settings in use on the Switch Lite |
| `switch-lite/SETUP.md` | from your dump to a first boot |
| `switch-lite/shaders/`, `tools/shaders/` | the list of shaders for the add-on pack, and the shader build tools |
| `switch-lite/tools/movies_30fps.py` | turns an existing movie pack into one at 30 fps |
| `switch-lite/engine-patches/` | sources of the added game patches, already in `game.ini` |
| `docs/switch-lite/` | the pictures in this README |
| `README-upstream.md` | Ounce2NX's own README |

## Use it

1. Follow [switch-lite/SETUP.md](switch-lite/SETUP.md) until the unmodified release boots.
2. Build the runtime and the overlay. You need devkitPro with `devkitA64`, `libnx`, `deko3d`, `uam` and the packages
   listed in [overlay/README.md](overlay/README.md), GNU Make 4 (the `make` of macOS is too old, use `gmake`), and a
   path without spaces. Run `make shader-tools` first, or the runtime is built without its upscalers:

   ```bash
   make -C app FRONT=game DEVKITPRO=/opt/devkitpro
   ```

   ```bash
   make -C overlay DEVKITPRO=/opt/devkitpro
   ```

3. Back up the files you replace, then copy these to the SD card. They belong together: an older runtime or overlay
   does not accept the new `game.ini`.

   | File | On the SD card |
   |---|---|
   | `build/o2n-game.nso` | `/atmosphere/contents/01003B3F305EA000/exefs/main` |
   | `overlay/ounce2nx.ovl` | `/switch/.overlays/ounce2nx.ovl` |
   | `switch-lite/game.ini`, `switch-lite/settings.ini` | `/switch/ounce2nx/games/oot-test/` |

   `switch-lite/game.ini` was edited by hand. The profile in `games/oot-test/` does not have all of its choices, so
   `sdftp.py push-game` would replace it with a smaller one. Copy it again after that command.

The overlay needs nx-ovlloader.

## Credits and licences

- [Ounce2NX](https://github.com/arthur-moebios/Ounce2NX) and its contributors: nearly all of the code here. MIT, see
  [LICENSE](LICENSE). Based on its public commit
  `b683f01ae0b8bed71142d560a03aa13e7b71bde5` (EVT220) plus five changes from its branches `perf/thrash`, `perf/hitch`,
  `zelda/next2` and `fix/neon-l2` (`5f53a2e`, `cfb40e1`, `232e93b`, `477eecd`, `526e7d9`). The first commit here names
  `fc55e6cc`, which was only the id of that mix on our own computer. Its
  screenshots of the game, one working note and its GitHub release workflow were left out.
- [libultrahand](https://github.com/ppkantorski/libultrahand) in `overlay/third_party/`: GPL-2.0, so the **built overlay is
  GPL-2.0**.
- [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) showed where the game reads some of its values. None of its
  code is included.
- Other parts: `third_party/licenses/`.

Not connected with or endorsed by Nintendo.

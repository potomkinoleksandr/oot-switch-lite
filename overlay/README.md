# Ounce2NX settings overlay

Changes the running game's Ounce2NX settings (`settings.ini`) from an overlay. Needs nx-ovlloader.
Install: copy `ounce2nx.ovl` to `switch/.overlays/` on the SD card.

- `source/main.cpp`: the screens. `source/model.cpp`: reading, changing and saving the settings.
- `third_party/ounce2nx`: Ounce2NX's settings code, release zelda-evt220 (MIT).
- `third_party/libultrahand`: v2.6.5 (GPL-2.0), so the built overlay is GPL-2.0 too.

Build: copy this folder to a path without spaces (make cannot handle them), then
`DEVKITPRO=/opt/devkitpro PATH=/opt/devkitpro/tools/bin:$PATH make`.
Packages: devkita64-gcc libnx switch-tools general-tools switch-pkg-config switch-curl switch-zlib switch-mbedtls.
Test on a computer: `tests/test_model.cpp <game.ini> <settings.ini> <empty folder>`.

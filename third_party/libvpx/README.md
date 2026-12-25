# libvpx (VP8 / VP9 decoder subset)

The VP8 and VP9 decoders of libvpx v1.17.0 (upstream commit `6df3ec3`),
unmodified. Upstream: <https://chromium.googlesource.com/webm/libvpx>
(mirror <https://github.com/webmproject/libvpx>). License: BSD 3-Clause, see
`LICENSE`; the patent grant is in `PATENTS`, the authors in `AUTHORS`.

The runtime decodes games' VP8 / VP9 movies with it, in place of the SDK's
hardware decoder (`src/runtime/movie.c`, `src/runtime/movie_vpx.c`). The
same subset is vendored by nxnative (`dm/third_party/libvpx`), from which
these files were copied.

Only the files a decoder-only build needs are kept: the sources libvpx's own
build compiles for that configuration, and the headers they include.
`config/` holds what `configure` generated (`vpx_config.h`, `vpx_version.h`,
the `*_rtcd.h` dispatch headers) for an arm64 target with NEON and no
run-time CPU detection, which matches the Switch's Cortex-A57.

## How it is built

`app/Makefile` compiles every `.c` here into `libo2nvpx.a` for the game
front, with upstream's warnings and assertions off, and changes nothing in
the files:

- `vpx_util/vpx_thread.c` is left out. `movie_vpx.c` defines libvpx's worker
  interface (`vpx_get_worker_interface`) on libnx threads, so libvpx's
  threads run on the cores and priority the runtime chooses. (That file also
  clashes with newlib's `sync()` declaration.)
- `vpx_mem/vpx_mem.c` is built with `malloc` / `free` renamed to
  `o2n_vpx_malloc` / `o2n_vpx_free`, which take large blocks from the
  runtime's GPU arena instead of its 64 MiB newlib heap.
- `sysconf`, which devkitA64's newlib declares but does not define, is
  provided by `movie_vpx.c` (VP8 asks it for the processor count).

## Regenerating

In an empty directory:

```
<libvpx>/configure --target=arm64-darwin24-gcc --enable-vp8-decoder --disable-vp8-encoder \
  --enable-vp9-decoder --disable-vp9-encoder --disable-examples --disable-tools --disable-docs \
  --disable-unit-tests --disable-runtime-cpu-detect --disable-neon-dotprod --disable-neon-i8mm \
  --disable-sve --disable-sve2 --disable-webm-io --disable-libyuv --disable-install-docs \
  --disable-install-bins
make libvpx.a V=1
```

The `-c` lines of that build give the source list (without the generated
`vpx_config.c`), and the `.d` files give the headers.

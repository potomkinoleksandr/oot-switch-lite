# Ocarina of Time remake on a Switch Lite: setup plan

Pinned to release `zelda-evt220` of https://github.com/arthur-moebios/Ounce2NX (commit b683f01).
This gets the unmodified release running from your own dump. One console has been set up this way (a
Switch Lite on firmware 22.1.0 with Atmosphère 1.12.2; the conversion ran in an Ubuntu container on Linux).
Then add the changes of this repository, see the [README](../README.md).

The release ships a prebuilt runtime (NSP), so this part needs neither devkitPro nor `prod.keys`.

## 0. Check these before spending hours

**PC:** Linux x86-64, or Windows with WSL2 + Ubuntu. Aim for about 100 GB free (my estimate) and
16 GB RAM or more. In WSL2, keep everything inside the Linux file system, not `/mnt/c`.

**Switch Lite:** Atmosphère (firmware 22.1.0 worked), signature patches, an NSP installer, and about
25 GB free on the SD card. Back up your NAND and saves. An unsigned title carries a ban risk, so use an
offline emuMMC.

**Dump:** a folder with `exefs` and `romfs` side by side, from update `131072`, with the update already
merged into the base game. Use a short path with no spaces; one user's build failed until they did.

```
~/oot/dump/updates/131072/exefs/   main, main.npdm, rtld, sdk, subsdk0
~/oot/dump/updates/131072/romfs/   Pack, Shader, System, ...
```

If the dump is a `.nup` file, do step 1 first, then:

```bash
external/shader-venv/bin/python3 -I tools/host/o2n_nup.py extract ~/oot/game.nup ~/oot/dump --version 131072
```

Check the build ID:

```bash
xxd -s 0x40 -l 20 -p ~/oot/dump/updates/131072/exefs/main
```

It must print `e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348`. **If it doesn't, stop:** the patches won't fit.
Go by this ID and not the version shown in the game, because testers disagreed on whether this update is
called 1.1.0 or 1.1.1.

Check that the data is complete:

```bash
find ~/oot/dump/updates/131072/romfs -type f | wc -l
```

A working dump has 186,583 files (about 25 GB) and contains
`System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs`.

## 1. Tools (Ubuntu)

```bash
sudo apt install git build-essential cmake ninja-build meson bison flex python3-venv python3-mako python3-numpy libzstd1 libegl1 libgl1-mesa-dri astcenc ffmpeg xxd curl
```

You also need the .NET 10 SDK. If this package isn't found, use Microsoft's install instructions:

```bash
sudo apt install dotnet-sdk-10.0
```

Check that both commands exist. If only a variant such as `astcenc-avx2` was installed, link it as `astcenc`:

```bash
command -v astcenc dotnet
```

Get the code and build the converters:

```bash
git clone --branch zelda-evt220 --depth 1 https://github.com/arthur-moebios/Ounce2NX.git ~/oot/Ounce2NX
```

```bash
cd ~/oot/Ounce2NX && make shader-tools && make romfs-tools
```

Run every later command from `~/oot/Ounce2NX`.

## 2. Convert the game data

This shrinks textures and models and packs everything into one image. Skipping it is not an option: the
console can't list this many files. One user reported 30-40 minutes.

```bash
python3 -I tools/romfs-prep/o2n_romfs_prep.py all --profile games/oot-test ~/oot/dump/updates/131072/romfs ~/oot/work-romfs ~/oot/work-romfs/romfs.o2n-image
```

Result: about 18 GB in parts `0`, `1`, `2`, ...

## 3. Convert the shaders (about 42,300)

```bash
external/shader-venv/bin/python3 -I tools/shaders/o2n_shextract.py ~/oot/dump/updates/131072/exefs ~/oot/dump/updates/131072/romfs ~/oot/shader-extract
```

```bash
mkdir -p ~/oot/pack && python3 -I tools/shaders/o2n_shbuild.py --profile games/oot-test --pack ~/oot/pack/shaders.pack ~/oot/shader-extract ~/oot/work-shaders
```

- This is probably the longest step. If it stops, run it again and it continues.
- Don't leave out `--profile`: without its memory cap the game quits at boot.
- **"failed 5" with exit code 1 is expected.** The pack is still written. The known five are
  `63c503a42355558a`, `aec4dfce7ab3cefa`, `e30678db92cf66ff`, `e4b49569547e3d47`, `f0c1f33f84b619dc`.

## 4. Re-encode the movies at 30 fps

At the full 60 fps the movies played slower than their music on the Switch Lite. `--fps 30` halves the frames:

```bash
python3 -I tools/host/o2n_movies.py --fps 30 --speed 3 ~/oot/dump/updates/131072/romfs ~/oot/work-movies
```

Already have a `movies.pack` at 60 fps? `switch-lite/tools/movies_30fps.py` in this repository turns it into one at
30 fps without the dump.

## 5. Copy to the SD card

Create `games/oot-test/local.ini` with full paths (replace `YOU`):

```ini
exefs = /home/YOU/oot/dump/updates/131072/exefs
shader_pack = /home/YOU/oot/pack/shaders.pack
movie_pack = /home/YOU/oot/work-movies/movies.pack
```

Put the card in a reader and set `SD` to its root folder. In WSL2, mount the card's drive letter first
(`sudo mkdir -p /mnt/e && sudo mount -t drvfs E: /mnt/e`).

```bash
export SD=/path/to/sdcard
```

```bash
python3 -I scripts/sdftp.py --via "$SD" push-code games/oot-test
```

```bash
python3 -I scripts/sdftp.py --via "$SD" push-pack games/oot-test
```

```bash
python3 -I scripts/sdftp.py --via "$SD" push-movies games/oot-test
```

Don't copy `exefs` by hand. `push-code` also unpacks `main`; a raw copy fails with
"NSO flags 0xff have unknown bits".

Now the data image. The `romfs` folder must exist and stay **empty**; the parts go **next to** it:

```bash
G="$SD/switch/ounce2nx/games/oot-test/updates/131072"; mkdir -p "$G/romfs" "$G/romfs.o2n-image" && cp -v ~/oot/work-romfs/romfs.o2n-image/* "$G/romfs.o2n-image/"
```

Download these from https://github.com/arthur-moebios/Ounce2NX/releases/tag/zelda-evt220 and compare them
with `SHA256SUMS`. Always take all four from the same release:

| File | Where on the SD card |
|---|---|
| `Zelda-Teste-EVT220.nsp` | `/switch/ounce2nx/install/` |
| `game.ini` | `/switch/ounce2nx/games/oot-test/` |
| `settings.ini` | `/switch/ounce2nx/games/oot-test/` |
| `Ounce2NX.nro` | `/switch/ounce2nx/` |

## 6. First boot

1. Install the NSP with your NSP installer and start the game from the home screen.
2. Reach the title screen on the release's settings before changing anything.
3. Leave **Model meshlets** at Game's and **Diagnostics** off. Either one can stop the game booting.

**Clocks:** the numbers in the README are at CPU 1785 MHz, RAM 1600 MHz and GPU 614 MHz (battery) or 768 MHz
(charger that the console calls low-power). Get it stable without an overclock first. Overclocking is at your
own risk; watch the heat.

## 7. Faster shaders (after it boots)

`shaders.fix.pack` is a small add-on pack. The runtime looks in it before `shaders.pack`, so deleting it undoes
this step. `switch-lite/shaders/shader-keys.txt` lists the 3,025 shaders one console had used. Run this from
this repository's folder, after `make shader-tools` here too (the shader compiler is patched differently):

```bash
mkdir -p ~/oot/pack-fast && python3 -I tools/shaders/o2n_shbuild.py --profile games/oot-test --keys switch-lite/shaders/shader-keys.txt --pack ~/oot/pack-fast/shaders.fix.pack ~/oot/shader-extract ~/oot/work-fast
```

Copy `shaders.fix.pack` next to `shaders.pack` on the card.

This repository's `games/oot-test/shaders.ini` asks for the faster forms, so running step 3 from here should give a
whole `shaders.pack` in them and make the add-on unnecessary. Only the add-on has been built and used so far.

## 7b. Name and icon on the home screen (optional)

Put `icon = /full/path/to/icon.jpg` (a 256x256 JPEG of your own) in `games/oot-test/local.ini` and pack the installer
again with `scripts/pack-game.py`. This needs your own console's keys. On a Mac, `scripts/build-hacbrewpack-mac.sh`
builds the packing tool. Install it over the old title without deleting that one. If the old icon stays, empty the HOME
menu cache in the Ounce2NX app (System) and restart.

## If it fails

The log is `/switch/ounce2nx/games/oot-test/logs/last.log`.

| Symptom | Likely cause |
|---|---|
| `Dictionary mismatch` in step 3 | base game and update weren't merged, or files are from different versions |
| `no System/HeapSize/*.HeapDef.byml.zs` | incomplete dump, or a long path with spaces |
| `NSO flags 0xff have unknown bits` | `exefs` was copied by hand; use `push-code` |
| `break at sdk+0x1a5560` at boot | pack built without `--profile`, Diagnostics on, or `game.ini` from another release |
| `romfs: 5 files` in the log, then a crash | image parts are inside `romfs/` instead of `romfs.o2n-image/` |
| Black screen, nothing drawn | shader pack missing |
| About 1 fps after visiting many areas | known memory problem; restart the game |

Don't share the packs or the image: they contain game data.

Leave the **Model meshlets: Vertex shaders** option off: it stops the game at boot.

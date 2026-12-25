#!/usr/bin/env python3
"""Turn an existing movies.pack into one at 30 fps, without the game dump.

With the dump at hand this is not needed: tools/host/o2n_movies.py --fps 30 does it in one go.

  movies_30fps.py OLD.pack NEW.pack WORK [--speed 3] [--jobs 2] [--threads 4]

Unpacks OLD.pack to WORK/romfs, runs o2n_movies.py --fps 30 on it, and gives each movie the
fingerprint of the original file again: the runtime compares it with the game's own data. Every movie
is then read as the game reads it and compared with the old one. Encodes stay in WORK for the next
run. Needs ffmpeg and ffprobe. The packs hold the game's movies: do not share them.
"""
import argparse
import json
import os
import struct
import subprocess
import sys

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tools/host/o2n_movies.py")
ENTRY, NAME = 0x140, 0x100


def table(path):
    """[(name, (file size, offset, length, data offset, fingerprint))] of a pack."""
    with open(path, "rb") as f:
        if f.read(8) != b"O2NROVL1":
            sys.exit("%s is not a movie pack" % path)
        n, size = struct.unpack("<II", f.read(8))
        if size != ENTRY:
            sys.exit("%s: entries of %d bytes, not %d" % (path, size, ENTRY))
        t = f.read(n * size)
    return [(t[i:i + NAME].split(b"\0")[0].decode(), struct.unpack_from("<5Q", t, i + NAME))
            for i in range(0, n * ENTRY, ENTRY)]


def probe(path):
    j = json.loads(subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v", "-count_packets", "-show_entries",
         "stream=codec_name,width,height,pix_fmt,r_frame_rate,nb_read_packets:format=duration",
         "-of", "json", path], capture_output=True, text=True, check=True).stdout)
    s = j["streams"][0]
    num, den = map(int, s["r_frame_rate"].split("/"))
    return ((s["codec_name"], s["width"], s["height"], s["pix_fmt"]), num / den,
            int(s["nb_read_packets"]), float(j["format"]["duration"]))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("old")
    ap.add_argument("new")
    ap.add_argument("work")
    for name, value in (("speed", 3), ("jobs", 2), ("threads", 4)):
        ap.add_argument("--" + name, type=int, default=value)
    a = ap.parse_args()
    if os.path.realpath(a.old) == os.path.realpath(a.new):
        sys.exit("write the new pack to another file than the old one")
    romfs, enc = os.path.join(a.work, "romfs"), os.path.join(a.work, "work")
    old = table(a.old)
    with open(a.old, "rb") as f:
        for name, (size, off, length, data, _) in old:
            if off or name.startswith("/") or ".." in name.split("/"):
                sys.exit("unexpected entry: " + name)
            path = os.path.join(romfs, name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            f.seek(data)
            with open(path, "wb") as o:
                o.write(f.read(length))
                o.truncate(size)
    os.makedirs(enc, exist_ok=True)
    tmp = a.new + ".tmp"
    subprocess.run([sys.executable, "-I", TOOL, "--fps", "30", "--speed", str(a.speed), "--jobs",
                    str(a.jobs), "--threads", str(a.threads), "--pack", tmp, romfs, enc], check=True)
    new = table(tmp)
    if [n for n, _ in new] != [n for n, _ in old]:
        sys.exit("the new pack does not hold the same movies (were they at 30 fps already?)")
    with open(tmp, "r+b") as f:
        for i, (_, o) in enumerate(old):
            f.seek(16 + i * ENTRY + NAME + 32)
            f.write(struct.pack("<Q", o[4]))

    bad, check = 0, os.path.join(a.work, "check.webm")
    with open(tmp, "rb") as f:
        for (name, o), (_, n) in zip(old, table(tmp)):
            f.seek(n[3])
            with open(check, "wb") as g:  # the pack's bytes, then the original's: here zeros
                g.write(f.read(n[2]))
                g.truncate(n[0])
            was, now = probe(os.path.join(romfs, name)), probe(check)
            ok = (n[0], n[1], n[4]) == (o[0], o[1], o[4]) and was[0] == now[0] \
                and abs(now[1] - min(30, was[1])) < 0.01 and abs(was[3] - now[3]) < 0.1 \
                and abs(now[2] - was[2] * now[1] / was[1]) <= 2 \
                and not subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", check, "-f", "null",
                                        "-"], capture_output=True, text=True).stderr.strip()
            bad += not ok
            print("ok " if ok else "BAD", name, "%g fps -> %g fps" % (was[1], now[1]))
    os.remove(check)
    if bad:
        sys.exit("%d movies are not right; %s is left for a look" % (bad, tmp))
    os.replace(tmp, a.new)
    print("%d movies, %d MiB: %s" % (len(new), os.path.getsize(a.new) >> 20, a.new))


if __name__ == "__main__":
    main()

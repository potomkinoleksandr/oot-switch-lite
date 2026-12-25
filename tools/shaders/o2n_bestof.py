"""The cheapest module of each shader of a pack: a pack's entries with the modules of other builds in
their place where those are cheaper (a best-of fix pack).

usage: o2n_bestof.py --base PACK --out PACK [--report TXT] [--gfx-scratch-max N] CANDIDATE...

--base PACK   the pack the card runs (its shaders.fix.pack): every one of its entries goes into --out
--out PACK    the new pack. Write it outside the source tree: it holds game data
--report TXT  a summary beside it (default: <out>.txt): by stage, the entries changed and the sums of
              spill bytes, registers and code bytes before and after, and the largest improvements
--gfx-scratch-max N   as o2n_shpack.py's (Ocarina of Time: 0xe000)
CANDIDATE     packs of other builds of the same shaders (o2n_shbuild.py --pack), in any number

An entry of --base takes a candidate's module when the candidate has the same key, the entry's header
(its O2nPackEntry, bindings and bank 2 records, include/o2n/nvn_pack.h) is the same byte for byte, and
the module is cheaper (o2n_variants.module_cost): fewer bytes of local memory a thread, then fewer
registers, then fewer code bytes. A tie keeps the base's module; among candidates the first cheapest
wins. Keys a candidate has and --base has not are left out: --out has the keys of --base, no more.

Before it writes --out, the new pack is read back and checked: its layout as include/o2n/nvn_pack.h
describes it (check_pack), the same keys as --base, every header the same, and only the chosen entries
different.
"""
import argparse
import collections
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools", "host"))
import o2n_shpack as sp  # noqa: E402
import o2n_variants as ov  # noqa: E402

PACK_H = os.path.join(ROOT, "include", "o2n", "nvn_pack.h")
STAGES = ("vs", "hs", "ds", "gs", "ps", "cs")  # DkStage, an O2nPackEntry's dk_stage
TOP = 30  # improvements listed in the report


def header(blob):
    """An entry's bytes before its module: O2nPackEntry, pairs, bank 2 records and padding."""
    return blob[:len(blob) - len(sp.entry_dksh(blob))]


def kind(blob):
    """The entry's stage name; "ms" and "ts" for the compute forms of mesh and task shaders."""
    if blob[5] & sp.PACK_MESH:
        return "ms"
    if blob[5] & sp.PACK_TASK:
        return "ts"
    return STAGES[blob[0]]


def cost(blob):
    return ov.module_cost(sp.entry_dksh(blob))


def pack_h(path=PACK_H):
    """What check_pack needs from nvn_pack.h: magic, the most entries, and the struct sizes."""
    with open(path) as f:
        text = f.read()
    magic = re.search(r'#define O2N_PACK_MAGIC "(\w+)"', text)[1].encode()
    most = re.search(r"#define O2N_PACK_MAX \(1u << (\d+)\)", text)
    sizes = {n: int(v) for n, v in re.findall(r"_Static_assert\(sizeof\((\w+)\) == (\d+)", text)}
    return {"magic": magic, "max": 1 << int(most[1]), "header": sizes["O2nPackHeader"],
            "index": sizes["O2nPackIndex"], "entry": sizes["O2nPackEntry"], "c2tex": sizes["O2nPackC2Tex"]}


def check_pack(path, h=None):
    """None if the file at path is one pack part laid out as nvn_pack.h says, else why not: the
    header's magic and count, the index sorted by key with no key twice, each entry 8-byte aligned,
    inside the file and not overlapping the next, its pairs and bank 2 records then padding to 8, and
    one single-program DKSH module filling the rest."""
    h = h or pack_h()
    with open(path, "rb") as f:
        d = f.read()
    if len(d) < h["header"] or d[:8] != h["magic"]:
        return "not a pack (magic)"
    count, gfx = struct.unpack_from("<II", d, 8)
    if not 0 < count <= h["max"]:
        return "count %d" % count
    if gfx and not gfx & sp.PACK_SCRATCH_SET:
        return "gfx_scratch without O2N_PACK_SCRATCH_SET"
    first = h["header"] + h["index"] * count
    rows = [struct.unpack_from("<QII", d, h["header"] + h["index"] * i) for i in range(count)]
    keys = [r[0] for r in rows]
    if keys != sorted(keys) or len(set(keys)) != count:
        return "index not sorted by key, or a key twice"
    end = first
    for key, off, size in sorted(rows, key=lambda r: r[1]):
        if off % 8 or off < end or off + size > len(d):
            return "%016x: entry at 0x%x of %d bytes" % (key, off, size)
        end = off + size
        e = d[off:off + size]
        st, ncb, ntx, nim, nsb, _flags, nc2 = struct.unpack_from("<7B", e)
        if st >= len(STAGES):
            return "%016x: dk_stage %d" % (key, st)
        at = h["entry"] + 2 * (ncb + ntx + nim + nsb) + h["c2tex"] * nc2
        mod = (at + 7) & ~7
        if mod > size or any(e[at:mod]):
            return "%016x: bindings past the entry, or padding not zero" % key
        m = e[mod:]
        if not sp.valid_dksh(m):
            return "%016x: not a single-program DKSH module" % key
        _magic, hsize, csize, code, po, _n = struct.unpack_from("<6I", m)
        if csize + code != len(m) or po + 48 > csize:
            return "%016x: the module's sizes do not fill the entry" % key
    return None


def choose(base, cands):
    """({key: (entry, candidate number)} of the entries taken, Counter of why the others stay: no
    candidate, a header that differs, not a module, or not cheaper; one reason a key, the last of
    those its candidates reached)."""
    took, why = {}, collections.Counter()
    order = ("no candidate", "header differs", "not a module", "not cheaper")
    for k, b in base.items():
        best, at, low = None, None, cost(b)
        reason = 0
        for n, c in enumerate(cands):
            e = c.get(k)
            if e is None:
                continue
            if header(e) != header(b):
                reason = max(reason, 1)
                continue
            if not sp.valid_dksh(sp.entry_dksh(e)):
                reason = max(reason, 2)
                continue
            reason = 3
            ec = cost(e)
            if ec < low:
                best, at, low = e, n, ec
        if best is not None:
            took[k] = (best, at)
        else:
            why[order[reason]] += 1
    return took, why


def report(base, out, took, cand_names, base_path, out_path, why):
    """The --report text."""
    sums = collections.defaultdict(lambda: [0, 0, [0, 0, 0], [0, 0, 0]])
    rows = []
    for k, b in base.items():
        s = sums[kind(b)]
        s[0] += 1
        a, c = cost(b), cost(out[k])
        for i in range(3):
            s[2][i] += a[i]
            s[3][i] += c[i]
        if k in took:
            s[1] += 1
            rows.append((tuple(x - y for x, y in zip(a, c)), k, kind(b), a, c, took[k][1]))
    h = hashlib.sha256()
    with open(base_path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    sha = h.hexdigest()
    lines = ["%s: %s (sha256 %s) with %d modules replaced by cheaper ones of today's build" % (
        os.path.basename(out_path), os.path.basename(base_path), sha, len(took)),
        "(tools/shaders/o2n_bestof.py; candidates: %s)." % ", ".join(cand_names),
        "Every entry's header (O2nPackEntry, bindings, bank 2 records) is the base's byte for byte; only the",
        "modules differ. Cheaper: fewer spill bytes a thread, then fewer registers, then fewer code bytes. A",
        "graphics module's spill is its scratch a warp / 32. Sums are over every entry of the stage.",
        "",
        "%-5s %7s %7s  %21s  %21s  %25s" % ("stage", "entries", "changed", "spill before > after",
                                             "regs before > after", "code before > after")]
    tot = [0, 0, [0, 0, 0], [0, 0, 0]]
    for st in ("vs", "ps", "cs", "gs", "hs", "ds", "ms", "ts"):
        if st not in sums:
            continue
        s = sums[st]
        tot[0] += s[0]
        tot[1] += s[1]
        for i in range(3):
            tot[2][i] += s[2][i]
            tot[3][i] += s[3][i]
        lines.append("%-5s %7d %7d  %10d > %-9d  %10d > %-9d  %12d > %-11d" % (
            st, s[0], s[1], s[2][0], s[3][0], s[2][1], s[3][1], s[2][2], s[3][2]))
    lines.append("%-5s %7d %7d  %10d > %-9d  %10d > %-9d  %12d > %-11d" % (
        "all", tot[0], tot[1], tot[2][0], tot[3][0], tot[2][1], tot[3][1], tot[2][2], tot[3][2]))
    lines += ["", "entries left as in the base: %s" % (", ".join(
        "%s %d" % (w, n) for w, n in sorted(why.items())) or "none"), "",
        "the %d largest improvements (spill, then registers, then code):" % TOP,
        "%-16s %-5s %13s  %13s  %17s" % ("key", "stage", "spill old>new", "regs old>new", "code old>new")]
    rows.sort(key=lambda r: (r[0], r[1]), reverse=True)
    for d, k, st, a, c, _n in rows[:TOP]:
        lines.append("%-16s %-5s %6d > %-5d  %6d > %-5d  %7d > %-7d" % (k, st, a[0], c[0], a[1], c[1], a[2], c[2]))
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--base", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--report")
    ap.add_argument("--gfx-scratch-max", type=lambda s: int(s, 0))
    ap.add_argument("candidates", nargs="+")
    opts = ap.parse_args()
    sp.GFX_SCRATCH_MAX = opts.gfx_scratch_max
    base, bwords = sp.read_pack(opts.base)
    if len(bwords) != 1:
        sys.exit("o2n_bestof: --base has %d parts; one is written" % len(bwords))
    cands = [sp.read_pack(c)[0] for c in opts.candidates]
    took, why = choose(base, cands)
    out = dict(base)
    for k, (e, _n) in took.items():
        out[k] = e
    keys = sorted(out, key=lambda k: int(k, 16))
    os.makedirs(os.path.dirname(os.path.abspath(opts.out)), exist_ok=True)
    sp.write_part(opts.out, keys, [out[k] for k in keys])
    # Read back and checked.
    bad = check_pack(opts.out)
    back, words = sp.read_pack(opts.out)
    if bad is None and set(back) != set(base):
        bad = "the keys differ from the base's"
    if bad is None and any(header(back[k]) != header(base[k]) for k in base):
        bad = "a header differs from the base's"
    if bad is None and {k for k in base if back[k] != base[k]} != {k for k in took if took[k][0] != base[k]}:
        bad = "other entries differ than the ones chosen"
    if bad is None and any(back[k] != out[k] for k in out):
        bad = "an entry did not read back as written"
    if bad:
        os.replace(opts.out, opts.out + ".bad")
        sys.exit("o2n_bestof: %s (kept as %s.bad)" % (bad, opts.out))
    text = report(base, back, took, [os.path.basename(os.path.dirname(os.path.abspath(c))) + "/" +
                                     os.path.basename(c) for c in opts.candidates], opts.base, opts.out, why)
    with open(opts.report or opts.out + ".txt", "w") as f:
        f.write(text)
    print(text, end="")
    print("checked: %d entries (as the base), same keys and headers, %d modules changed; gfx_scratch 0x%x "
          "(base 0x%x)" % (len(back), len(took), words[0], bwords[0]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

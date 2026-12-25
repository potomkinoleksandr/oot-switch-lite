"""Mesh shaders that take their light from one probe instead of eight (o2n_meshbuild.py --one-probe).

Ocarina of Time's plants take their ambient light from a grid of probes: the eight around a leaf, each with
a word that says whether it counts and seven rows of four numbers, weighted by the leaf's place between them
and divided by the weights' sum. That is 56 of the some 72 raw reads a leaf makes, and their 200 or so values
are all kept until the sums at the end: the shader needs more registers than there are, so few of them run at
a time, and each waits for memory for most of its time (EVT179).

Here a leaf picks one of the eight, with the odds their weights give, and reads its seven rows only. Over many
leaves the mean is the same; from leaf to leaf the light varies a little more. The pick comes from numbers that
stay the same for a plant (the caller names them: its root's position, or a hash the shader has), so that a leaf
keeps its probe while neither the camera nor the wind changes the weights.

The sums stay as they are, with the picked probe's numbers in all eight places: where the eight probes are equal,
the results are the same bit for bit, which is what the proof checks.

Two other ways to pick, for plants whose position moves (wind, touch, camera), where such a number changes in
every frame. None: the probe with the largest weight; a leaf halfway between a lit and a dark probe still goes from
one to the other. BLEND: the mean of the probes that count, each with its weight less a tenth of the sum of all
eight, so that a probe is at 0 when it comes in or goes out and the light has no step. That reads some three
probes a leaf, and one at a time: only the sums are kept.
"""
import re

_SET = re.compile(r"^(\s*)(temp_\d+) = (.+);$")
_NAME = re.compile(r"\btemp_\d+\b")
_SUM = re.compile(r"^1\.0 / \((temp_\d+(?: \+ \(?temp_\d+)(?: \+ temp_\d+){6}\)?)\)$")
_FLAG = re.compile(r"bitfieldExtract\(uint\((temp_\d+)\), 0, 1\)")
_LOAD = re.compile(r"^LoadMultiRawV4\((temp_\d+), (.+)\)$")
_LOAD1 = re.compile(r"^LoadMultiRaw\((temp_\d+), (.+)\)$")
_VEC = re.compile(r"^(?:uintBitsToFloat|int|uint)?\(?gmem_vec\[(\d)\]\)?$")


BLEND = "blend"
_CUT = 0.1  # below 1/8: the largest of eight weights is always over it


class Refused(ValueError):
    pass


def _named(lines):
    """(the lines with each read of gmem_vec inside a longer expression given a name of its own at its
    load, the new names' declarations)."""
    out, decl, load, n = [], [], None, 900000
    for l in lines:
        s = _SET.match(l)
        if "LoadMulti" in l:
            load, have = len(out), {}
        elif s and _VEC.match(s[3]) and load is not None:
            have.setdefault(s[3], s[2])
        elif "gmem_vec[" in l:
            for e in sorted(set(re.findall(r"uintBitsToFloat\(gmem_vec\[\d\]\)", l))):
                if load is None:
                    raise Refused("gmem_vec read before a load")
                if e not in have:
                    n += 1
                    have[e] = "temp_%d" % n
                    decl.append("    precise float %s;" % have[e])
                    pad = out[load][:len(out[load]) - len(out[load].lstrip())]
                    out.insert(load + 1, "%s%s = %s;" % (pad, have[e], e))
                l = l.replace(e, have[e])
        out.append(l)
    return out, decl


def one_probe(text, seeds, body="o2n_mesh_body"):
    """(the shader with its probe blocks cut to one probe, {facts}), or a Refused. text: a whole
    shader whose body is `body`(); seeds: expressions of type int that stay the same for a leaf
    (weighted stochastic pick), or None to pick the single probe with the largest weight (deterministic,
    noise-free for vertex shaders), or BLEND."""
    m = re.search(r"^void %s\(\)\n?\s*\{\n(.*?)^\}(?:\n|\Z)" % re.escape(body), text, re.M | re.S)
    if not m:
        raise Refused("no body")
    lines, decl = _named(m[1].split("\n"))
    defs, count, where = {}, {}, {}
    for n, l in enumerate(lines):
        s = _SET.match(l)
        if s:
            count[s[2]] = count.get(s[2], 0) + 1
            defs[s[2]], where[s[2]] = s[3], n
    ind = lambda n: len(lines[n]) - len(lines[n].lstrip())

    def rhs(v):
        if count.get(v) != 1:
            raise Refused("%s is set %d times" % (v, count.get(v, 0)))
        return defs[v]

    def scaled(a):
        """(X, B, base) of an address A = B + base with B = X * 16."""
        x = re.match(r"^(temp_\d+) \+ (.+)$", rhs(a))
        y = x and re.match(r"^(temp_\d+) \* 16$", rhs(x[1]))
        if not y:
            return None
        return y[1], x[1], x[2]
    sums = [(v, s[1]) for v, e in defs.items() for s in [_SUM.match(e)] if s and len(set(_NAME.findall(e))) == 8]
    blocks = []
    for v, e in sorted(sums, key=lambda x: where[x[0]]):
        w = _NAME.findall(e)
        if all(_FLAG.search(rhs(x)) for x in w):
            blocks.append((v, w))
    if not blocks:
        raise Refused("no sum of eight probes' weights")
    if seeds is not None and seeds != BLEND:
        for x in seeds:
            for t in _NAME.findall(x):
                if t not in count:
                    raise Refused("the seed %s is not the shader's" % t)
    new, gone, put, funcs = {}, set(), {}, ""
    for b, (total, w) in enumerate(blocks):
        probe = []
        for x in w:
            f = set(_FLAG.findall(rhs(x)))
            if len(f) != 1:
                raise Refused("%s has %d flags" % (x, len(f)))
            a = _LOAD1.match(rhs(f.pop()))
            c = a and re.match(r"^(temp_\d+) \+ 12$", rhs(a[1]))
            c = c and scaled(c[1])
            if not c:
                raise Refused("a flag's address it does not know")
            probe.append((c[0], c[2]))
        if len(set(probe)) != 8 or len({p[1] for p in probe}) != 1:
            raise Refused("not eight probes of one grid")
        base = probe[0][1]
        number = {p[0]: i for i, p in enumerate(probe)}
        rows = {}
        for d, e in defs.items():
            l = _LOAD.match(e)
            if not l or count[d] != 1:
                continue
            at = scaled(l[1]) if count.get(l[1]) == 1 and re.match(r"^temp_\d+ \+ ", defs[l[1]]) else None
            if not at or at[2] != base:
                continue
            r = re.match(r"^(temp_\d+) \+ (\d+)$", rhs(at[0]))
            if not r or r[1] not in number:
                continue
            got, n = {"x": d}, where[d] + 1
            # Its other numbers: every read of gmem_vec up to the next load.
            while n < len(lines) and "LoadMulti" not in lines[n]:
                if "gmem_vec" in lines[n]:
                    s = _SET.match(lines[n])
                    g = s and _VEC.match(s[3])
                    if not g or count[s[2]] != 1 or g[1] in got or ind(n) != ind(where[d]):
                        raise Refused("a row's number it does not know: %s" % lines[n].strip()[:80])
                    got[g[1]] = s[2]
                n += 1
            key = (number[r[1]], int(r[2]))
            if key in rows:
                raise Refused("a row read twice")
            rows[key] = (got, l[2], at, l[1])
        js = sorted({j for _, j in rows})
        if len(rows) != 8 * len(js) or len(js) < 3:
            raise Refused("%d rows of %d kinds" % (len(rows), len(js)))
        # After the last weight, and after the last load's numbers are out of gmem_vec.
        at = max(where[x] for x in w) + 1
        row_lines = {where[t] for g, *_ in rows.values() for t in g.values()}
        n = at
        while n < len(lines) and ("LoadMulti" not in lines[n] or n in row_lines):
            if "gmem_vec" in lines[n] and n not in row_lines:
                at = n + 1
            n += 1
        deep = {ind(where[x]) for x in w} | {ind(where[p[0]]) for p in probe} | {ind(where[g["x"]]) for g, *_ in rows.values()}
        if len(deep) != 1:
            raise Refused("the block is in several places")
        deep = deep.pop()
        lo = min([where[x] for x in w] + [where[p[0]] for p in probe] + [where[g["x"]] for g, *_ in rows.values()])
        hi = max([at] + [where[g["x"]] for g, *_ in rows.values()] + [where[total]])
        if any(lines[n].strip() and ind(n) < deep for n in range(lo, hi + 1)):
            raise Refused("the block has an end in it")
        sp = " " * deep
        nm = lambda x: "o2n_p%d%s" % (b, x)
        if seeds == BLEND:
            decl += ["    int %s;" % nm("r")]
            out = []
        elif seeds is None:
            decl += ["    int %s;" % nm(x) for x in ("k", "i", "b", "a")] + ["    precise float %s;" % nm("c")]
            out = ["%s = %s;" % (nm("k"), probe[0][0]), "%s = %s;" % (nm("c"), w[0])]
            for i in range(1, 8):
                out += ["%s = %s > %s ? %s : %s;" % (nm("k"), w[i], nm("c"), probe[i][0], nm("k"))]
                if i < 7:
                    out += ["%s = %s > %s ? %s : %s;" % (nm("c"), w[i], nm("c"), w[i], nm("c"))]
        else:
            decl += ["    int %s;" % nm(x) for x in ("k", "i", "b", "a", "h")] + ["    precise float %s;" % nm(x) for x in ("u", "c")]
            out = ["%s = %s;" % (nm("h"), " ^ ".join("(%s) * %d" % (x, (0x9E3779B1, 0x85EBCA77, 0xC2B2AE3D)[k % 3] - (1 << 32)) for k, x in enumerate(seeds))),
                   "%s = (%s ^ int(uint(%s) >> 15)) * -1153374643;" % (nm("h"), nm("h"), nm("h")),
                   "%s = (%s ^ int(uint(%s) >> 13)) * -1028477379;" % (nm("h"), nm("h"), nm("h")),
                   "%s = float(uint(%s) >> 8) * 5.9604644775390625e-08 * (%s);" % (nm("u"), nm("h"), " + ".join(w)),
                   "%s = %s;" % (nm("k"), probe[0][0]), "%s = %s;" % (nm("c"), w[0])]
            for i in range(1, 8):
                out += ["%s = %s >= %s ? %s : %s;" % (nm("k"), nm("u"), nm("c"), probe[i][0], nm("k"))]
                if i < 7:
                    out += ["%s = %s + %s;" % (nm("c"), nm("c"), w[i])]
        text_of = "\n".join(l for n, l in enumerate(lines) if not re.match(r"^\s*(?:precise )?\w+ temp_\d+;$", l))
        loop, after, sums_of, given = [], [], [], set()
        for j in js:
            got, more, (x, y, _), a = rows[0, j]
            known = {x: nm("i"), y: nm("b"), a: nm("a")}
            args = _NAME.sub(lambda t: known.get(t[0], t[0]), more)
            for t in set(_NAME.findall(args)) | set(_NAME.findall(base)):
                if where.get(t, at) >= at or count.get(t) != 1:
                    raise Refused("%s is not set before the weights" % t)
            if seeds == BLEND:
                loop += ["%s = %s[%s] + %d;" % (nm("i"), nm("k"), nm("n"), j), "%s = %s * 16;" % (nm("b"), nm("i")),
                         "%s = %s + %s;" % (nm("a"), nm("b"), base), "%s = LoadMultiRawV4(%s, %s);" % (nm("x"), nm("a"), args)]
                given |= set(_NAME.findall(args)) | set(_NAME.findall(base))
                for c in sorted(got):
                    acc = nm("s%d%s" % (j, c))
                    if c == "x":
                        # The first number comes as an int: only one that every reader takes as a float can be blended.
                        ts = [rows[i, j][0]["x"] for i in range(8)]
                        if not any(len(re.findall(r"\b%s\b" % t, text_of)) > 1 for t in ts):
                            after += ["%s = 0;" % got[c]]
                            continue
                        if any(len(re.findall(r"\b%s\b" % t, text_of)) != 1 + text_of.count("intBitsToFloat(%s)" % t) for t in ts):
                            raise Refused("row %d has a number that is not a float" % j)
                        value, back = "intBitsToFloat(%s)" % nm("x"), "floatBitsToInt(%s)"
                    elif defs[got[c]] != "uintBitsToFloat(gmem_vec[%s])" % c:
                        raise Refused("row %d has a number that is not a float" % j)
                    else:
                        value, back = defs[got[c]], "%s"
                    sums_of.append(acc)
                    loop += ["%s += %s * %s;" % (acc, value, nm("c"))]
                    # Read through its call's result, so that whoever moves the statements keeps their order.
                    after += ["%s = %s;" % (got[c], back % ("%s(%s, %s)" % (nm("of"), nm("r"), acc)))]
            else:
                out += ["%s = %s + %d;" % (nm("i"), nm("k"), j), "%s = %s * 16;" % (nm("b"), nm("i")),
                        "%s = %s + %s;" % (nm("a"), nm("b"), base), "%s = LoadMultiRawV4(%s, %s);" % (got["x"], nm("a"), args)]
                out += ["%s = %s;" % (got[c], defs[got[c]]) for c in sorted(got) if c != "x"]
            for i in range(8):
                g = rows[i, j][0]
                if set(g) != set(got):
                    raise Refused("row %d of probe %d has other numbers" % (j, i))
                for c, t in g.items():
                    gone.add(where[t])
                    if c != "x" and defs[t] != defs[got[c]]:
                        raise Refused("row %d of probe %d is of another type" % (j, i))
                    if i:
                        new[t] = got[c]
        if seeds == BLEND:
            # In a function of its own: o2n_hidden.py takes no loop in the body.
            kind = {t: d for d, t in re.findall(r"^    (?:precise )?(\w+) (temp_\d+);$", m[1], re.M)}
            if not given <= set(kind):
                raise Refused("%s has no declaration" % sorted(given - set(kind)))
            given = sorted(given)
            f = ["// Ounce2NX (tools/shaders/o2n_probe.py): the light probes that count, blended."]
            f += ["float %s = 0.0;" % x for x in sums_of]
            f += ["float %s(int r, float v)" % nm("of"), "{", "    return v;", "}", ""]
            f += ["int %s(%s)" % (nm("sum"), ", ".join(["int k%d" % i for i in range(8)] + ["float w%d" % i for i in range(8)] +
                                                       ["%s %s" % (kind[t], t) for t in given])), "{"]
            f += ["    int %s[8] = int[8](%s);" % (nm("k"), ", ".join("k%d" % i for i in range(8))),
                  "    float %s = (%s) * %s, %s = 0.0;" % (nm("c"), " + ".join("w%d" % i for i in range(8)), _CUT, nm("s")),
                  "    float %s[8] = float[8](%s);" % (nm("w"), ", ".join("w%d - %s" % (i, nm("c")) for i in range(8))),
                  "    int %s = 0, %s;" % (nm("m"), ", ".join(nm(x) for x in ("n", "i", "b", "a", "x")))]
            f += ["    %s |= %s[%d] > 0.0 ? %d : 0;" % (nm("m"), nm("w"), i, 1 << i) for i in range(8)]
            f += ["    if (%s == 0)" % nm("m"), "    {", "        %s = 1;" % nm("m"), "        %s[0] = 1.0;" % nm("w"), "    }"]
            f += ["    %s = 0.0;" % x for x in sums_of]
            f += ["    for (; %s != 0; %s &= %s - 1)" % ((nm("m"),) * 3), "    {"]
            f += ["        " + l for l in ["%s = findLSB(%s);" % (nm("n"), nm("m")), "%s = %s[%s];" % (nm("c"), nm("w"), nm("n")),
                                           "%s += %s;" % (nm("s"), nm("c"))] + loop]
            f += ["    }", "    %s = 1.0 / %s;" % (nm("s"), nm("s"))] + ["    %s *= %s;" % (x, nm("s")) for x in sums_of] + ["    return 0;", "}", "", ""]
            funcs += "\n".join(f)
            out += ["%s = %s(%s);" % (nm("r"), nm("sum"), ", ".join([p[0] for p in probe] + w + given))] + after
        # Nothing may read a row before its new place.
        vals = {t for g, *_ in rows.values() for t in g.values()}
        for n in range(at):
            if n not in gone and vals & set(_NAME.findall(lines[n])) and not re.match(r"^\s*(?:precise )?\w+ temp_\d+;$", lines[n]):
                raise Refused("a row is read before the weights: %s" % lines[n].strip()[:80])
        put[at] = [sp + x for x in out]
    body = list(decl)
    for n, l in enumerate(lines):
        body += put.get(n, [])
        if n in gone:
            continue
        # The declarations of the names that are gone stay: unused.
        body.append(l if re.match(r"^\s*(?:precise )?\w+ temp_\d+;$", l) else _NAME.sub(lambda t: new.get(t[0], t[0]), l))
    return text[:m.start()] + funcs + text[m.start():m.start(1)] + "\n".join(body) + text[m.end(1):], {"probe blocks": len(blocks), "reads left out": len(gone)}

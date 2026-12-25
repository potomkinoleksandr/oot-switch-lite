"""Compiles a shader in more than one form and keeps the cheapest module (o2n_meshbuild.py and
o2n_shbuild.py).

The forms, each the same results:

- plain: the GLSL as the build made it;
- raw loads one word at a time: uam with O2N_UAM_RAW_SCALAR set (tools/shaders/uam/o2n-uam.patch).
  Since uam ce2cf37fe60d815e an aligned o2nGlobalLoad2/3/4 is one 64- or 128-bit load, which needs
  2 or 4 aligned registers at once. That is fewer instructions, but under a register cap it can spill
  more: Ocarina of Time's mesh shader 0207d3440d0e8dda spills 1504 bytes a thread under its cap of 128
  registers with the wide loads and 1424 without them, the module of the uam before (f285b2e5483e516e)
  byte for byte. Tried only when the source has such loads and the module with wide loads spills;
- hoist: values worked out as soon as their operands are known (o2n_hoist.py), when the caller asks
  for it and the pass changes the text; and that text with raw loads one word at a time, on the
  same condition as above.

A form is kept over the ones before it only when it is cheaper: fewer bytes of local memory a thread
(spills), or as many with fewer registers. Code size does not decide: the wide loads and the plain
order are what the build made before, and stay on a tie.
"""
import re
import struct

import o2n_hoist as ohs

RAW_SCALAR_ENV = "O2N_UAM_RAW_SCALAR"  # the patched uam's switch: one 32-bit load a channel
RAW_VECTOR = re.compile(r"o2nGlobalLoad[234]\s*\(")  # loads uam makes wide (o2n-uam.patch handleLOAD)
COMPUTE = 5  # a DKSH program header's type for a compute program


def module_cost(data):
    """(local memory bytes a thread, registers, code bytes) of a single-program uam module. A compute
    program has its local memory a thread in its header (local_pos_mem_sz + local_neg_mem_sz); a
    graphics program has the scratch memory of a warp (per_warp_scratch_sz), of 32 threads."""
    code = struct.unpack_from("<I", data, 12)[0]
    po = struct.unpack_from("<I", data, 16)[0]
    w = struct.unpack_from("<12I", data, po)
    spill = w[10] + w[11] if w[0] == COMPUTE else w[5] // 32
    return spill, w[2], code


def cheaper(a, b):
    """Whether cost a beats cost b: fewer spill bytes, or as many with fewer registers."""
    return a[:2] < b[:2]


def compile_best(compile, text, hoist=None):
    """(module, text, facts) of the cheapest form of text (the docstring). compile(text, scalar) gives
    the module of text, compiled with O2N_UAM_RAW_SCALAR when scalar is true, or raises ValueError or
    OSError; only the first compile's error goes up, a later form that fails is left out. hoist: None,
    or the functions o2n_hoist.hoist takes apart (o2n_hoist.FUNCTIONS, STAGE_FUNCTIONS). facts:
    "form" kept ("plain", "scalar", "hoist", "hoist scalar"), "tried" [(form, cost)], "hoist" the
    pass's facts (None when not run)."""
    best = []
    facts = {"form": "plain", "tried": [], "hoist": None}

    def consider(form, t, scalar):
        try:
            m = compile(t, scalar)
        except (ValueError, OSError):
            if not best:
                raise
            return None
        c = module_cost(m)
        facts["tried"].append((form, c))
        if not best or cheaper(c, best[0]):
            best[:] = [c, m, t]
            facts["form"] = form
        return c

    def both(form, scalar_form, t):
        c = consider(form, t, False)
        if c is not None and c[0] and RAW_VECTOR.search(t):
            consider(scalar_form, t, True)

    both("plain", "scalar", text)
    if hoist:
        h, hf = ohs.hoist(text, functions=hoist)
        facts["hoist"] = hf
        if h != text:
            both("hoist", "hoist scalar", h)
    return best[1], best[2], facts

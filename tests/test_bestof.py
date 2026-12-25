"""tools/shaders/o2n_bestof.py: a pack's entries with cheaper modules of other builds in their place,
headers kept, and the result checked against include/o2n/nvn_pack.h."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/shaders'))
sys.path.insert(0, str(ROOT / 'tools/host'))
sys.path.insert(0, str(ROOT / 'tests'))
import o2n_bestof as bo  # noqa: E402
import o2n_shpack as sp  # noqa: E402
from test_variants import module  # noqa: E402


def entry(stage, regs, spill, code=0x100, pairs=((0, 3),), flags=0):
    """A pack entry: O2nPackEntry, uniform buffer pairs, padding to 8, then the module."""
    head = bytes([stage, len(pairs), 0, 0, 0, flags, 0, 0]) + b''.join(bytes(p) for p in pairs)
    head += b'\0' * (-len(head) % 8)
    return head + module(regs, spill, code, compute=stage == 5)


def write(path, entries):
    keys = sorted(entries, key=lambda k: int(k, 16))
    sp.write_part(str(path), keys, [entries[k] for k in keys])


K = ['%016x' % (0x1000 * (n + 1)) for n in range(6)]


class BestOf(unittest.TestCase):
    def setUp(self):
        self.base = {K[0]: entry(5, 128, 1424), K[1]: entry(0, 117, 0), K[2]: entry(4, 98, 80),
                     K[3]: entry(5, 188, 0, flags=2), K[4]: entry(0, 64, 0), K[5]: entry(4, 40, 0)}
        self.cand = {K[0]: entry(5, 128, 1296),                  # fewer spills: taken
                     K[1]: entry(0, 112, 0),                     # fewer registers: taken
                     K[2]: entry(4, 98, 80, pairs=((0, 4),)),    # another header: left
                     K[3]: entry(5, 128, 432, flags=2),          # spills where the base did not: left
                     K[4]: entry(0, 64, 0, code=0x80),           # as cheap, less code: taken
                     'ffff000000000000': entry(0, 8, 0)}         # not in the base: not added

    def test_choose(self):
        took, why = bo.choose(self.base, [self.cand])
        self.assertEqual(sorted(took), [K[0], K[1], K[4]])
        self.assertEqual(why, {'header differs': 1, 'not cheaper': 1, 'no candidate': 1})
        # Among candidates the first cheapest wins; a tie keeps the base.
        took, _ = bo.choose(self.base, [{K[5]: entry(4, 40, 0)}, {K[1]: entry(0, 110, 0)}, {K[1]: entry(0, 110, 0)}])
        self.assertEqual({k: n for k, (_e, n) in took.items()}, {K[1]: 1})

    def test_whole_run(self):
        with tempfile.TemporaryDirectory() as d:
            base, cand, out = (os.path.join(d, n) for n in ('base.pack', 'cand.pack', 'best/shaders.fix.pack'))
            write(base, self.base)
            write(cand, self.cand)
            self.assertIsNone(bo.check_pack(base))
            r = subprocess.run([sys.executable, str(ROOT / 'tools/shaders/o2n_bestof.py'), '--base', base,
                                '--out', out, cand], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            got, _ = sp.read_pack(out)
            self.assertEqual(set(got), set(self.base))
            self.assertEqual([k for k in K if got[k] != self.base[k]], [K[0], K[1], K[4]])
            self.assertTrue(all(bo.header(got[k]) == bo.header(self.base[k]) for k in K))
            with open(out + '.txt') as f:
                text = f.read()
            self.assertIn('ms          1       0', text)
            self.assertIn('%s cs      1424 > 1296' % K[0], text)
            self.assertIsNone(bo.check_pack(out))

    def test_check_pack_finds_damage(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'p.pack')
            write(p, self.base)
            with open(p, 'rb') as f:
                good = f.read()
            cases = {
                'magic': b'X' + good[1:],
                'index order': good[:16] + good[32:48] + good[16:32] + good[48:],
                'cut': good[:-8],
            }
            # A module's magic in the first entry.
            off = int.from_bytes(good[16 + 8:16 + 12], 'little')
            at = off + len(bo.header(self.base[K[0]]))
            cases['module'] = good[:at] + b'XXXX' + good[at + 4:]
            for name, data in cases.items():
                with self.subTest(name):
                    with open(p, 'wb') as f:
                        f.write(data)
                    self.assertIsNotNone(bo.check_pack(p))

    def test_header_sizes_from_nvn_pack_h(self):
        self.assertEqual(bo.pack_h(), {'magic': b'O2NSHPK1', 'max': 1 << 20, 'header': 16, 'index': 16,
                                       'entry': 8, 'c2tex': 6})


if __name__ == '__main__':
    unittest.main()

"""tools/shaders/o2n_variants.py: a shader compiled in more than one form (raw loads one word at a time,
hoist), the cheapest module kept, in o2n_meshbuild.py and o2n_shbuild.py."""
from pathlib import Path
import os
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/shaders'))
sys.path.insert(0, str(ROOT / 'tests'))
import o2n_hoist as oh  # noqa: E402
import o2n_variants as ov  # noqa: E402
from test_hoist import shader  # noqa: E402


def module(regs, spill, code=0x100, compute=True):
    """A single-program DKSH module with this header: spill bytes a thread (a compute program's local
    memory, a graphics program's scratch a warp of 32 threads)."""
    po = 0x20
    w = [5 if compute else 1, 0, regs, 0, 0, 2048 if compute else spill * 32, 32, 1, 1, 0,
         spill if compute else 0, 0]
    ctl = struct.pack('<6I', 0x48534B44, 24, 0x100, code, po, 1).ljust(po, b'\0') + struct.pack('<12I', *w)
    return ctl.ljust(0x100, b'\0') + b'\0' * code


class Cost(unittest.TestCase):
    def test_compute_and_graphics(self):
        self.assertEqual(ov.module_cost(module(128, 1424, 0x200)), (1424, 128, 0x200))
        self.assertEqual(ov.module_cost(module(98, 80, compute=False)), (80, 98, 0x100))

    def test_cheaper_is_spill_then_registers(self):
        self.assertTrue(ov.cheaper((0, 200, 9), (16, 100, 1)))
        self.assertTrue(ov.cheaper((16, 99, 9), (16, 100, 1)))
        self.assertFalse(ov.cheaper((16, 100, 1), (16, 100, 9)))  # code size does not decide


RAW = 'uvec4 v = o2nGlobalLoad4(a);\n'


class CompileBest(unittest.TestCase):
    def run_best(self, costs, text, hoist=None, fail=()):
        """compile_best with modules of the given (regs, spill) by (form text, scalar)."""
        calls = []

        def comp(t, scalar):
            calls.append((t, scalar))
            if (t, scalar) in fail:
                raise ValueError('uam failed')
            r, s = costs[(t, scalar)]
            return module(r, s)
        m, t, facts = ov.compile_best(comp, text, hoist)
        return m, t, facts, calls

    def test_no_spills_no_other_form(self):
        _m, t, facts, calls = self.run_best({(RAW, False): (100, 0)}, RAW)
        self.assertEqual((t, facts['form'], len(calls)), (RAW, 'plain', 1))

    def test_scalar_kept_when_it_spills_less(self):
        _m, t, facts, calls = self.run_best({(RAW, False): (128, 1504), (RAW, True): (128, 1424)}, RAW)
        self.assertEqual(facts['form'], 'scalar')
        self.assertEqual(calls, [(RAW, False), (RAW, True)])
        self.assertEqual(ov.module_cost(_m)[0], 1424)

    def test_scalar_left_on_a_tie(self):
        _m, _t, facts, _calls = self.run_best({(RAW, False): (128, 96), (RAW, True): (128, 96)}, RAW)
        self.assertEqual(facts['form'], 'plain')

    def test_no_raw_loads_no_scalar_form(self):
        text = 'float x = 1.0;\n'
        _m, _t, facts, calls = self.run_best({(text, False): (128, 700)}, text)
        self.assertEqual((facts['form'], len(calls)), ('plain', 1))

    def test_hoist_forms(self):
        g = shader().replace('void o2n_mesh_body()', 'void main_body()') \
            .replace('o2n_mesh_body();', 'main_body();')
        g = g.replace('uint gmem_vec[3];', 'uint gmem_vec[3];\nuvec2 a;')
        g = g.replace('    temp_1 = int(gl_LocalInvocationID.x) * 512;',
                      '    temp_1 = int(gl_LocalInvocationID.x) * 512;\n    ' + RAW.strip())
        h, _f = oh.hoist(g, functions=('main_body',))
        self.assertNotEqual(h, g)
        costs = {(g, False): (128, 752), (g, True): (128, 688), (h, False): (128, 112), (h, True): (128, 96)}
        _m, t, facts, calls = self.run_best(costs, g, hoist=('main_body',))
        self.assertEqual((t, facts['form']), (h, 'hoist scalar'))
        self.assertEqual([f for f, _c in facts['tried']], ['plain', 'scalar', 'hoist', 'hoist scalar'])
        # A form that fails is left out; the first one's error goes up.
        _m, t, facts, _calls = self.run_best(costs, g, hoist=('main_body',), fail={(h, True)})
        self.assertEqual(facts['form'], 'hoist')
        with self.assertRaises(ValueError):
            self.run_best(costs, g, fail={(g, False)})

    def test_hoist_of_a_main_body(self):
        """The other stages' body is main() (o2n_hoist.STAGE_FUNCTIONS): taken apart and verified."""
        g = shader().replace('void main()\n{\n    o2n_mesh_body();\n}\n', '') \
            .replace('void o2n_mesh_body()', 'void main()')
        h, facts = oh.hoist(g, functions=oh.STAGE_FUNCTIONS)
        self.assertNotEqual(h, g)
        self.assertEqual(facts['refused'], 0)
        self.assertLess(facts['alive'][1], facts['alive'][0])
        self.assertEqual(oh.hoist(g)[0], g)  # the mesh wrappers' functions only by default


class ShBuild(unittest.TestCase):
    """o2n_shbuild.py: the shaders line's one-probe and hoist, and the forms its Compiler keeps."""

    def compiler(self, td, **kw):
        import types
        from unittest import mock
        import o2n_shbuild as sb
        for d in ('glsl', 'dksh', 'comp', 'tmp'):
            os.makedirs(os.path.join(td, d), exist_ok=True)
        opts = types.SimpleNamespace(work=td, uam='/bin/true', mem=1 << 30, timeout=60,
                                     tools={'uam': 'a' * 16, 'uam_id': ''}, maxregs={},
                                     **dict(dict(fast=False, flat_raw=False, one_probe=False, hoist=False), **kw))
        with mock.patch.object(sb, 'uam_has', return_value=True):
            return sb, sb.Compiler(opts)

    def test_profile_switches(self):
        import o2n_shbuild as sb
        with tempfile.TemporaryDirectory() as td:
            Path(td, 'shaders.ini').write_text('shaders = fast flat-raw one-probe hoist\n')
            self.assertEqual(sb.profile_build(td)['shaders'], 'fast flat-raw one-probe hoist')

    def test_one_probe_for_vertex_shaders(self):
        from test_mesh_probe import shader as probe_shader
        vs = probe_shader().replace('void o2n_mesh_body()', 'void main()').replace('void main()\n{\n}\n', '')
        with tempfile.TemporaryDirectory() as td:
            _sb, c = self.compiler(td, one_probe=True)
            self.assertEqual(c.prepare_glsl('vs', vs.encode()).decode().count('LoadMultiRawV4('), 3)
            self.assertEqual(c.prepare_glsl('ps', vs.encode()).decode().count('LoadMultiRawV4('), 24)

    def test_reuse_follows_hoist_and_raw_loads(self):
        import hashlib
        import json
        key, job = '0123456789abcdef', {'key': '0123456789abcdef', 'stage': 'cs'}
        for text, flags, hoist, reused in ((b'void main() {}\n', {}, False, True),
                                           (b'void main() {}\n', {}, True, False),
                                           (RAW.encode(), {}, False, False),
                                           (RAW.encode(), {'raw_scalar': True}, False, True)):
            with tempfile.TemporaryDirectory() as td:
                sb, c = self.compiler(td, hoist=hoist)
                Path(td, 'glsl', key + '.glsl').write_bytes(text)
                Path(td, 'dksh', key + '.dksh').write_bytes(b'DKSHxxxx')
                memo = dict({'glsl': hashlib.sha1(text).hexdigest(), 'uam': 'a' * 16, 'rc': 0, 'err': '',
                             'secs': 0.1, 'note': ''}, **flags)
                Path(td, 'comp', key + '.json').write_text(json.dumps(memo))
                with self.subTest(text=text, flags=flags, hoist=hoist):
                    self.assertEqual(c.reused(job) is not None, reused)

    def test_cheapest_replaces_the_module(self):
        with tempfile.TemporaryDirectory() as td:
            _sb, c = self.compiler(td)
            dst = os.path.join(td, 'dksh', 'k.dksh')
            open(dst, 'wb').write(module(128, 1504))
            runs = []

            def run(st, out, src, cap=0, fast=False, scalar=False):
                runs.append((st, cap, fast, scalar))
                open(out, 'wb').write(module(128, 1424 if scalar else 1504))
                return 0, ''
            c.run = run
            self.assertEqual(c.cheapest('k', 'cs', dst, RAW.encode(), 128, True), 'scalar')
            self.assertEqual(runs, [('cs', 128, True, True)])
            self.assertEqual(ov.module_cost(open(dst, 'rb').read())[0], 1424)
            self.assertEqual(os.listdir(os.path.join(td, 'tmp')), [])
            self.assertEqual(c.cheapest('k', 'cs', dst, b'float x;\n', 128, True), 'plain')


if __name__ == '__main__':
    unittest.main()

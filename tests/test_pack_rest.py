"""memory_pack_rest's rule (o2n/packrest.h), under sanitizers."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which('cc'), 'host C compiler required')
class PackRest(unittest.TestCase):
    def test_rests_while_enough_is_free(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'pack_rest'
            subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror',
                            '-fsanitize=address,undefined','-fno-omit-frame-pointer',
                            '-I',str(ROOT/'include'),str(ROOT/'tests/pack_rest.c'),'-o',str(binary)],
                           check=True)
            result=subprocess.run([str(binary)],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            self.assertIn('pack rest passed',result.stdout)


if __name__=='__main__':unittest.main()

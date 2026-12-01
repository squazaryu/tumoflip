"""Asset generator: identical immutable frames share bytes, not public Icon identity."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]


class IconFramePoolTests(unittest.TestCase):
    def test_repeated_frames_preserve_order_rate_symbols_and_decoded_byte_inputs(self):
        sys.path.insert(0, str(ROOT / 'scripts'))
        self.addCleanup(lambda: sys.path.remove(str(ROOT / 'scripts')))
        spec = importlib.util.spec_from_file_location('asset_frame_pool_fixture', ROOT / 'scripts/assets.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory(prefix='icon-pool-') as directory:
            work = Path(directory)
            source, output = work / 'icons', work / 'out'
            (source / 'Test_8x1').mkdir(parents=True)
            output.mkdir()
            for path in (source/'Repeat_8x1.png', source/'Unique_8x1.png', source/'Test_8x1/frame_01.png', source/'Test_8x1/frame_02.png'):
                path.touch()
            (source/'Test_8x1/frame_rate').write_text('7')
            def convert(_, path):
                return 8, 1, '{0x00,0x00,}' if Path(path).name.startswith('Unique') else '{0x00,0xff,}'
            with patch.object(module.Main, '_icon2header', convert):
                self.assertEqual(module.Main(no_exit=True)(['icons', str(source), str(output)]), 0)
            generated = (output/'assets_icons.c').read_text()
            self.assertEqual(generated.count('{0x00,0xff,}'), 1)
            self.assertEqual(generated.count('const Icon '), 3)
            (work/'gui').mkdir()
            (work/'gui/icon.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct Icon Icon;\n')
            (work/'gui/icon_i.h').write_text('#pragma once\n#include "icon.h"\nstruct Icon{unsigned width,height,frame_count,frame_rate;const uint8_t*const*frames;};\n')
            (work/'main.c').write_text(r'''
#include <assert.h>
#include <gui/icon_i.h>
#include "assets_icons.h"
int main(void){
 assert(A_Test_8x1.width==8&&A_Test_8x1.height==1&&A_Test_8x1.frame_count==2&&A_Test_8x1.frame_rate==7);
 assert(A_Test_8x1.frames[0]==A_Test_8x1.frames[1]);
 assert(A_Test_8x1.frames[0]==I_Repeat_8x1.frames[0]);
 assert(I_Repeat_8x1.frames[0]!=I_Unique_8x1.frames[0]);
 assert(I_Repeat_8x1.frames[0][0]==0&&I_Repeat_8x1.frames[0][1]==255);
 assert(&I_Repeat_8x1!=&I_Unique_8x1);return 0;
}
''')
            subprocess.run(['cc','-std=c11','-Wall','-Werror','-fsanitize=address,undefined',
                            '-I',str(work),'-I',str(output),str(output/'assets_icons.c'),str(work/'main.c'),
                            '-o',str(work/'test')],check=True,capture_output=True,text=True)
            subprocess.run([str(work/'test')],check=True,capture_output=True,text=True)
            first = (output/'assets_icons.c').read_bytes()
            with patch.object(module.Main, '_icon2header', convert):
                self.assertEqual(module.Main(no_exit=True)(['icons',str(source),str(output)]),0)
            self.assertEqual(first,(output/'assets_icons.c').read_bytes())


if __name__ == '__main__':
    unittest.main()

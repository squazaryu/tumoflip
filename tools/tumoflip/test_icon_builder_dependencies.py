"""Incremental icon builds must notice changes to their Python generator."""
from pathlib import Path
import ast
import unittest

ROOT = Path(__file__).resolve().parents[2]


class IconBuilderDependencyTests(unittest.TestCase):
    def test_actual_emitter_tracks_compiler_and_encoder_without_changing_image_sources(self):
        text = (ROOT / 'scripts/fbt_tools/fbt_assets.py').read_text()
        tree = ast.parse(text)
        node = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == '_icons_emitter')
        scope = {}
        exec(compile(ast.Module(body=[node], type_ignores=[]), '<actual-icons-emitter>', 'exec'), scope)
        class Target:
            def File(self, value): return 'out/' + value
        class Environment(dict):
            def __init__(self): super().__init__(ICON_SRC_DIR='icons'); self.dependencies=[]
            def GlobRecursive(self, pattern, path): return [pattern]
            def subst(self, value): return value.replace('${ICON_FILE_NAME}', 'assets_icons').replace('${ASSETS_COMPILER}', 'scripts/assets.py').replace('${FBT_SCRIPT_DIR}', 'scripts')
            def File(self, path): return self.subst(path)
            def Depends(self, target, sources): self.dependencies.extend(sources)
        env = Environment()
        target, sources = scope['_icons_emitter']([Target()], None, env)
        self.assertEqual(target, ['out/assets_icons.c', 'out/assets_icons.h'])
        self.assertEqual(sources, ['*.png', '**/frame_rate'])
        self.assertIn('scripts/assets.py', env.dependencies)
        self.assertIn('scripts/flipper/assets/icon.py', env.dependencies)


if __name__ == '__main__': unittest.main()

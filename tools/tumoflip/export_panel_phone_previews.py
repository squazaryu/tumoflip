"""Export native-rendered, synthetic 128x64 panels as phone preview assets.

Input must be the output of render_desktop_panel_native; this does not draw
replacement fonts or read a connected device. No files are removed.
"""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image


def export(source, destination):
    source, destination = Path(source), Path(destination)
    files = sorted(source.glob('91-asset-*.pgm'))
    if len(files) != 40:
        raise ValueError('Expected the complete 40-frame native position/count matrix')
    destination.mkdir(parents=True, exist_ok=True)
    rows = []
    for path in files:
        name = 'panel-' + path.stem.removeprefix('91-asset-') + '.png'
        with Image.open(path) as frame:
            if frame.size != (128, 64):
                raise ValueError('Input is not a native 128x64 framebuffer')
            target = destination / name
            frame.convert('RGB').save(target)
        rows.append({'file': name, 'sha256': hashlib.sha256(target.read_bytes()).hexdigest()})
    evidence = json.loads((source / 'evidence.json').read_text())
    (destination / 'provenance.json').write_text(json.dumps({
        'schema': 1, 'source': 'squazaryu/tumoflip native Desktop Panel C',
        'generator': 'tools/tumoflip/export_panel_phone_previews.py',
        'generated_c_sha256': evidence['generated_c_sha256'],
        'data': 'synthetic examples, not live device measurements',
        'fonts_icons': 'stock repository U8g2 fonts and Flipper GUI icons; original attribution retained',
        'frames': rows,
    }, indent=2) + '\n')
    return len(rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    print('Exported', export(args.source, args.destination), 'native phone previews')

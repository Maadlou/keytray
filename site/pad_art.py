import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parent
day = [f'face-t-{key}' for key in range(1, 13)]
alternate = ['face-t-4c', *[f'face-n-{key}' for key in range(7, 11)]]
lit = [('lit-named-' if key in (1, 2, 11, 12) else 'lit-') + str(key) for key in range(1, 13)]

with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    source = shutil.copyfile(root.parent / 'design/Creator Micro.ink', folder / 'source.ink')
    cli = ['/Applications/Ink.app/Contents/MacOS/ink-cli', source, '-p', 'parts']
    for layer in day + alternate + lit + ['art-plate', 'art-plate-lit']:
        cli.extend(['-c', f'.export {folder}/{layer}.png {layer} --scale 1'])
    subprocess.run(cli, check=True)
    for name, layers in [('faces', day + alternate), ('night', lit)]:
        atlas = Image.new('RGB', (1024, 256 * ((len(layers) + 3) // 4)))
        for index, layer in enumerate(layers):
            face = Image.open(folder / f'{layer}.png').convert('RGB').resize((256, 256))
            atlas.paste(face, (index % 4 * 256, index // 4 * 256))
        atlas.save(root / f'art/{name}.webp', quality=96)
    for layer in ['art-plate', 'art-plate-lit']:
        Image.open(folder / f'{layer}.png').save(root / f'art/{layer}.webp', quality=94)

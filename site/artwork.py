import json
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from PIL import Image, ImageChops

root = Path(__file__).resolve().parent
art = root / 'art'
art.mkdir(exist_ok=True)
ink = '/Applications/Ink.app/Contents/MacOS/ink-cli'
editor = 'copy-ea51e1f328d98465'
phone = 'frame-e3280ce962f43784'
light = 'rectangle-1b3403ec8b348cd3'
alternate = 'rectangle-94b887e164ee4be1'
agent = 'rectangle-bc76e6cf9f5940a0'
before = 'rectangle-f0e0455cabc12f81'

with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    source = shutil.copyfile(root.parent / 'design/Creator Micro.ink', folder / 'source.ink')
    cli = [ink, source, '-p', 'Landing page']
    caps = json.loads(subprocess.check_output(cli + ['-c', '''JSON.stringify(['bx-hero','bx-close'].map(id =>
        Get(id).children.map(child=>Get(child)).filter(node=>node.name.startsWith('Cap '))
        .map(node=>[node.id,node.name.slice(4),node.x+node.width/2,node.y+node.height/2,node.width])))''']))
    commands = []

    def export(name, layer, scale=2):
        commands.extend(['-c', f'.export {folder}/{name}.png {layer} --scale {scale}'])

    floats = {}
    for group, nodes in zip(['hero', 'end'], caps):
        floats[group] = []
        for index, (layer, name, left, top, width) in enumerate(nodes):
            if name.startswith('t-'):
                key = int(name[2:].strip('c'))
                commands.extend(['-c', f'''{{ const node=Get('{layer}'), fill=node.appearance.fills[0], model=fill.source.model;
                    Update(node.id, {{rotation:0, appearance:{{effects:[], fills:[{{...fill,source:{{...fill.source,model:{{...model,camera:{{...model.camera,pitch:89,yaw:0}}}}}}}}]}}}}) }}'''])
                export(f'key-{key}', layer, 2.5)
            else:
                label = f'{group}-{index}'
                commands.extend(['-c', f'''{{const node=Get('{layer}'); Update(node.id,{{appearance:{{...node.appearance,effects:[]}}}})}}'''])
                export(label, layer)
                floats[group].append([label, round(left), round(top), round(width)])
    (art / 'floats.json').write_text(json.dumps(floats))
    commands.extend(['-c', f'.export {folder}/lid.svg frame-e1435a5e89355a24'])
    export('icon', 'rectangle-f316088c679e99ba', 4)
    export('editor', editor, 1.5)
    export('mobile', phone, 2.5)
    for layer in [alternate, before]:
        commands.extend(['-c', f'Update("{layer}",{{opacity:1}})'])
    export('light', light, 1.5)
    export('alternate', alternate, 1.5)
    export('before', before, 1.5)
    export('lift', agent, 1.5)
    commands.extend(['-c', f'''{{const node=Get('{agent}'), fill=node.appearance.fills[0], model=fill.source.model;
        Update(node.id, {{appearance:{{fills:[{{...fill,source:{{...fill.source,model:{{...model,poses:[]}}}}}}]}}}}) }}'''])
    export('after', agent, 1.5)
    subprocess.run(cli + commands, check=True)
    drawing = re.sub(' id="[^"]*"', '', (folder / 'lid.svg').read_text())
    (art / 'lid.svg').write_text(drawing.replace('<svg ', '<svg class="drawing-pad" aria-hidden="true" ', 1))
    for file in folder.glob('*.png'):
        image = Image.open(file).convert('RGBA')
        if file.stem == 'icon':
            image.save(art / file.name)
        elif file.stem == 'light':
            other = Image.open(folder / 'alternate.png').convert('RGBA')
            mask = ImageChops.difference(image, other).convert('RGB').convert('L').point(lambda value: min(255, value * 36))
            image.save(art / 'light.webp', quality=94)
            image.putalpha(ImageChops.multiply(mask, image.getchannel('A')))
            image.save(art / 'edge.webp', quality=95)
        elif file.stem != 'alternate':
            image.save(art / (file.stem + '.webp'), quality=93)

for style, weight in [('Regular', 400), ('Medium', 500), ('SemiBold', 600)]:
    font = TTFont(Path.home() / f'Library/Fonts/Geist-{style}.otf')
    subsetter = subset.Subsetter(subset.Options(layout_features=['*']))
    subsetter.populate(unicodes=[*range(32, 256), *range(0x2000, 0x2070), 0x2197])
    subsetter.subset(font)
    font.flavor = 'woff2'
    font.save(art / f'geist-{weight}.woff2')

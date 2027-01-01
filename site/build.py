import json
import re
import shutil
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parent
design = root.parent / 'design'
output = root / 'dist'
art = root / 'art'
output.mkdir(exist_ok=True)
for stale in [*output.glob('shared-*.js'), output / 'editor.mp4', output / 'mobile.mp4']:
    stale.unlink(missing_ok=True)
for source in art.iterdir():
    if source.suffix in {'.webp', '.png', '.woff2'}:
        shutil.copyfile(source, output / source.name)
shutil.copyfile(design / 'model/creator-micro.glb', output / 'creator-micro.glb')
for name in ['oreo-classic.wav', 'og.jpg', 'og.mp4']:
    shutil.copyfile(art / name, output / name)
shutil.copyfile(root.parent / 'assets/fonts/Geist-LICENSE.txt', output / 'Geist-LICENSE.txt')
shutil.copyfile(design / 'ink-box/node_modules/three/LICENSE', output / 'three-LICENSE.txt')
shutil.copyfile(root / 'main.js', output / 'main.js')
subprocess.run([design / 'ink-box/node_modules/.bin/esbuild', 'ink-box/ink-box.js', 'leaflet/leaflet.js', 'pads=../site/pads.js',
                '--bundle', '--minify', '--format=esm', '--target=safari16', '--splitting', '--outbase=.',
                f'--alias:three={design}/ink-box/node_modules/three',
                '--chunk-names=shared-[hash]', f'--outdir={output}'], cwd=design, check=True)

def fragment(name):
    raw = (design / name / 'page.html').read_text()
    return raw.split('<body>')[1].split('<script>')[0]

def styles(name, first, last):
    css = (design / name / 'page.html').read_text().split('<style>')[1].split('</style>')[0]
    return css[css.index(first):css.index(last)]

def vector(file):
    return re.sub(r'(\d+\.\d\d)\d+', r'\1', file.read_text())

layouts = fragment('ink-box').replace('<section>', '<section id="layouts" class="wrap">')
for number in range(1, 5):
    svg = vector(design / f'ink-box/lids/{number}.svg')
    svg = re.sub(r' id="[^"]*"', '', svg)
    svg = re.sub(r'<rect x="0" y="0" width="300" height="300"[^>]*/>', '', svg, count=1)
    layouts = layouts.replace(f'<!--LID{number}-->', svg.replace('<svg ', '<svg class="drawing" aria-hidden="true" ', 1))

leaflet = fragment('leaflet').replace('<section>', '<section id="setup" class="wrap">')
pages = []
steps = ['Plug it in. Keep your fingers off the roller. Holding it down while connecting erases the pad.',
         'Choose your keys. Keep your layout, start with a preset or ask your AI.',
         'Press Put on pad. Keytray backs up your old setup first.']
for step, text in enumerate(steps, 1):
    pages.append(f'''<li><picture><source media="(max-width:720px)" srcset="phone-{step}.svg" width="342" height="588">
        <img src="wide-{step}.svg" loading="lazy" width="400" height="588" alt="{text}"></picture></li>''')
for size in ['wide', 'phone']:
    for side in ['1', '2', '3', 'cover', 'flap']:
        (output / f'{size}-{side}.svg').write_text(vector(design / f'leaflet/pages/leaf-{size}-{side}.svg'))
leaflet = leaflet.replace('<!--PAGES-->', ''.join(pages)).replace('aria-label="Leaflet"', 'aria-label="Fold or unfold the setup leaflet" hidden')

parts = [styles('ink-box', '.shelf{', '@media (max-width:900px)'), styles('leaflet', '.leaflet{', '@media (max-width:1100px)')]
(output / 'styles.css').write_text('\n'.join(parts + [(root / 'styles.css').read_text()]))

html = (root / 'index.html').read_text()
html = html.replace('{{lid}}', (art / 'lid.svg').read_text())
html = re.sub(r'<(rect|ellipse|path) ', r'<\1 pathLength="1" ', html)
html = html.replace('{{layouts}}', layouts).replace('{{leaflet}}', leaflet)
html = html.replace('{{download}}', 'https://github.com/Maadlou/keytray/releases/latest/download/Keytray-macOS-arm64.dmg')
html = html.replace('{{brand}}', '<a class="brand" href="#top"><img src="icon.png" width="48" height="48" alt="">Keytray</a>')
for group, items in json.loads((art / 'floats.json').read_text()).items():
    floats = []
    for index, (name, left, top, width) in enumerate(items):
        loading = 'lazy' if group == 'end' else 'eager'
        floats.append(f'<img src="{name}.webp" class="{name}" loading="{loading}" alt="" style="--left:{left};--top:{top};--size:{width};--order:{index}">')
    html = html.replace('{{' + group + '}}', ''.join(floats))
keys = []
slots = [1, 2, *range(4, 12), 13, 14]
for index, key in enumerate([1, 7, 12, 5, 10, 3, 8, 11, 6, 4, 9, 2]):
    slot = slots[key - 1]
    left, top = 25 + slot % 4 * 100 / 6, 25 + slot // 4 * 100 / 6
    keys.append(f'<button class="cap" data-key="{key}" aria-label="Press key {key}" style="left:{left:.3f}%;top:{top:.3f}%;--order:{index};--turn:{-1 if index%2 else 1}"><img alt="" src="key-{key}.webp"></button>')
(output / 'index.html').write_text(html.replace('{{keys}}', ''.join(keys)))

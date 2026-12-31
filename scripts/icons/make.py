# /// script
# dependencies = ["fonttools", "skia-pathops"]
# ///
"""Builds assets/fonts/Keytray-Icons.ttf (Phosphor, plus the 30 pictures printed on the caps) and src/icons.blood.

Run: uv run scripts/icons/make.py"""
import json, re, subprocess, pathlib
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import parse_path
import pathops
here = pathlib.Path(__file__).parent; app = here.parent.parent
GROUPS = {
 'Printed on caps': [],
 'Arrows': 'arrow-up arrow-down arrow-left arrow-right arrow-clockwise arrow-counter-clockwise arrow-line-down arrow-line-up arrow-square-out arrows-out arrows-in arrows-clockwise arrow-fat-up arrow-bend-up-left arrow-bend-up-right swap shuffle repeat caret-up caret-down caret-left caret-right'.split(),
 'Layout': 'rows columns grid-four selection-all frame-corners dots-nine corners-out corners-in layout sidebar-simple square-split-horizontal square-split-vertical stack stack-plus stack-minus flip-horizontal flip-vertical ruler grid-nine bounding-box'.split(),
 'Edit': 'plus minus x check plus-square minus-square pencil-simple eraser trash copy clipboard-text scissors link-break link lock-simple lock-simple-open eyedropper palette paint-bucket paint-brush magic-wand text-t text-b text-italic text-underline text-aa magnifying-glass magnifying-glass-plus magnifying-glass-minus funnel sliders-horizontal list list-bullets dots-three dots-six-vertical cursor hand hand-pointing'.split(),
 'Media': 'play pause skip-forward skip-back stop record speaker-high speaker-low speaker-slash speaker-x microphone microphone-slash music-notes camera video-camera video-camera-slash image film-strip screencast headphones broadcast'.split(),
 'Mac': 'command option control keyboard app-window browser browsers terminal-window desktop monitor laptop sun sun-dim moon power lock-key bell bell-slash wifi-high battery-high usb gear gear-six folder folder-open file file-text files archive house magnifying-glass cloud cloud-arrow-up download-simple upload-simple floppy-disk printer squares-four tabs shield-check'.split(),
 'Talk': 'chat-circle chat-circle-dots chats-circle envelope-simple paper-plane-tilt phone phone-slash hash at user users smiley thumbs-up hand-waving calendar-blank clock timer alarm'.split(),
 'Things': 'star heart fire lightning lightbulb rocket sparkle robot brain code brackets-curly git-branch git-commit git-merge git-pull-request bug database globe globe-simple map-pin shopping-cart credit-card book-open bookmark-simple tag flag trophy game-controller coffee airplane car graduation-cap note notebook newspaper chart-bar chart-line cube diamonds-four shapes component puzzle-piece plug plugs-connected toolbox wrench'.split(),
 'Signs': 'info question warning warning-circle check-circle x-circle prohibit eye eye-slash clock-counter-clockwise circle square circle-half number-one number-two number-three number-four spiral circles-three-plus drop waves rainbow snowflake keyhole'.split(),
}
css = (here/'style.css').read_text()
code = {m[1]: int(m[2], 16) for m in re.finditer(r'\.ph\.ph-([a-z0-9-]+):before \{\s*content: "\\([0-9a-f]+)"', css)}
missing = [n for g in GROUPS.values() for n in g if n not in code]
for g in GROUPS: GROUPS[g] = [n for n in dict.fromkeys(GROUPS[g]) if n in code]
print('not in Phosphor, left out:', missing)
# The drawings live in the Ink scripts; read them from there so there is one source.
lib = (app/'design/ink/lib.js').read_text()
js = 'const Icon=0;' + re.search(r"const PRINTED = .*?\n", lib)[0] + re.search(r"const FIG = \{.*?\n\};\n", lib, re.S)[0] + 'console.log(JSON.stringify({PRINTED,FIG}))'
d = json.loads(subprocess.run(['node', '-e', js], capture_output=True, text=True, check=True).stdout)
names = {k: n for k, n, _ in d['PRINTED']}
opt = subset.Options(); opt.layout_features = []; opt.name_IDs = ['*']; opt.notdef_outline = True
font = TTFont(here/'Phosphor.ttf'); s = subset.Subsetter(opt)
s.populate(unicodes=[code[n] for g in GROUPS.values() for n in g]); s.subset(font)
upm = font['head'].unitsPerEm; asc = font['hhea'].ascent; desc = font['hhea'].descent
g0 = font['glyf'][font.getBestCmap()[code['square']]]; g0.recalcBounds(font['glyf'])
cx, cy = (g0.xMin+g0.xMax)/2, (g0.yMin+g0.yMax)/2; k = (g0.xMax-g0.xMin)/92  # the printed square is 86 wide plus its line
print('em', upm, asc, desc, 'square', g0.xMin, g0.yMin, g0.xMax, g0.yMax)
W = 6
def path(d_, stroke):
    p = pathops.Path(); parse_path(d_, p.getPen())
    if stroke: p.stroke(W, pathops.LineCap.BUTT_CAP, pathops.LineJoin.MITER_JOIN, 4); 
    return p
def mark():
    s_=34; o=[]
    def seg(X,Y,r):
        x,y=X*s_-34,Y*s_-51; r=[v*s_/2 for v in r]; K=.5523
        return (f'M{x+r[0]} {y} L{x+s_-r[1]} {y} C{x+s_-r[1]*(1-K)} {y} {x+s_} {y+r[1]*(1-K)} {x+s_} {y+r[1]} L{x+s_} {y+s_-r[2]} C{x+s_} {y+s_-r[2]*(1-K)} {x+s_-r[2]*(1-K)} {y+s_} {x+s_-r[2]} {y+s_} L{x+r[3]} {y+s_} C{x+r[3]*(1-K)} {y+s_} {x} {y+s_-r[3]*(1-K)} {x} {y+s_-r[3]} L{x} {y+r[0]} C{x} {y+r[0]*(1-K)} {x+r[0]*(1-K)} {y} {x+r[0]} {y} Z')
    return ' '.join([seg(0,0,[1,0,0,1]),seg(1,0,[0,1,1,0]),seg(0,1,[1,0,0,1]),seg(1,1,[1,1,1,1]),seg(0,2,[1,0,1,1])])
d['FIG']['mark'] = [mark()]
order = font.getGlyphOrder(); cmaps = [t for t in font['cmap'].tables if t.isUnicode()]; cap = {}
for i, key in enumerate(names):
    a = d['FIG'][key]; out = path(a[0], True)
    parts = [out] + ([path(a[1], False)] if len(a) > 1 and a[1] else [])
    res = pathops.Path(); pathops.union([c for p in parts for c in p.contours], res.getPen()) if False else None
    res = pathops.op(parts[0], parts[1], pathops.PathOp.UNION) if len(parts) > 1 else pathops.simplify(parts[0]) or parts[0]
    if res is None: res = parts[0]
    pen = TTGlyphPen(None); res.draw(TransformPen(Cu2QuPen(pen, .6, reverse_direction=True), (k, 0, 0, -k, cx, cy)))
    g = 'cap.' + key; u = 0xF500 + i; cap['cap-' + key] = u
    font['glyf'][g] = pen.glyph(); font['hmtx'][g] = (upm, 0); font['glyf'][g].recalcBounds(font['glyf'])
    for t in cmaps: t.cmap[u] = g
# Phosphor leaves these 0, and macOS then draws every icon too far left.
for g in font.getGlyphOrder(): font['hmtx'][g] = (font['hmtx'][g][0], getattr(font['glyf'][g], 'xMin', 0) or 0)
GROUPS['Printed on caps'] = list(cap); code |= cap
for r in font['name'].names:
    if r.nameID in (1, 4, 6, 16): r.string = 'Keytray-Icons' if r.nameID == 6 else 'Keytray Icons'
font.save(app/'assets/fonts/Keytray-Icons.ttf')
esc = lambda u: chr(u)
b = ['/// Icon names and their characters in `assets/fonts/Keytray-Icons.ttf`. Made by scripts/icons/make.py; do not edit.', 'namespace keytray', '',
 '/// The character for an icon, or a small circle when there is no icon called `name`. `cap-*` are the pictures printed on the caps.',
 'pub fn icon_char(name: str) -> str {', '    match name {']
seen = set()
for g in GROUPS.values():
    for n in g:
        if n in seen: continue
        seen.add(n); b.append(f'        "{n}" => "\\u{{{code[n]:x}}}"')
b += [f'        _ => "\\u{{{code["circle"]:x}}}"', '    }', '}', '', '/// Whether `icon_char` knows `name`.', 'pub fn icon_exists(name: str) -> bool { icon_char(name) != icon_char("") || name == "circle" }', '',
 'pub struct IconGroup { pub name: str, pub icons: Vec<str> }', '', '/// Every icon, for the picker.', 'pub fn icon_groups() -> Vec<IconGroup> {', '    [']
for g, ns in GROUPS.items(): b.append(f'        IconGroup {{ name: "{g}", icons: [' + ', '.join(f'"{n}"' for n in ns) + '] },')
b += ['    ]', '}', '', '/// What a printed cap picture is called, or empty.', 'pub fn printed_name(icon: str) -> str {', '    match icon {'] + [f'        "cap-{k_}" => "{n}"' for k_, n in names.items()] + ['        _ => ""', '    }', '}', '']
(app/'src/icons.blood').write_text('\n'.join(b))
(app/'assets/icons.txt').write_text('\n'.join(f'{n} {code[n]:x}' for n in seen) + '\n')
print(len(seen), 'icons')

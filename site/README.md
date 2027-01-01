# Keytray landing page

The source of [keytray.maadlou.com](https://keytray.maadlou.com). You need Python 3 and [Bun](https://bun.sh). From the root of the repo:

```sh
(cd design/ink-box && bun install --frozen-lockfile)
python3 site/build.py
```

This assembles the static page in `site/dist` from the source templates, exported artwork, and the two working 3D prototypes in `design/`. No framework or server is needed on the host.

For local testing, serve `site/dist` over HTTP, not `file:`. Check both sides of the 720px breakpoint. Drag the three pads, turn both dials, press keys, switch layers with the smiley, and try a shortcut in the editor. The previews use one shared `design/model/creator-micro.glb` asset and separate scene state. Nothing is sent to hardware. Hover or focus the Ink box, change the edge lighting, and click the leaflet or press Enter. Without WebGL 2 the illustrations stay readable and the Ink link still works.

For production, deploy **only** `site/dist` to Vercel project `maadlous-projects/keytray` with `vercel deploy --prod --cwd site/dist --scope maadlous-projects` after confirming the project link. Cloudflare DNS points `keytray.maadlou.com` at that project. The main portfolio is a different project.

The Mac buttons download `Keytray-macOS-arm64.dmg` from the latest public GitHub release. The Windows buttons lead to the build instructions on the `windows` branch. Once a public release includes `Keytray-Windows-x64.zip`, switch those buttons to the ZIP and update the Windows answer under Questions.

## Sounds

Keyboard sounds from [Mechvibes](https://mechvibes.com/): [EG Oreo Classic by Hai Nguyen](https://github.com/hainguyents13/mechvibes/tree/main/soundpacks/keyboard/eg-oreo-classic), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). `art/oreo-classic.wav` contains 15 mono, 44.1 kHz samples in 125 ms slots. The clips use the pack's `config.json` timings for W R A D F G H I K L V M Enter B P, with short edge fades and levels adjusted to a peak limit of −9 dBFS. Dragging the roller or knob plays a shorter, quieter tick every 10 px (`ratchet`). `main.js` plays them only on user activation, with mute stored locally.

## Refreshing artwork

The exported `site/art` files are build inputs, so you only need this after a design change. It needs Ink, the Geist fonts installed, and a `design/Creator Micro.ink` that has the `Landing page` page. The copy in this repo may be older than that page. To re-export stills on the design Mac, run `uv run --with pillow --with fonttools --with brotli python site/artwork.py`. To refresh key faces and printed plates, run `uv run --with pillow python site/pad_art.py`. Both scripts use temporary copies of the Ink document. The order of the faces in `pad_art.py` matches the material slots and preview actions in `pads.js`.

# Creator Micro × Figma — 2024 white plate

> The Blender file, the comparison pictures and the photos the model was measured from aren't in this repository, because the photos belong to other people. The scripts are here to read; the parts that use `../reference` or `compare/` need your own pictures.

Start with `creator-micro.glb` in the app or `creator-micro.blend` in Blender. The Blender file contains the reimported GLB, packed maps, actions, comparison cameras and a Cycles studio. **Frame 0 is rest.** The GLBs are self-contained glTF 2.0; one scene unit represents one centimetre, +Y up, +Z toward the user. The `pad` root supplies the 4.52° tilt. Local measurements below are in millimetres in the plate frame, with zero at the top of the PCB.

## Files and overrides

| File | Contents |
| --- | --- |
| `creator-micro.glb` | Daylight with USB-C cable, 145,796 triangles, 27 clips. Simulated frosted acrylic with soft cyan and violet edge lighting for viewers without transparency. |
| `creator-micro-unplugged.glb` | Same assembly without the cable node, mesh or cable materials. |
| `creator-micro-lit.glb` | Planar case mapping for replacement art; white emissive factors .58 on case, .62 on each cap and .5 on `leds`. The case has separate vertex shading for its lip, wall, chamfer and face. |
| `creator-micro-translucent.glb` | Double-sided, `BLEND`, alpha .71, no material extensions. |
| `creator-micro-transmission.glb` | Rough dielectric with `KHR_materials_transmission` and `KHR_materials_volume`; smoky switch covers also use transmission. |
| `keycap.glb` | Neutral `cap` at the local origin, hollow, with two prongs. |
| `tray.glb` | Recessed 9 × 5 foam tray, 174,520 triangles. 15 colours and 30 pictograms extracted from the supplied `keyset-user.png`; `slot-1` to `slot-45` in reading order, 90 clips. |

Node and material names match for `case`, `plate`, `foot`, `knob`, `roller`, `leds`, `hardware`, `cable`, each `cap-N` and each `slot-N`. Cap order is 1–2 / 3–6 / 7–10 / 11–12. Assign artwork to the matching material, not to every primitive in the mesh. For a full replacement texture, set base colour factor to white rather than multiplying by the default tint. The silkscreen is 2048²; the board edge is on `plate-edge`. Cap tops and plate UVs span their full square, upright from above; sidewalls use the perimeter. The regular `led-lit` die stays white; the two inactive dies use `leds`.

### Frost and RGB

Use `creator-micro-transmission.glb` for light passing through the rough shell, or `creator-micro-translucent.glb` for viewers that support only alpha blending. See `compare/quarter-transmission.png` and `compare/quarter-translucent.png` for reimported Cycles renders. Ink does not reproduce transmission; use the default model there. No viewer-specific bloom is required.

All five pad variants include the static `edge-rgb` emissive map. It follows the three-quarter photo: two diffuse cyan pools across the front, a violet band at the right bevel, softer colour on the rim and underside. This is not a live device feed. Set `case.emissiveFactor` to `[0,0,0]` for lights off; restore `[0.31,0.31,0.31]` for daylight or `[0.58,0.58,0.58]` for the lit variant. Daylight and unplugged share the frost and emission atlas on `TEXCOORD_0`. Other variants retain planar `TEXCOORD_0` for artwork and use `TEXCOORD_1` for the light atlas. If supplying your own planar RGB artwork, replace `emissiveTexture` too and assign it UV set 0. The Ink case-art override replaces the default colours.

All clips start at rest. `lift-N` moves a cap 26 mm and tips it 18.9°, `press-N` lowers cap and stem 2.8 mm, `all-off` spreads the lifted set. `knob-turn` is −125° and `roller-turn` +63° about local axes. `take-N` hides the tray cap inside the foam and `raise-N` lifts it 11 mm. Use one action at a time on a given part; do not auto-play every action in Blender.

## Dimensions and evidence

| Part | Model (mm) | Basis |
| --- | --- | --- |
| Pitch / cap | 19.05 / 18.00 square, R4.0, 1.05 clearance | Supplied pitch; 132.4 px pitch and ~125 px across the caps in the top reference. |
| Cap profile | 4.73 tall; underside 5.55 and rim 10.28 above PCB; dish Ø14.3, depth .92 | Profile fitted to side and corner, rather than the approximate 11 mm height. Dish depth, .98 wall and 5.7 prong pitch estimated. |
| Plate | 91.84 square, R6, 1.46 thick | 638.5 px at 6.952 px/mm, consistent with 92 mm calipers. Thickness estimated from edge. |
| Case | 109.60 square, R13.8, 9.49 high; flat rim .36 below plate | Top silhouette, side fit and approximate 10 mm calipers. Chamfer ~1, lip .20 below rim, .13 gap per side. Notch neck ~11.92 wide, shoulders and floor inferred. |
| Cable | Ø3.18 cord; tip 140.05 behind centre | Display length, with a curved drop to the contact plane. Plug, white socket tabs and strain relief fitted visually. |
| Screws / LEDs | ±39.30 centres, Ø5 × 3.20 heads; LEDs 1.33 × 2.62 on 3.35 pitch at 31° | Photo fit; hex recess and package details estimated. |
| Knob | Ø18.12; 15.53 / 18.53 body above 6.02 encoder, 3.00 step | Top, side and three-quarter fit; calipers approximately Ø18, 15 / 18. |
| Roller | Ø11.92 × 12.46, 9.62 grooved, 44 flutes; 14.94 across cheeks, 16.62 overall | Top and detail fit; wider than the supplied 11 mm wheel / 14 mm bracket figures. Flute count and internals estimated. |
| Puck | Ø91.36; leather Ø86.42 / 65.90; centre Ø64.40 | Side span ~810 px at ~8.83 px/mm and underside ellipse. Larger than the estimated Ø86 puck and reported 80 / 66 ring. |
| Wedge | Centre stack 9.31 incl. leather, ~5.9 front / 12.7 rear at contact ring; 4.52° | Side and underside silhouette fit, not the 3–9 mm estimate. |

Colour samples (sRGB, centre medians, red/pink/purple/blue/green) were `c73434 ce556e 8548bf 3eb7ca 4ac596` on the official pad and `d82a2a df5773 834ac5 29b7db 35ce8a` on the owner's keyset. The daylight base colours `a41a1b ae4059 6b329f 2999aa 31a078` compensate for Ink lighting. Rendered medians in `compare/ink-design.png` are `c73334 cd536e 8548c0 3cb6c9 48c496`, within two channel values of the official image across five 20 × 20 px samples. See `compare/colours.json` for coordinates. This is not a full-image or device-calibrated colour match.

## Comparison and limits

`compare/` contains reference-left / render-right pairs, 50% overlays, absolute RGB differences, magnified details, a beauty image and `ink-*` previews from the supplied headless renderer. The five Cycles matches are from a fresh import of the daylight GLB with only the cable hidden, as in those references. No reference pixels are composited into the renders. The plug crop uses the real owner's photo with different perspective. Ink automatically fits the model; its comparisons are for appearance, not pixel registration.

| View | Correspondences | RMS px | Worst px | Worst feature |
| --- | ---: | ---: | ---: | --- |
| Top | 38 | 0.53 | 2.21 | roller left edge |
| Three-quarter | 33 | 1.85 | 7.26 | partially occluded Figma mark |
| Side | 25 | 2.00 | 4.99 | smile centre |
| Low corner | 12 | 1.85 | 3.63 | case bottom |
| Underside | 15 | 3.85 | 6.89 | left insert |

These are **fit residuals**, not a physical tolerance, full-silhouette score or independent test. `calibrate.py` fits perspective to manually picked landmarks and extrema; top uses the measured orthographic scale. `compare.py` measures projected distances for those anchors and uses the exported vertices for part extrema. Each centre counts once by Euclidean distance, each bound once by absolute coordinate distance. Across 48 top cap bounding edges the largest deviation from the measured 125 px squares is 0.28 px (~0.04 mm). `compare/landmarks.json` lists every observation. Effective lenses in `cameras.json` are virtual fits, not camera EXIF.

`compare/ink-lit.png` checks the actual swirl gradient on the case only, with the design's BIRD camera and reduced light. Caps and plate in that check have no artwork overrides. The 0.07 mm setback under the outer bevel keeps the vertical wall inside the planar UV boundary, preventing the opposite edge of the artwork wrapping into it. The longer cable changes automatic framing; use an explicit camera distance and target when framing the board rather than the whole cable.

The top reference is unlit; the current comparisons keep edge lighting on in all views. Ink deepens shadows. Lower electronics, hidden mounting interfaces, connector and engraving details are visual reconstructions, not manufacturing geometry. Archivo with a widened cut approximates the silkscreen; `detail-print.png` alternates reference and render for each line. The wedge, screw positions through frost and reflected highlights remain the largest visual uncertainties.

## Rebuild here

Requires `~/Library/Fonts/Archivo-VariableFont_wdth,wght.ttf`, `uv`, Blender 5.3 via `~/.local/bin/ba`, and the supplied `../reference` images. Only the optional Ink pass needs `../ink-view.sh` and the Ink CLI. Run from this directory; `run.py` resets only its dedicated `creator-micro-v2` session. `parts/` is generated scratch data.

```sh
uv venv --python 3.12 .venv
uv pip install numpy==2.6.0 scipy==1.18.1 pillow==13.0.0 shapely==2.2.0 mapbox-earcut==2.1.0 trimesh==5.2.6
~/.local/bin/ba guide
.venv/bin/python run.py build
.venv/bin/python run.py preview quarter side
.venv/bin/python run.py frost
.venv/bin/python run.py render
.venv/bin/python compare.py
.venv/bin/python compare.py ink
.venv/bin/python verify.py --import
.venv/bin/python run.py stop
```

`geometry.py` and `artwork.py` create parametric mesh data and maps, `build.js` assembles them in Blender via Baku, `package.py` compacts equivalent buffers and adds the animation/variant contracts. `studio.js` reimports the packaged GLB at frame 0 and saves the studio file. `verify.py` checks sizes, triangle counts, planar UVs, winding, normals, materials, action names and rest samples. With `--import` it opens each export in clean Blender scenes and records exact mesh contact pairs in `compare/validation.json`. No rest-pose cap or slot intersections were reported. Contacts at the PCB/fasteners, base/foot, encoder axle and switch stems are intentional. This is not a swept collision analysis. The seven packaged files also passed the Khronos glTF validator with zero errors and warnings.

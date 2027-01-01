// The leaflet on the page: it lies there folded, opens when it comes into view, and folds or opens when you click it.
import * as T from 'three';
import { leaflet } from './leaflet3d.js';
const $ = id => document.getElementById(id), host = $('leaflet'), fold = $('fold'), canvas = $('paper'), calm = matchMedia('(prefers-reduced-motion: reduce)').matches, narrow = matchMedia('(max-width: 720px)'), hovers = matchMedia('(hover: hover)').matches;
const PAPERS = ['fff', 'ffffff', '17171a', 'ffc800'], ART = window.LEAFLET, FOV = 16, BLEED = { wide: [.1, .42], tall: [.3, .1] }, COLOURS = /fill="#([0-9a-f]{3,6})"/gi;
let gl, scene, camera, paper, shade, kind, set = {}, ready = false, unit = 1;
// A page as a picture, sharp enough for the screen. bare leaves out the colours of the keys and the rays.
const picture = (svg, w, h, bare) => new Promise(done => { const k = Math.min(3, Math.max(2, devicePixelRatio * 1.5)); if (bare) svg = svg.replace(COLOURS, (all, c) => PAPERS.includes(c.toLowerCase()) ? all : 'fill="#fff"').replace(/<path [^>]*?d="(?:M[-\d. ]+L[-\d. ]+){18,}"[^>]*\/>/, ''); const i = new Image(); i.onload = () => { const c = document.createElement('canvas'); c.width = w * k; c.height = h * k; c.getContext('2d').drawImage(i, 0, 0, c.width, c.height); const t = new T.CanvasTexture(c); t.colorSpace = T.SRGBColorSpace; t.anisotropy = 16; done(t); }; i.onerror = () => done(null); i.src = 'data:image/svg+xml,' + encodeURIComponent(svg); });
// The colours arrive key by key, from the top left
const colourIn = (m, bare, w, h, [x, y, d]) => { m.userData.printed = { value: 0 }; m.onBeforeCompile = s => { s.uniforms.bare = { value: bare }; s.uniforms.printed = m.userData.printed; s.fragmentShader = 'uniform sampler2D bare; uniform float printed;\n' + s.fragmentShader.replace('#include <map_fragment>', `vec2 px = vec2(vMapUv.x * ${w.toFixed(1)}, (1. - vMapUv.y) * ${h.toFixed(1)}), cell = floor((px - vec2(${x.toFixed(1)}, ${y.toFixed(1)})) / ${d.toFixed(2)});
  float ring = max(abs(px.x - ${(x + d * 2).toFixed(1)}), abs(px.y - ${(y + d * 2).toFixed(1)})) > ${(d * 2.9).toFixed(1)} ? 8. : cell.x + cell.y * 1.2;
  diffuseColor *= mix(texture2D(bare, vMapUv), texture2D(map, vMapUv), smoothstep(0., .14, printed - ring * .1));`); }; };
const build = async k => {
  if (set[k]) return set[k]; const tall = k === 'tall', [w, h] = tall ? [342, 588] : [400, 588], p = leaflet({ tall, W: w / 100, H: h / 100 }), a = ART[k], s = {}, slot = tall ? [22 + 24, 30] : [43 + 32, 30];
  const [one, two, three, bare2, bare3, cover, flap] = await Promise.all([picture(a[0], w, h), picture(a[1], w, h), picture(a[2], w, h), picture(a[1], w, h, 1), picture(a[2], w, h, 1), picture(a[3], w, h), picture(a[4], w, h)]);
  const grid = [slot[0] + 125 - 83.3, (tall ? 28 : 30) + 50 + 72 + 125 - 83.3, 41.67], on = (n, side, map) => { p.pages[n].sides[side].material.map = map; }; on(1, 0, one); on(2, 0, two); on(3, 0, three); on(tall ? 2 : 1, 1, cover); on(3, 1, flap); p.pages[tall ? 1 : 2].sides[1].material.color.set(0xffc800);
  s.ink = [[2, bare2], [3, bare3]].map(([n, b]) => { const m = p.pages[n].sides[0].material; colourIn(m, b, w, h, grid); return m; }); return set[k] = { ...s, p };
};
const size = async () => { const k = narrow.matches ? 'tall' : 'wide'; if (k !== kind) { kind = k; const s = await build(k); if (kind !== k) return; const was = paper?.p; if (was) { scene.remove(was.group); } paper = s; scene.add(s.p.group); if (was) s.p.open(was.state.want); }
  if (!paper) return; const w = host.offsetWidth, h = host.offsetHeight, [bx, by] = BLEED[k], W = Math.round(w * (1 + bx * 2)), H = Math.round(h + w * by * 2); unit = w / (k === 'tall' ? paper.p.A : paper.p.L * 3); gl.setPixelRatio(Math.min(2, devicePixelRatio)); gl.setSize(W, H, false); Object.assign(canvas.style, { width: W + 'px', height: H + 'px', left: (w - W) / 2 + 'px', top: (h - H) / 2 + 'px' });
  camera.aspect = W / H; camera.position.z = H / unit / 2 / Math.tan(FOV * Math.PI / 360); camera.far = camera.position.z + 10; camera.near = Math.max(.1, camera.position.z - 9); camera.updateProjectionMatrix(); const r = Math.max(W, H) / unit / 2; Object.assign(sun.shadow.camera, { left: -r, right: r, top: r, bottom: -r }); sun.shadow.camera.updateProjectionMatrix(); render(); start(); };
const sun = new T.DirectionalLight(0xffffff, 1.52);
const setup = async () => {
  try { gl = new T.WebGLRenderer({ canvas, alpha: true, antialias: true }); } catch { canvas.remove(); fold.remove(); return; } // without 3D the sheet simply lies open
  gl.setClearColor(0, 0); gl.shadowMap.enabled = true; gl.shadowMap.type = T.PCFShadowMap; scene = new T.Scene(); camera = new T.PerspectiveCamera(FOV, 1, .1, 200);
  sun.position.set(-3.4, 5.6, 12); sun.castShadow = true; sun.shadow.mapSize.set(1024, 1024); Object.assign(sun.shadow.camera, { near: 1, far: 34 }); sun.shadow.radius = 6; sun.shadow.bias = -.0008; sun.shadow.normalBias = .03; scene.add(sun, new T.HemisphereLight(0xffffff, 0xe4e5ef, 1.9));
  shade = new T.Mesh(new T.PlaneGeometry(60, 60), new T.ShadowMaterial({ color: 0x17171a, opacity: .17 })); shade.receiveShadow = true; scene.add(shade);
  await size(); ready = true; host.classList.add('ready'); new ResizeObserver(size).observe(host); narrow.addEventListener('change', size); if (calm) { want(true); } else watch(); };

let tx = 0, ty = 0, rx = 0, ry = 0, busy = false, last = 0, still = false, chosen = false;
const render = () => { if (!paper) return; for (const m of paper.ink) m.userData.printed.value = paper.p.state.printed * 1.15; gl.render(scene, camera); };
const move = dt => { rx += (tx - rx) * dt * 5; ry += (ty - ry) * dt * 5; paper.p.step(dt); paper.p.group.rotation.set(ry * .07, rx * (kind === 'tall' ? .04 : .06), 0); };
const tick = now => { const dt = Math.min(.033, (now - last) / 1000 || .016); last = now; if (still) { busy = false; return; } move(dt / 2); move(dt / 2); render(); if (paper.p.still() && Math.abs(tx - rx) + Math.abs(ty - ry) < .002) busy = false; else if (document.hidden) busy = false; else requestAnimationFrame(tick); };
const start = () => { if (ready && !busy && !still) { busy = true; last = performance.now(); requestAnimationFrame(tick); } };
const want = on => { if (!paper) return; paper.p.open(on); fold.setAttribute('aria-expanded', !!on); if (calm) { for (let i = 0; i < 500; i++) paper.p.step(1 / 60); render(); } else start(); };
// Opens on the way in, and is folded again once it is out of sight, unless you chose how it lies yourself
const watch = () => { new IntersectionObserver(([e]) => { if (e.isIntersecting && !chosen) want(true); }, { rootMargin: narrow.matches ? '0px 0px -55% 0px' : '-34% 0px -34% 0px' }).observe(host); new IntersectionObserver(([e]) => { if (!e.isIntersecting) { chosen = false; want(false); } }).observe(host); };
fold.addEventListener('click', () => { chosen = true; want(!paper.p.state.want); });
if (hovers && !calm) { host.addEventListener('pointermove', e => { const r = host.getBoundingClientRect(); tx = (e.clientX - r.left) / r.width * 2 - 1; ty = (e.clientY - r.top) / r.height * 2 - 1; if (paper) paper.p.state.liftTo = kind === 'wide' && paper.p.state.want ? [tx < -.33 ? .2 : 0, tx > .33 ? .2 : 0] : [tx < 2 && !paper.p.state.want ? -.12 : 0, 0]; start(); }); host.addEventListener('pointerleave', () => { tx = ty = 0; if (paper) paper.p.state.liftTo = [0, 0]; start(); }); }
document.addEventListener('visibilitychange', () => !document.hidden && start());
const loaded = setup(); window.paperLeaflet = { loaded, want, jump: async (s, on = true) => { await loaded; still = true; paper.p.open(on); for (let i = 0; i < s * 120; i++) move(1 / 120); render(); } }; // jump is for taking pictures of one moment

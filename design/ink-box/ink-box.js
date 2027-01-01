// The Ink box on the page. Point at it and it unboxes in 3D: the lid flips open, Ink's icon is thrown up and drops into the ink.
// Click, and the ink floods the page on the way to ink.stormix.dev.
import * as T from 'three';
import { inkBox, SIZE } from './box3d.js';

const $ = id => document.getElementById(id), box = $('ink'), url = box.href, calm = matchMedia('(prefers-reduced-motion: reduce)').matches, framed = window !== window.top, hovers = matchMedia('(hover: hover)').matches;
const COLOURS = ['#D92A2A', '#E05773', '#D92A2A', '#E05773', '#8449C4', '#29B8DC', '#E05773', '#8449C4', '#29B8DC', '#36CF8B', '#29B8DC', '#36CF8B'];
// The keys on the other lids get their caps when you point at them.
document.querySelectorAll('.box:not(.ink)').forEach(b => {
  const keys = [...b.querySelectorAll('.lid rect')].filter(r => Math.abs(r.getAttribute('width') - 33.56) < .1);
  keys.forEach((k, i) => { k.classList.add('key'); k.style.fill = 'transparent'; k.style.transitionDelay = i * 22 + 'ms'; });
  b.addEventListener('pointerenter', () => keys.forEach((k, i) => { k.style.fill = COLOURS[i]; }));
  b.addEventListener('pointerleave', () => keys.forEach(k => { k.style.fill = 'transparent'; }));
});
// The pointer over the box is Ink's own logo.
box.style.setProperty('--pointer', `url("data:image/svg+xml,${encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="34" height="34" viewBox="-4 -4 108 108"><g stroke="#101116" stroke-width="5" stroke-linejoin="round" paint-order="stroke"><path fill="#998cfc" d="M3 7.4A3.35 3.35 0 0 1 7.4 3L44.94 19a1.46 1.46 0 0 1-.16 2.77L27.74 26.9a1.26 1.26 0 0 0-.84.84L21.77 44.78a1.46 1.46 0 0 1-2.75.16Z"/><path fill="#f4f4f7" d="M29.5 30.62a1.67 1.67 0 0 1 1.12-1.12l22.2-6.69a1.67 1.67 0 0 1 1.14.06L97 41.23a3.35 3.35 0 0 1-.34 6.28L60.51 58.41a3.14 3.14 0 0 0-2.1 2.1L47.51 96.66a3.35 3.35 0 0 1-6.28.34L22.87 53.96a1.67 1.67 0 0 1-.06-1.14Z"/></g></svg>')}") 2 2, pointer`);

// ---------- At rest: one drop at a time leaks from under the lid, down to the puddle ----------
let drip = 0, floor = 360;
const leak = () => {
  const X = 112, k = drip % 4.2, full = Math.min(1, k / 2.6) ** 2, fall = Math.max(0, k - 2.6), y = 312 + 620 * fall * fall, landed = y > floor - 6, n = 2 + 15 * (fall ? Math.max(0, 1 - fall * 7) : full), s = 3.4 + 2.6 * full;
  $('bead').setAttribute('d', `M${X - 27} 297.5H${X + 30}Q${X + 24} 302 ${X + 17} 302.5Q${X + 14} 303 ${X + 13} 309Q${X + 12} 313 ${X + 10} 309Q${X + 9} 303 ${X + 5} 303Q${s * .55 + X} 303 ${X + s * .8} ${300 + n}A${s * .8} ${s * .8} 0 0 1 ${X - s * .8} ${300 + n}Q${X - s * .55} 303 ${X - 8} 302.5Q${X - 20} 302 ${X - 27} 297.5Z`);
  $('drop').setAttribute('cx', X); $('drop').setAttribute('cy', y); $('drop').setAttribute('rx', fall && !landed ? 4.6 : 0); $('drop').setAttribute('ry', fall && !landed ? 6.6 : 0);
  const since = landed ? fall - Math.sqrt((floor - 318) / 620) : 9; $('puddle').setAttribute('cx', X + 3); $('puddle').setAttribute('cy', floor); $('puddle').setAttribute('rx', 24 + 6 * Math.max(0, 1 - since * 1.4));
};

// ---------- The 3D box ----------
const WIDE = 2.3, TALL = 2.55, BELOW = .3, FOV = 19, stage = $('stage'); let gl, scene, camera, ink, shade, ready = false, unit = 98;
const paper = (w, h, paint) => { const c = document.createElement('canvas'); c.width = w; c.height = h; paint(c.getContext('2d'), w, h); const t = new T.CanvasTexture(c); t.colorSpace = T.SRGBColorSpace; t.anisotropy = 8; return t; };
const drawing = () => new Promise(done => { // the drawing on the lid, as a picture
  const s = box.querySelector('.drawing').cloneNode(true); s.setAttribute('width', 1024); s.setAttribute('height', 1024); s.setAttribute('xmlns', 'http://www.w3.org/2000/svg'); const i = new Image(); i.onload = () => done(i); i.onerror = () => done(null); i.src = 'data:image/svg+xml,' + encodeURIComponent(new XMLSerializer().serializeToString(s)); });
const setup = async () => {
  try { gl = new T.WebGLRenderer({ canvas: stage, alpha: true, antialias: true, powerPreference: 'high-performance' }); } catch { box.classList.add('flat'); return; } // without 3D the box only lifts, and still opens the site
  const [art] = await Promise.all([drawing(), document.fonts.load('600 20px Geist'), document.fonts.load('500 20px Geist')]);
  gl.setClearColor(0, 0); gl.shadowMap.enabled = true; gl.shadowMap.type = T.PCFShadowMap; gl.toneMapping = T.NoToneMapping;
  scene = new T.Scene(); camera = new T.PerspectiveCamera(FOV, WIDE / TALL, 1, 80);
  // A small photo studio for the ink and the icon to reflect
  const room = new T.Scene(), lamp = (w, h, x, y, z, b) => { const m = new T.Mesh(new T.PlaneGeometry(w, h), new T.MeshBasicMaterial({ color: new T.Color(b, b, b * 1.04), side: T.DoubleSide })); m.position.set(x, y, z); m.lookAt(0, 0, 0); room.add(m); }; room.background = new T.Color(.012, .012, .016); lamp(4.4, .8, -6, 7, -6, 14); lamp(2, 6, 8, 5, 1, 3.2); lamp(8, 1.2, 0, 9, 4, 2.4);
  const pm = new T.PMREMGenerator(gl); const studio = pm.fromScene(room, .03).texture;
  ink = inkBox({
    lid: paper(1024, 1024, (g, w, h) => art && g.drawImage(art, 0, 0, w, h)),
    side: paper(1152, 448, (g, w, h) => { const u = w / 288; g.fillStyle = '#17171a'; g.textBaseline = 'middle'; g.font = `600 ${24 * u}px Geist`; g.fillText('Ink', 21 * u, h * .5); g.font = `500 ${17 * u}px Geist`; const t = 'ink.stormix.dev ↗', x = w - 21 * u - g.measureText(t).width; g.fillText(t, x, h * .5); g.fillRect(x, h * .5 + 12 * u, g.measureText(t).width, 1.5 * u); }),
    inside: paper(1024, 1058, (g, w, h) => { g.fillStyle = '#FFCE1F'; g.fillRect(0, 0, w, h); g.fillStyle = '#17171a'; g.textBaseline = 'alphabetic'; g.font = '600 148px Geist'; g.letterSpacing = '-6px'; ['Your coding', 'agent can', 'design now'].forEach((t, i) => g.fillText(t, 84, 212 + i * 144)); }),
  });
  scene.add(ink.group); ink.shiny.forEach((m, i) => { m.envMap = studio; m.envMapIntensity = i ? .55 : 1; });
  const sun = new T.DirectionalLight(0xffffff, 1.75); sun.position.set(-2.6, 10, 3.6); sun.castShadow = true; sun.shadow.mapSize.set(2048, 2048); Object.assign(sun.shadow.camera, { left: -5, right: 5, top: 6, bottom: -4, near: 1, far: 22 }); sun.shadow.radius = 5; sun.shadow.bias = -.0006; sun.shadow.normalBias = .02;
  scene.add(sun, new T.HemisphereLight(0xffffff, 0xd8cfc0, 1.5));
  shade = new T.Mesh(new T.PlaneGeometry(16, 16), new T.ShadowMaterial({ color: 0x17171a, opacity: .2 })); shade.rotation.x = -Math.PI / 2; shade.receiveShadow = true; scene.add(shade);
  size(); new ResizeObserver(size).observe(box); aim(); gl.compile(scene, camera); gl.render(scene, camera); ready = true; if (want) wake();
};
const size = () => { const w = box.offsetWidth || 300, h = box.offsetHeight; floor = h / w * 300 - .5; if (!gl) return; const W = Math.round(w * WIDE), H = Math.round(w * TALL); unit = w / SIZE.lidW; gl.setPixelRatio(Math.min(2, devicePixelRatio)); gl.setSize(W, H, false); Object.assign(stage.style, { width: W + 'px', height: H + 'px', left: (w - W) / 2 + 'px', bottom: -w * BELOW + 'px' }); camera.aspect = W / H; camera.updateProjectionMatrix(); if (awake) gl.render(scene, camera); };
// From straight on, as the box lies on the shelf, to looking down into it
let px = 0, py = 0, sx = 0, sy = 0; const mix = (a, b, k) => a + (b - a) * k, look = new T.Vector3(), out = new T.Vector3(), up = new T.Vector3();
const aim = () => {
  const k = ink.state.view, pitch = mix(1.28, .82, k) - sy * .09 * k, yaw = mix(0, -.5, k) + sx * .16 * k, dist = mix(1, 1.3, k) * (TALL * SIZE.lidW / 2) / Math.tan(FOV * Math.PI / 360);
  out.set(Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), Math.cos(yaw) * Math.cos(pitch)); up.set(-Math.sin(yaw) * Math.sin(pitch), Math.cos(pitch), -Math.cos(yaw) * Math.sin(pitch));
  look.set(0, mix(SIZE.H, .7, k), 0).addScaledVector(up, mix(.92, 1.72, k)); shade.material.opacity = .06 + .13 * k; camera.position.copy(look).addScaledVector(out, dist); camera.up.set(0, 1, 0); camera.lookAt(look);
};

// ---------- Opening and closing ----------
let want = false, awake = false, busy = false, last = 0, still = false, leaving = false;
const ray = new T.Raycaster(), at = new T.Vector2(), pool = new T.Plane(new T.Vector3(0, 1, 0), -SIZE.H + .2), hit = new T.Vector3(), before = new T.Vector3();
const wake = () => { if (!ready) return; if (!awake) { awake = true; gl.render(scene, camera); requestAnimationFrame(() => awake && box.classList.add('open')); } start(); };
const move = dt => { drip += dt; if (!awake) return; sx += (px - sx) * dt * 5; sy += (py - sy) * dt * 5; ink.open(want); ink.step(dt); aim(); if (!want && ink.closed()) { awake = false; ink.reset(); box.classList.remove('open'); } };
const draw = () => { if (awake) gl.render(scene, camera); else leak(); };
let seen = true; const tick = now => { const dt = Math.min(.033, (now - last) / 1000 || .016); last = now; if (still) { busy = false; return; } if (dt > .02) { move(dt / 2); move(dt / 2); } else move(dt); draw(); if (!document.hidden && (seen || awake)) requestAnimationFrame(tick); else busy = false; };
const start = () => { if (!busy && !calm && !still) { busy = true; last = performance.now(); requestAnimationFrame(tick); } };
const fill = on => { want = !!on; if (calm) { if (!ready) return; awake = want; if (want) { ink.open(true); for (let i = 0; i < 240; i++) ink.step(1 / 60); aim(); gl.render(scene, camera); } box.classList.toggle('open', want); } else if (want) wake(); };
new IntersectionObserver(([e]) => { seen = e.isIntersecting; if (seen) start(); }).observe(box);
box.addEventListener('pointerenter', e => e.pointerType !== 'touch' && fill(1)); box.addEventListener('pointerleave', () => { px = py = 0; if (ready) ink.state.tx = ink.state.tz = 0; if (!leaving && hovers) fill(0); });
// Moving over the open box stirs the ink, and the icon drifts after the pointer
box.addEventListener('pointermove', e => { const r = box.getBoundingClientRect(); px = (e.clientX - r.left) / r.width * 2 - 1; py = (e.clientY - r.top) / r.height * 2 - 1; if (!awake || e.pointerType === 'touch') return; const c = stage.getBoundingClientRect(); at.set((e.clientX - c.left) / c.width * 2 - 1, 1 - (e.clientY - c.top) / c.height * 2); ray.setFromCamera(at, camera);
  if (ray.ray.intersectPlane(pool, hit) && Math.abs(hit.x) < 1.4 && Math.abs(hit.z) < 1.45) { const d = Math.min(.5, hit.distanceTo(before)); if (ink.state.mode === 'float') ink.poke(hit.x, hit.z, .2, -d * 5); before.copy(hit); ink.state.tx = hit.x; ink.state.tz = hit.z; } });
box.addEventListener('focus', () => box.matches(':focus-visible') && fill(1)); box.addEventListener('blur', () => !leaving && fill(0));
// On a phone there is nothing to point with, so it opens when it is in the middle of the screen.
if (!hovers) new IntersectionObserver(([e]) => fill(e.isIntersecting), { rootMargin: '-38% 0px -38% 0px' }).observe(box);

// ---------- Leaving: the icon jumps, the ink follows it over the edge and covers the page ----------
const ease = k => k < .5 ? 4 * k ** 3 : 1 - (2 - 2 * k) ** 3 / 2, clamp = k => Math.max(0, Math.min(1, k));
const flood = (done, freeze) => {
  leaving = true; const c = $('flood'), mark = $('mark'), g = c.getContext('2d'), D2 = Math.min(2, devicePixelRatio), W = innerWidth, H = innerHeight, r = box.querySelector('.lid').getBoundingClientRect(), open = awake && ink.state.mode === 'float';
  let cx = r.left + r.width / 2, cy = r.top + r.height / 2, size0 = r.width * .3, ix = cx, iy = cy; if (awake) ink.swell(1);
  const spot = () => { const s = stage.getBoundingClientRect(), p = ink.icon.getWorldPosition(new T.Vector3()).project(camera); return [s.left + (p.x + 1) / 2 * s.width, s.top + (1 - p.y) / 2 * s.height]; };
  c.width = W * D2; c.height = H * D2; g.scale(D2, D2); const LEAP = open ? 300 : 0, LEN = 1150, t0 = performance.now(), big = Math.min(300, W * .5) / 330.5; let swapped = false, far = 0;
  const step = now => { const ms = freeze ?? now - t0; if (open && ms < LEAP) { ink.state.leap = ease(ms / LEAP * .5) * 1.1; if (freeze == null) return requestAnimationFrame(step); }
    if (!swapped) { swapped = true; if (awake) { const s = stage.getBoundingClientRect(), p = new T.Vector3(0, SIZE.H, 0).project(camera); cx = s.left + (p.x + 1) / 2 * s.width; cy = s.top + (1 - p.y) / 2 * s.height; [ix, iy] = spot(); size0 = unit * 2.05 / 1.3 * 1.06; ink.icon.scale.setScalar(1e-4); } far = Math.hypot(Math.max(cx, W - cx), Math.max(cy, H - cy)) * 1.28; c.style.display = mark.style.display = 'block'; }
    const k = clamp((ms - LEAP) / LEN), q = ms / 1000, R = mix(r.width * .2, far, ease(k)), m = ease(clamp(k * 1.2)), w = ease(clamp((k - .5) / .42));
    g.clearRect(0, 0, W, H); g.fillStyle = '#101116'; g.beginPath(); for (let i = 0; i <= 120; i++) { const a = i / 120 * Math.PI * 2, n = 1 + .1 * Math.sin(3 * a + q * 2.3) + .06 * Math.sin(5 * a - q * 3.4) + .035 * Math.sin(9 * a + q * 5); g.lineTo(cx + Math.cos(a) * R * n, cy + Math.sin(a) * R * n); } g.fill();
    // The icon flies to the middle on its own, then the letters come out from behind it
    const s0 = size0 / 120, s = s0 + (big - s0) * m, mx = W / 2 - (60 + 105.25 * w) * s, my = H / 2 - 61 * s, x = mix(ix - 60 * s, mx, m), y = mix(iy - 61 * s, my, m) - Math.sin(Math.PI * m) * 60; mark.style.width = '330.5px'; mark.style.transform = `translate(${x}px,${y}px) scale(${s})`; $('wipe').firstElementChild.setAttribute('width', 215 * w); $('word').setAttribute('transform', `translate(${-60 * (1 - w)} 0)`);
    if (freeze != null) return; if (k < 1) requestAnimationFrame(step); else setTimeout(done, 220); };
  requestAnimationFrame(step);
};
const dry = () => { leaving = false; $('flood').style.display = $('mark').style.display = 'none'; if (ready) { ink.icon.scale.setScalar(1); ink.state.leap = 0; ink.swell(0); } if (!box.matches(':hover') || !hovers) fill(0); };
box.addEventListener('click', e => { if (calm || e.metaKey || e.ctrlKey || e.shiftKey || e.button) return; e.preventDefault(); if (leaving) return;
  // Inside a preview the page can't be left, so the site opens in a tab of its own.
  if (framed) open(url, '_blank', 'noopener'); flood(() => { if (framed) setTimeout(dry, 900); else location.href = url; }); });
addEventListener('pageshow', e => e.persisted && dry());
document.addEventListener('visibilitychange', () => !document.hidden && start());
leak(); start(); const loaded = setup(); window.inkBox = { fill, flood, dry, loaded, jump: async (s, on = true) => { await loaded; still = true; want = on; if (on && !awake) { awake = true; box.classList.add('open'); } for (let i = 0; i < s * 60; i++) move(1 / 60); draw(); } }; // jump is for taking pictures of one moment

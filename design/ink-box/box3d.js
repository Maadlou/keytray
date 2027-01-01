// The Ink box in 3D: a cardboard box full of ink. The lid flips open and throws Ink's icon up, it drops back in with a splash and floats.
// Nothing here knows about the page, so the same movement also makes the model for the Ink file (model.mjs).
import * as T from 'three';

const YELLOW = 0xffc800, INSIDE = 0xf2b800, LIQUID = 0x07080b, W = 3, D = 3.1, H = 1.42, WALL = .07, LIP = .3, TOP = .07, FULL = H - .2, N = 56, G = 23;
const TIP = [[3, 7.4], [7.4, 3], [44.94, 19.02], [44.78, 21.77], [27.74, 26.9], [26.9, 27.74], [21.77, 44.78], [19.02, 44.94]];
const BODY = [[29.5, 30.62], [30.62, 29.5], [52.82, 22.81], [53.96, 22.87], [97, 41.23], [96.66, 47.51], [60.51, 58.41], [58.41, 60.51], [47.51, 96.66], [41.23, 97], [22.87, 53.96], [22.81, 52.82]];
const ARCS = [[3.35, 1.46, 1.26, 1.46], [1.67, 1.67, 3.35, 3.14, 3.35, 1.67]]; // the rounding of every second edge of the logo

const logoShape = (pts, radii, S) => {
  const s = new T.Shape(), n = pts.length, out = [];
  for (let i = 1; i < n; i += 2) { // every second edge is a rounded corner; its center lies away from where the two sides would meet
    const a = pts[i - 1], b = pts[i], c = pts[(i - 2 + n) % n], d = pts[(i + 1) % n], r = radii[(i - 1) / 2], den = (c[0] - a[0]) * (b[1] - d[1]) - (c[1] - a[1]) * (b[0] - d[0]), k = ((c[0] - b[0]) * (b[1] - d[1]) - (c[1] - b[1]) * (b[0] - d[0])) / den;
    const mx = (a[0] + b[0]) / 2, my = (a[1] + b[1]) / 2, ox = mx - (c[0] + (a[0] - c[0]) * k), oy = my - (c[1] + (a[1] - c[1]) * k), ol = Math.hypot(ox, oy), far = Math.sqrt(Math.max(0, r * r - Math.hypot(a[0] - b[0], a[1] - b[1]) ** 2 / 4)), x = mx + ox / ol * far, y = my + oy / ol * far;
    const from = Math.atan2(a[1] - y, a[0] - x); let by = Math.atan2(b[1] - y, b[0] - x) - from; if (by > Math.PI) by -= Math.PI * 2; if (by < -Math.PI) by += Math.PI * 2;
    for (let j = 0; j <= 8; j++) out.push([x + Math.cos(from + by * j / 8) * r, y + Math.sin(from + by * j / 8) * r]);
  }
  out.forEach(([x, y], i) => s[i ? 'lineTo' : 'moveTo']((x - 50) * S, (50 - y) * S)); s.closePath(); return s;
};
const round = (w, d, r, p = new T.Shape()) => { const x = w / 2, y = d / 2; p.moveTo(-x + r, -y); p.lineTo(x - r, -y); p.absarc(x - r, -y + r, r, -Math.PI / 2, 0); p.lineTo(x, y - r); p.absarc(x - r, y - r, r, 0, Math.PI / 2); p.lineTo(-x + r, y); p.absarc(-x + r, y - r, r, Math.PI / 2, Math.PI); p.lineTo(-x, -y + r); p.absarc(-x + r, -y + r, r, Math.PI, Math.PI * 1.5); return p; };
const slab = (shape, h, bevel = .018) => { const g = new T.ExtrudeGeometry(shape, { depth: h - bevel * 2, bevelEnabled: true, bevelSize: bevel, bevelThickness: bevel, bevelOffset: -bevel, bevelSegments: 3, curveSegments: 6 }); g.translate(0, 0, bevel); g.rotateX(-Math.PI / 2); return g; }; // lies flat, grows upwards
const mix = (a, b, k) => a + (b - a) * k, clamp = k => Math.max(0, Math.min(1, k)), smooth = k => { k = clamp(k); return k * k * (3 - 2 * k); };

export const SIZE = { W, D, H, lidW: W + .12, LIP, TOP };
export function inkBox({ lid: lidArt, side: sideArt, inside: insideArt, drops = 30 } = {}) {
  const group = new T.Group(), card = (c, name) => Object.assign(new T.MeshLambertMaterial({ color: c }), { name }), art = (map, name) => Object.assign(new T.MeshLambertMaterial({ map: map || null, transparent: true, polygonOffset: true, polygonOffsetFactor: -2 }), { name });
  const mesh = (g, m, p = group, name = '') => { const o = new T.Mesh(g, m); o.castShadow = o.receiveShadow = true; o.name = name; p.add(o); return o; };
  const decal = (w, h, m, p, name) => { const o = mesh(new T.PlaneGeometry(w, h), m, p, name); o.castShadow = false; return o; };

  // The box
  const wall = round(W, D, .1); wall.holes.push(round(W - WALL * 2, D - WALL * 2, .05, new T.Path())); mesh(slab(wall, H), card(YELLOW, 'Cardboard'), group, 'Box');
  const floor = mesh(new T.PlaneGeometry(W - WALL, D - WALL), card(INSIDE, 'Floor'), group, 'Floor'); floor.rotation.x = -Math.PI / 2; floor.position.y = .03;
  decal(W * .96, H - LIP, art(sideArt, 'Side print'), group, 'Side print').position.set(0, (H - LIP) / 2, D / 2 + .004);

  // The lid turns around its back edge
  const lid = new T.Group(); lid.name = 'Lid'; group.add(lid); const LW = W + .12, LD = D + .12, back = -D / 2 - .06;
  const inLid = new T.Group(); inLid.position.z = LD / 2; lid.add(inLid);
  const rim = round(LW, LD, .12); rim.holes.push(round(W + .02, D + .02, .08, new T.Path())); mesh(slab(rim, LIP), card(YELLOW, 'Lid edge'), inLid, 'Lid edge').position.y = 0;
  mesh(slab(round(LW, LD, .12), TOP), card(YELLOW, 'Lid top'), inLid, 'Lid top').position.y = LIP - .02;
  const print = decal(LW, LD, art(lidArt, 'Lid print'), inLid, 'Lid print'); print.rotation.x = -Math.PI / 2; print.position.y = LIP + TOP - .016;
  const under = decal(W, D, art(insideArt, 'Inside print'), inLid, 'Inside print'); under.rotation.x = Math.PI / 2; under.position.y = LIP - .026; 

  // The ink: a height for every point, and waves that travel between them
  const wet = Object.assign(new T.MeshPhysicalMaterial({ color: LIQUID, roughness: .09, specularIntensity: .42 }), { name: 'Ink' });
  const LW2 = W - WALL * 2, LD2 = D - WALL * 2, pool = new T.PlaneGeometry(LW2, LD2, N - 1, N - 1); pool.rotateX(-Math.PI / 2); const sea = mesh(pool, wet, group, 'Ink'); sea.castShadow = false; sea.position.y = FULL;
  let h = new Float32Array(N * N), v = new Float32Array(N * N); const u = new Float32Array(N * N), pos = pool.attributes.position;
  const poke = (x, z, r, a, asSpeed = true) => { const t = asSpeed ? v : h; for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) { const X = (i / (N - 1) - .5) * LW2 - x, Z = (j / (N - 1) - .5) * LD2 - z, q = (X * X + Z * Z) / (r * r); if (q < 5) t[j * N + i] += a * (1 - q) * Math.exp(-q); } };
  const height = (x, z) => { const i = Math.round(clamp(x / LW2 + .5) * (N - 1)), j = Math.round(clamp(z / LD2 + .5) * (N - 1)); return h[j * N + i]; };
  const waves = dt => { const c = 1350, damp = Math.exp(-dt * 2.1); for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) { const k = j * N + i, m = h[k]; v[k] = (v[k] + ((i ? h[k - 1] : m) + (i < N - 1 ? h[k + 1] : m) + (j ? h[k - N] : m) + (j < N - 1 ? h[k + N] : m) - 4 * m) * c * dt - m * 3 * dt) * damp; } // ink is thick: neighbours drag each other along, which takes the small sharp ripples out first
    for (let j = 1; j < N - 1; j++) for (let i = 1; i < N - 1; i++) { const k = j * N + i; u[k] = v[k] + (v[k - 1] + v[k + 1] + v[k - N] + v[k + N] - 4 * v[k]) * .11; } for (let j = 1; j < N - 1; j++) for (let i = 1; i < N - 1; i++) v[j * N + i] = u[j * N + i];
    for (let k = 0; k < N * N; k++) h[k] += v[k] * dt; };

  // Ink's icon
  const icon = new T.Group(); icon.name = 'Icon'; group.add(icon); const S = .0205, plastic = (c, n) => Object.assign(new T.MeshPhysicalMaterial({ color: c, roughness: .28 }), { name: n });
  const thick = (pts, r) => { const g = new T.ExtrudeGeometry(logoShape(pts, r, S), { depth: .2, bevelEnabled: true, bevelSize: .03, bevelThickness: .045, bevelOffset: -.012, bevelSegments: 5, curveSegments: 8 }); g.translate(0, 0, -.1); g.rotateX(-Math.PI / 2); return g; };
  mesh(thick(TIP, ARCS[0]), plastic(0x8a7af5, 'Icon tip'), icon, 'Icon tip'); mesh(thick(BODY, ARCS[1]), plastic(0xdedee7, 'Icon body'), icon, 'Icon body');

  // Drops that fly out of the splash
  let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647, ball = new T.SphereGeometry(1, 20, 14);
  const beads = Array.from({ length: drops }, (_, i) => { const o = mesh(ball, wet, group, 'Drop ' + (i + 1)); o.visible = false; return { o, p: new T.Vector3(), v: new T.Vector3(), r: 0, on: false, flat: 0 }; });
  const UP = new T.Vector3(0, 1, 0), q = new T.Quaternion(), dir = new T.Vector3();
  const splash = (x, z, power, count, spread = 1) => { let n = 0; for (const b of beads) { if (b.on || n >= count) continue; n++; const a = n / count * 6.283 + rnd() * .5, s = (.5 + rnd() * 1.5) * spread; b.on = true; b.flat = 0; b.r = .035 + rnd() ** 2 * .085; b.p.set(x + Math.cos(a) * .55, FULL + .05, z + Math.sin(a) * .55); b.v.set(Math.cos(a) * s, (3.6 + rnd() * 3.6) * power, Math.sin(a) * s); } };

  const s = { want: false, held: 0, away: 9, view: 0, viewV: 0, lid: 0, lidV: 0, hop: 0, hopV: 0, mode: 'under', y: FULL - 1, vy: 0, air: 0, AIR: 1, from: FULL, turn: 0, t: 0, swell: 0, swellTo: 0, landed: 0, x: 0, z: 0, tx: 0, tz: 0, leap: 0 };
  const spring = (key, goal, k, c, dt) => { s[key + 'V'] += ((goal - s[key]) * k - s[key + 'V'] * c) * dt; s[key] += s[key + 'V'] * dt; };
  const FLOAT = FULL + .1, V0 = 11.4;
  const step = dt => {
    s.t += dt; if (s.want) { s.held += dt; s.away = 0; } else { s.away += dt; s.held = 0; }
    const openLid = s.want ? s.held > .13 : s.away < .2; spring('lid', openLid ? 1 : 0, openLid ? 74 : 58, openLid ? 10.5 : 15, dt); if (s.lid < 0) { s.lid = 0; if (s.lidV < -1.2) s.hopV -= 1.1; s.lidV = 0; }
    spring('view', s.want || s.away < .22 ? 1 : 0, s.want ? 46 : 52, s.want ? 11.5 : 14.5, dt); spring('hop', 0, 260, 15, dt); if (s.want && s.held <= dt * 1.5) s.hopV = -2.1;
    if (s.want && s.mode === 'under' && s.held > .24 && s.lid > .15) { s.mode = 'air'; s.air = 0; s.from = FULL - .1; s.vy = V0; s.hopV -= 1.4; poke(0, 0, .8, 5); }
    if (s.mode === 'air') { s.air += dt; s.y = s.from + V0 * s.air - G / 2 * s.air * s.air; s.AIR = 2 * V0 / G; s.turn = clamp(s.air / s.AIR); if (s.y < FULL + .05 && s.air > .4) { s.mode = 'float'; s.vy = -7.5; s.landed = s.t; s.turn = 1; poke(.02, 0, .62, -11); splash(0, 0, 1, drops - 6); s.hopV -= 2.3; } }
    if (s.mode === 'float') { const deep = s.want || s.away < .05 ? 0 : 1, rest = FLOAT - deep * 1.15 + height(s.x, s.z) * .8, was = s.y; s.vy += ((rest - s.y) * 74 - s.vy * (deep ? 10 : 6.4)) * dt; s.y += s.vy * dt; if (was < FULL - .12 && s.y >= FULL - .12 && !deep) { poke(0, 0, .6, 6.5); splash(0, 0, .5, 6, .6); } if (deep && s.away > .32) { s.mode = 'under'; } }
    if (s.mode === 'under') { s.y = Math.max(FULL - 1.1, s.y - 5 * dt); s.turn = 0; }
    // A slow breath, so the ink is never quite still
    if (s.lid > .05) { v[(N * 9 + 12 + Math.floor(s.t * 3) * 131) % (N * N)] += Math.sin(s.t * 5) * 14 * dt; waves(dt / 2); waves(dt / 2); }
    s.swell += (s.swellTo - s.swell) * dt * 6; s.x += (s.tx * .16 - s.x) * dt * 2.5; s.z += (s.tz * .16 - s.z) * dt * 2.5;
    for (const b of beads) { if (!b.on) continue; if (b.flat) { b.flat += dt; if (b.flat > .5 || !s.want) b.on = false; } else { b.v.y -= G * .8 * dt; b.p.addScaledVector(b.v, dt); const over = Math.abs(b.p.x) < LW2 / 2 && Math.abs(b.p.z) < LD2 / 2; if (over && b.v.y < 0 && b.p.y < FULL + .02) { poke(b.p.x, b.p.z, .16, -b.r * 38); b.on = false; } else if (b.p.y < .01) { b.p.y = .008; b.flat = dt; } } }
    place();
  };
  const place = () => {
    for (let k = 0; k < N * N; k++) pos.array[k * 3 + 1] = h[k] > 0 ? .17 * Math.tanh(h[k] / .17) : -.7 * Math.tanh(-h[k] / .7); pos.needsUpdate = true; pool.computeVertexNormals(); sea.position.y = FULL + s.swell * .22;
    const p = s.lid, off = smooth(p / .3); const down = smooth((p - .5) / .5); lid.position.set(0, mix(H - LIP + .02 + off * (LIP + .1), .02, down) + Math.sin(Math.PI * clamp(p / .9)) * .5, back - .12 * off - .1 * down); lid.rotation.x = -smooth((p - .08) / .8) * 1.74 - Math.max(0, p - 1) * .9;
    const air = s.mode === 'air' ? s.turn : 1, e = air < 1 ? air : 1, bob = clamp((s.t - s.landed) * 1.2), settle = Math.exp(-(s.t - s.landed) * 1.9);
    icon.position.set(s.x, s.y + s.leap * 1.5, s.z + .05); const gx = (height(s.x + .5, s.z) - height(s.x - .5, s.z)), gz = (height(s.x, s.z + .5) - height(s.x, s.z - .5));
    icon.rotation.set(.34 + (1 - e) * -12.566 + (e === 1 ? gz * .6 + Math.sin(s.t * 1.5) * .035 * bob + Math.sin(s.t * 9) * .22 * settle : 0), -.42 + (1 - e) * 1.5 + (e === 1 ? Math.sin(s.t * .8) * .06 * bob : 0), e === 1 ? -gx * .6 + Math.sin(s.t * 1.15) * .04 * bob + Math.cos(s.t * 8) * .16 * settle : 0); icon.visible = s.y > FULL - .55; 
    for (const b of beads) { b.o.visible = b.on; if (!b.on) { b.o.scale.setScalar(1e-4); continue; } b.o.position.copy(b.p); if (b.flat) { const k = 1 - smooth(b.flat / .5); b.o.quaternion.identity(); b.o.scale.set(b.r * 1.7 * k + 1e-4, .006, b.r * 1.7 * k + 1e-4); } else { const sp = b.v.length(), l = Math.min(1.9, 1 + sp * .09); dir.copy(b.v).normalize(); q.setFromUnitVectors(UP, dir); b.o.quaternion.copy(q); b.o.scale.set(b.r / Math.sqrt(l), b.r * l, b.r / Math.sqrt(l)); } }
    group.position.y = Math.max(0, s.hop) * .6; group.scale.set(1 - s.hop * .25, 1 + s.hop * .5, 1 - s.hop * .25);
  };
  place();
  return { shiny: [wet, ...icon.children.map(c => c.material)], group, icon, lid, sea, beads, state: s, step, poke, place, open: on => { s.want = !!on; }, closed: () => !s.want && s.lid < .004 && s.view < .012 && Math.abs(s.viewV) < .05 && Math.abs(s.hop) < .01,
    swell: on => { s.swellTo = on ? 1 : 0; if (on) { poke(0, 0, 1, 9); splash(0, 0, .8, 14, 1.3); } }, reset: () => { h.fill(0); v.fill(0); s.leap = 0; s.swell = s.swellTo = 0; } };
}

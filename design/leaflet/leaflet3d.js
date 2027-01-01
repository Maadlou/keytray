// A printed sheet that folds in three. Lengths are in hundreds of pixels. Nothing here knows about the page, so the same folding also makes the model for the Ink file (model.mjs).
// wide: page 1 is the cover and swings open to the left, then page 3 to the right. tall (phones): page 1 lies still, 2 swings down from it, then 3 from 2.
import * as T from 'three';
const clamp = (k, a = 0, b = 1) => Math.max(a, Math.min(b, k)), mix = (a, b, k) => a + (b - a) * k, smooth = k => { k = clamp(k); return k * k * (3 - 2 * k); }, RAD = Math.PI / 180;
export const K = 26, CREASE = 4, THIN = .008; // columns in a page, how many of them turn the crease, and how thick the paper is

export function leaflet({ tall = false, W = 4, H = 5.88 } = {}) {
  const L = tall ? H : W, A = tall ? W : H, group = new T.Group(), sheet = new T.Group(); group.add(sheet);
  const make = (n, arc, flip) => { // arc is how much paper the crease takes; the outer fold needs more, as it goes around the inner one
    const at = [...Array(K + 1)].map((_, i) => i <= CREASE ? arc * i / CREASE : arc + (L - arc) * (i - CREASE) / (K - CREASE)), sides = [1, -1].map(side => { const g = new T.BufferGeometry(), v = (K + 1) * 2, uv = new Float32Array(v * 2), idx = [];
      for (let i = 0; i <= K; i++) for (let j = 0; j < 2; j++) { const k = at[i] / L, q = i * 2 + j; let u = tall ? j : flip ? 1 - k : k, w = tall ? 1 - k : j; if (side < 0) { if (tall) w = 1 - w; else u = 1 - u; } uv.set([u, w], q * 2); }
      for (let i = 0; i < K; i++) { const a = i * 2, t = [a, a + 2, a + 3, a, a + 3, a + 1]; idx.push(...((side > 0) !== flip ? t : t.reverse())); }
      g.setAttribute('position', new T.BufferAttribute(new Float32Array(v * 3), 3)); g.setAttribute('normal', new T.BufferAttribute(new Float32Array(v * 3), 3)); g.setAttribute('uv', new T.BufferAttribute(uv, 2)); g.setIndex(idx);
      const m = new T.Mesh(g, Object.assign(new T.MeshLambertMaterial({ color: 0xffffff }), { name: `Page ${n} ${side > 0 ? 'front' : 'back'}` })); m.name = m.material.name; m.castShadow = m.receiveShadow = true; m.frustumCulled = false; sheet.add(m); return m; });
    return { n, at, flip, sides, cols: at.map(() => [0, 0, 0]) }; };
  const P = { 1: make(1, tall ? 0 : .11, !tall), 2: make(2, tall ? .11 : 0, false), 3: make(3, .035, false) };
  // Walks along the paper from its crease: the crease turns to the angle, the rest of the page bends on a little
  const walk = (p, u, z, from, angle, bend) => { let pu = u, pz = z, was = from, s0 = 0; p.at.forEach((s, i) => { const arc = p.at[CREASE], f = s <= arc && arc ? mix(from, angle, s / arc) : angle + bend * (s - arc) / (L - arc), mid = (was + f) / 2; if (i) { pu += Math.cos(mid) * (s - s0); pz += Math.sin(mid) * (s - s0); } p.cols[i] = [pu, pz, f]; was = f; s0 = s; }); return [pu, pz, was]; };
  const put = p => { p.cols.forEach(([u, z, f], i) => p.sides.forEach((m, b) => { const up = b ? -1 : 1, nu = -Math.sin(f), nz = Math.cos(f), U = u + (b ? -nu * THIN : 0), Z = z + (b ? -nz * THIN : 0), P3 = m.geometry.attributes.position, N3 = m.geometry.attributes.normal; for (let j = 0; j < 2; j++) { const q = i * 2 + j, v = (j - .5) * A; if (tall) { P3.setXYZ(q, v, 1.5 * L - U, Z); N3.setXYZ(q, 0, -nu * up, nz * up); } else { const d = p.flip ? -1 : 1; P3.setXYZ(q, U * d, v, Z); N3.setXYZ(q, nu * up * d, 0, nz * up); } } })); p.sides.forEach(m => { m.geometry.attributes.position.needsUpdate = m.geometry.attributes.normal.needsUpdate = true; }); };
  const s = { want: false, t: 0, held: 0, a: 0, av: 0, b: 0, bv: 0, printed: 0, lift: [0, 0], liftTo: [0, 0] }, SHUT = 179.55 * RAD, REST = (tall ? 10 : 16) * RAD;
  const place = (draw = true) => {
    const turn = k => mix(SHUT, REST, k), drag = (v, k) => clamp(v * (SHUT - REST) * .17, -.95, .95) * (1 - .25 * clamp(k)), ease = k => smooth(k * 1.15 - .15);
    // The loose edge comes along late, so a page bends against the way it moves. Open, it relaxes towards the table. Shut, the cover springs up a touch.
    const above = (bend, angle, gap = 0) => Math.min(bend, (Math.PI - angle) * 1.4 - gap); // never lower than the page it lies on
    const first = above(drag(s.av, s.a) - mix(.055, REST * .8, ease(s.a)) + s.lift[0], turn(s.a), .03), second = above(drag(s.bv, s.b) - REST * .8 * ease(s.b) + s.lift[1], mix(tall ? SHUT : 179.8 * RAD, REST, s.b));
    if (tall) { walk(P[1], 0, 0, 0, 0, 0); const [u, z, f] = walk(P[2], L, 0, 0, turn(s.a), first * .8); walk(P[3], u, z, f, f + mix(SHUT, -REST * .9, s.b) , second); } else { walk(P[2], -L / 2, 0, 0, 0, 0); walk(P[1], L / 2, 0, 0, turn(s.a), first); walk(P[3], L / 2, 0, 0, mix(179.8 * RAD, REST, s.b), second); }
    if (draw) for (const p of Object.values(P)) put(p); const o = ease(s.a * .8 + s.b * .2); sheet.rotation.z = mix(tall ? -.014 : -.11, 0, o); sheet.position.z = mix(.1, .16, o) + Math.sin(Math.PI * clamp(s.a)) * .22; };
  const spring = (k, goal, K1, C1, dt) => { s[k + 'v'] += ((goal - s[k]) * K1 - s[k + 'v'] * C1) * dt; s[k] += s[k + 'v'] * dt; if (s[k] < 0) { s[k] = 0; s[k + 'v'] *= -.12; } };
  const step = (dt, draw = true) => { s.t += dt; s.held = s.want ? s.held + dt : 0; const o = s.want; spring('a', o ? (s.held > .2 ? 1 : 0) : s.b < .2 ? 0 : 1, 17, 6.3, dt); spring('b', o ? (s.a > .5 ? 1 : 0) : 0, o ? 18 : 26, o ? 6.2 : 8.6, dt); s.printed = clamp(s.printed + (o && s.b > .72 ? dt / 1.5 : o ? 0 : -dt * 2.5)); for (const i of [0, 1]) s.lift[i] += (s.liftTo[i] - s.lift[i]) * dt * 7; place(draw); };
  place(); return { group, sheet, pages: P, state: s, step, stepBones: dt => step(dt, false), place, L, A, tall, open: on => { s.want = !!on; }, still: () => Math.abs(s.av) + Math.abs(s.bv) < .002 && Math.abs(s.lift[0] - s.liftTo[0]) + Math.abs(s.lift[1] - s.liftTo[1]) < .001 && (s.want ? s.printed === 1 && s.b > .99 : s.a < .002 && s.printed === 0) };
}

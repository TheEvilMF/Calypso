// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What the hand does on the car: slide a sticker over the body, size it, turn it, and the frame with its handles that lies ON the body.  Only numbers in car space (X right, Y forward, Z up), nothing is drawn here.
// view = { up, dir } of the camera (dir = from the eye into the picture).  A "place" is that of engine2d.md 3: {at, out, up, size, limit, reach, through}
import { V } from './gl.js'; import { table, there, back } from './wrap.js';
const tangent = (v, n) => V.sub(v, V.mul(n, V.dot(v, n))), r3 = v => v.map(x => Math.round(x * 1000) / 1000);
export const turned = (v, n, a) => { const c = Math.cos(a), s = Math.sin(a); return V.add(V.mul(v, c), V.mul(V.cross(n, v), s)); };                     // v (at right angles to n) turned about n, against the clock as seen from outside
export const angle = (a, b, n) => Math.atan2(V.dot(V.cross(a, b), n), V.dot(a, b));

// The body without the small things that stand off it (guns, mirrors, spikes): the hand goes on behind them instead of climbing over them. ray = {o, d} of the pointer
// on(part) = only this part: a sticker that is small enough to lie ON a mirror or a spoiler stays there, a larger one goes on behind it
export const body = e => { const P = e.panels, f = t => { const q = P.list[P.of[t]]; return q.name !== 'details' && !q.loose; }; f.on = q => t => P.list[P.of[t]] === q; return f; };
export const touch = (e, ray) => e.car.ray(ray.o, ray.d, 1e9, body(e)) || e.car.ray(ray.o, ray.d);

// The way a sticker of this size looks at this spot: the bodywork averaged over its area. Gaps, vents and rivets do not make it tremble, and it rolls evenly round a corner
const RING = [[0, 0, 1]]; for (const [r, n] of [[.22, 6], [.42, 10]]) for (let i = 0; i < n; i++) { const a = (i + r) / n * 6.2832; RING.push([Math.cos(a) * r, Math.sin(a) * r, 1 - r]); }
// Looked at again from the direction found, until it stays: a hole, a vent or the edge of a panel under the pointer then hardly counts. -> {out, at}: at lies on the bodywork AROUND the pointer, not at the bottom of the vent
export function facing(car, p, n, size, want) {
  const m = Math.min(size[0], size[1], car.radius * .8); let out = n, dep = [];
  for (let k = 0; k < 4; k++) { const x = V.norm(V.cross(Math.abs(out[2]) < .9 ? [0, 0, 1] : [0, 1, 0], out)), y = V.cross(out, x); let s = [0, 0, 0]; dep = [];
    for (const [a, b, w] of RING) { const o = V.add(V.add(p, V.mul(x, a * m)), V.mul(y, b * m)), h = car.ray(V.add(o, V.mul(out, m * .7 + .3)), V.mul(out, -1), m * 1.6 + .7, want); if (h && V.dot(h.n, out) > .25) { s = V.add(s, V.mul(h.n, w)); dep.push(V.dot(V.sub(h.p, p), out)); } }
    if (V.len(s) < 1e-6) break; s = V.norm(s); const same = V.dot(s, out); out = s; if (same > .9995) break; }
  dep.sort((a, b) => a - b); return { out, at: dep.length ? V.add(p, V.mul(out, dep[dep.length >> 1])) : p }; }
// from one place towards another (k = 0..1): the editor lets the sticker follow the hand in about 80 ms, k = 1 - exp(-dt / 25 ms); on release it takes the place itself
export const ease = (a, b, k) => { const l = (x, y) => V.add(x, V.mul(V.sub(y, x), k)), out = V.norm(l(a.out, b.out)); return { ...b, at: l(a.at, b.at), out, up: V.dot(a.up, b.up) < -.6 ? b.up : V.norm(tangent(l(a.up, b.up), out)) }; };

// "Upright" at this spot. On the sides: up. On hood, roof and trunk: the one of the four directions of the car that points away from the person looking at it, so a picture is never upside down for him
export const flatTop = (out, was) => Math.abs(out[2]) > (was === undefined ? .72 : was ? .62 : .82);                          // .62 / .82: near the edge between side and top it does not jump to and fro
export function upright(out, view, top) {
  if (!top) return V.norm(tangent([0, 0, 1], out)); let best = null, w = -1e9; const k = V.dot(view.dir, out), u = Math.abs(k) > .05 ? V.sub(view.up, V.mul(view.dir, V.dot(view.up, out) / k)) : view.up;
  for (const a of [[0, -1, 0], [0, 1, 0], [1, 0, 0], [-1, 0, 0]]) { const d = V.dot(V.norm(tangent(u, out)), V.norm(tangent(a, out))) + (a[1] ? .12 : 0); if (d > w) { w = d; best = a; } } return V.norm(tangent(best, out)); }   // .12: along the car rather than across it

// take it in the hand ... and move it to another spot. hit = car.ray(...) under the pointer (+ the distance pointer - middle of the sticker at the start). The turn the player gave it stays
export function take(place, view) { const top = flatTop(place.out), out = V.norm(place.out); return { place, view, top, turn: angle(upright(out, view, top), V.norm(tangent(place.up, out)), out) }; }
export function slide(car, hand, hit, o = {}) {
  const p = hand.place, L = hit.panel, want = L && L.loose && o.want && o.want.on && Math.max(...p.size) <= 1.25 * Math.max(...L.hi.map((v, i) => v - L.lo[i])) ? o.want.on(L) : o.want, { out, at } = facing(car, hit.p, hit.n, p.size, want), top = flatTop(out, hand.now === undefined ? hand.top : hand.now); hand.now = top; let a = hand.turn; if (top !== hand.top) a -= Math.round(a / (Math.PI / 2)) * Math.PI / 2;          // from the hood to the door: a picture that lay straight stands straight again, a slanted one keeps its slant
  let q = { ...p, at, out, up: turned(upright(out, hand.view, top), out, a) }; const lines = []; if (!o.free) { const s = snap(q, o); q = s.place; lines.push(...s.lines); } return { place: { ...q, at: r3(q.at), out: V.norm(r3(q.out)), up: V.norm(r3(q.up)) }, lines }; }

// snaps: middle of the car, straight (0 / 90 degrees), height and length of others. tol in units (feet). lines = what to show for it
export function snap(p, o = {}) {
  const tol = o.tol || .12, lines = []; let { at, out, up } = p; if (Math.abs(at[0]) < tol && Math.abs(out[0]) < .5) { at = [0, at[1], at[2]]; out = V.norm([0, out[1], out[2]]); lines.push({ kind: 'middle' }); }
  up = V.norm(tangent(up, out)); const base = flatTop(out) ? V.norm(tangent([0, 1, 0], out)) : V.norm(tangent([0, 0, 1], out)), a = angle(base, up, out), k = Math.round(a / (Math.PI / 2)) * Math.PI / 2; if (Math.abs(a - k) < (o.degrees || 4) * Math.PI / 180) { if (Math.abs(a - k) > 1e-4) lines.push({ kind: 'straight' }); up = turned(base, out, k); }
  for (const q of o.others || []) { if (Math.abs(q.at[2] - at[2]) < tol && Math.abs(out[2]) < .7 && q.at !== at) { at = [at[0], at[1], q.at[2]]; lines.push({ kind: 'height', of: q }); break; } } return { place: { ...p, at, out, up }, lines }; }

// "wrapped" stickers: the table of wrap.js for this place, or null
export function foilOf(car, p) { if (!p.wrap || p.through) return null; const out = V.norm(p.out), up = V.norm(tangent(p.up, out)); return table(car, { at: p.at, out, up, right: V.cross(up, out) }, p.size); }
// the point of the body under the pointer -> its place on the sticker, [right, up] from the middle, measured on the metal. For the handles; null = the pointer is off the body, then inPlane()
export function grip(car, p, ray, want, foil = foilOf(car, p)) { const hit = car.ray(ray.o, ray.d, 1e9, want); if (!hit) return null; const out = V.norm(p.out), up = V.norm(tangent(p.up, out)), d = V.sub(hit.p, p.at), x = V.dot(d, V.cross(up, out)), y = V.dot(d, up); if (!foil) return [x, y]; const [w, h] = p.size, t = there(foil, x / w + .5, .5 - y / h); return [(t[0] - .5) * w, (.5 - t[1]) * h]; }

// ---- the frame: pointer ray -> place in the plane of the sticker, [right, up] from its middle
export const inPlane = (p, ray) => { const out = V.norm(p.out), k = V.dot(ray.d, out); if (Math.abs(k) < .02) return null; const t = V.dot(V.sub(p.at, ray.o), out) / k, q = V.sub(V.add(ray.o, V.mul(ray.d, t)), p.at), up = V.norm(tangent(p.up, out)); return [V.dot(q, V.cross(up, out)), V.dot(q, up)]; };
// h = handle [-1|0|1, -1|0|1] (corner or edge), a / b = pointer in the plane at the start and now. Corner: keeps the form (free = not); edge: stretches. centre = the middle stays, else the opposite side
export function resize(p, h, a, b, o = {}) {
  const [w, g] = p.size, k = o.centre ? 2 : 1, d = [(b[0] - a[0]) * h[0] * k, (b[1] - a[1]) * h[1] * k]; let W = Math.max(.02, w + d[0]), H = Math.max(.02, g + d[1]); if (h[0] && h[1] && !o.free) { const f = Math.max(.02, ((w + d[0]) * w + (g + d[1]) * g) / (w * w + g * g)); W = w * f; H = g * f; } else { if (!h[0]) W = w; if (!h[1]) H = g; }
  const up = V.norm(tangent(p.up, p.out)), right = V.cross(up, p.out), at = o.centre ? p.at : V.add(p.at, V.add(V.mul(right, (W - w) / 2 * h[0]), V.mul(up, (H - g) / 2 * h[1]))); return { ...p, at: r3(at), size: [Math.round(W * 1000) / 1000, Math.round(H * 1000) / 1000] }; }
// the same for any sticker on the car, also a wrapped one: a, b from grip() (inPlane() when the pointer is off the body); the opposite corner or edge stays where it is ON THE METAL
export function resizeOn(car, p, h, a, b, o = {}) {
  const q = resize(p, h, a, b, o), f0 = foilOf(car, p); if (!f0 || o.centre) return q; const out = V.norm(p.out), up = V.norm(tangent(p.up, out)), right = V.cross(up, out), spot = (P, F, x, y) => { const g = back(F, .5 + x / 2, .5 - y / 2); return V.add(P.at, V.add(V.mul(right, (g[0] - .5) * P.size[0]), V.mul(up, (.5 - g[1]) * P.size[1]))); };          // place of a corner (-1..1), seen from the projector
  const lay = at => { const s = car.ray(V.add(at, V.mul(out, car.radius)), V.mul(out, -1), car.radius * 2, o.want); return s ? s.p : at; }, fix = spot(p, f0, -h[0], -h[1]); let r = { ...q, at: lay(q.at) };
  for (let k = 0; k < 3; k++) { const d = V.sub(fix, spot(r, foilOf(car, r), -h[0], -h[1])), x = V.dot(d, right), y = V.dot(d, up); if (Math.abs(x) + Math.abs(y) < .004) break; r = { ...r, at: lay(V.add(r.at, V.add(V.mul(right, x), V.mul(up, y)))) }; } return { ...r, at: r3(r.at) }; }
export function turn(p, a, b, o = {}) { let t = Math.atan2(b[1], b[0]) - Math.atan2(a[1], a[0]); const out = V.norm(p.out); let q = { ...p, up: V.norm(r3(turned(V.norm(tangent(p.up, out)), out, t))) }; if (o.step) { const base = V.norm(tangent(flatTop(out) ? [0, 1, 0] : [0, 0, 1], out)), s = o.step * Math.PI / 180, k = Math.round(angle(base, q.up, out) / s) * s; q.up = turned(base, out, k); return q; } return o.free ? q : snap(q, { tol: 0, degrees: 3 }).place; }

// the frame on the body: four sides, each n points {p, on}; on = false where the picture hangs over an edge into the air.  corners (4), edges (4), handle for turning
export function frame(car, p, n = 14, want) {
  const foil = foilOf(car, p);
  const out = V.norm(p.out), up = V.norm(tangent(p.up, out)), right = V.cross(up, out), w = p.size[0] / 2, h = p.size[1] / 2, R = p.through ? car.radius * 2 : (p.reach || .35) + Math.max(w, h) * .9, pt = (x, y) => { if (foil) { const f = back(foil, .5 + x / 2, .5 - y / 2); x = f[0] * 2 - 1; y = 1 - f[1] * 2; } const q = V.add(V.add(p.at, V.mul(right, x * w)), V.mul(up, y * h)), s = car.ray(V.add(q, V.mul(out, R)), V.mul(out, -1), R * 2, want); return s ? { p: V.add(s.p, V.mul(s.n, .012)), n: s.n, on: true } : { p: q, n: out, on: false }; };
  const C = [[-1, 1], [1, 1], [1, -1], [-1, -1]], sides = C.map((a, i) => { const b = C[(i + 1) % 4]; return Array.from({ length: n + 1 }, (_, k) => pt(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n)); });
  return { sides, corners: C.map((c, i) => ({ h: c, ...sides[i][0] })), edges: C.map((c, i) => ({ h: [(c[0] + C[(i + 1) % 4][0]) / 2, (c[1] + C[(i + 1) % 4][1]) / 2], ...sides[i][n >> 1] })), turn: pt(0, 1 + .28 / Math.max(h, .15)) }; }

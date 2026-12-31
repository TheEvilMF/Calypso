// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Ready places on any car, made from its panels: what a template ("Look") needs so that ONE recipe fits all cars, and what move.js needs to put a design on another car.  { side, hood, roof, trunk, door, tail, nose ... } -> {at, out, up, size}
// Only surface that takes paint counts (carbon, glass and bare metal hardly), so a picture lands where it can be seen.
import { V } from './gl.js';
export function places(e) {
  const { car, panels: P } = e, o = {}, T = new Map(), like = P.zones.like || {}, mid = p => !p.side, paint = e.panelPaint || (() => 1);
  for (let t = 0; t < car.nTri; t++) { if (!car.seen[t]) continue; const c = [0, 1, 2].map(k => (car.pos[car.tri[t * 3] * 3 + k] + car.pos[car.tri[t * 3 + 1] * 3 + k] + car.pos[car.tri[t * 3 + 2] * 3 + k]) / 3), p = P.list[P.at(t, c)]; if (p.side === 'left' || p.name === 'details' || p.name === 'underside') continue; const n = [car.fn[t * 3], car.fn[t * 3 + 1], car.fn[t * 3 + 2]], w = car.seen[t] * (.06 + paint(t)); if (!T.has(p.name)) T.set(p.name, []); const L = T.get(p.name); L.push([c, n, w]); if (mid(p)) { L.mid = true; L.push([[-c[0], c[1], c[2]], [-n[0], n[1], n[2]], w]); } }
  const pct = (a, q) => { a.sort((x, y) => x[0] - y[0]); const s = a.reduce((x, y) => x + y[1], 0); let k = 0; for (const [v, w] of a) if ((k += w) >= s * q) return v; return a.length ? a[a.length - 1][0] : 0; };
  // want = the way the place should look; the surface that looks that way counts
  const frame = (L, want, up) => { let n = [0, 0, 0]; for (const [, m, w] of L) if (V.dot(m, want) > .45) n = V.add(n, V.mul(m, w)); if (V.len(n) < 1e-9) return null; if (L.mid && Math.abs(want[0]) < .5) n[0] = 0; n = V.norm(n); up = V.norm(V.sub(up, V.mul(n, V.dot(up, n)))); const r = V.cross(up, n), F = L.filter(x => V.dot(x[1], n) > .6); if (!F.length) return null; const a = F.map(x => [V.dot(x[0], r), x[2]]), b = F.map(x => [V.dot(x[0], up), x[2]]), c = F.map(x => [V.dot(x[0], n), x[2]]), A = [pct(a, .03), pct(a, .97)], B = [pct(b, .03), pct(b, .97)], q = V.add(V.add(V.mul(r, (A[0] + A[1]) / 2), V.mul(up, (B[0] + B[1]) / 2)), V.mul(n, pct(c, .9))); if (A[1] - A[0] < .15 || B[1] - B[0] < .15) return null; const h = car.ray(V.add(q, V.mul(n, car.radius)), V.mul(n, -1)); return { at: h ? h.p : q, out: n, up, size: [A[1] - A[0], B[1] - B[0]] }; };
  const U = [0, 0, 1], F = [0, 1, 0], B = [0, -1, 0], R = [1, 0, 0], WANT = { hood: [U, B], roof: [U, F], trunk: [U, F], nose: [F, U], tail: [B, U] };
  for (const [k, L] of T) { const [w, u] = WANT[k] || [R, U], f = frame(L, w, u); if (f) o[k] = f; }
  const sides = like.side || ['door', 'front fender', 'rear fender', 'sill', 'side frame'], S = sides.flatMap(k => T.get(k) || []).filter(x => x[0][0] > 0), s = frame(S, R, U); if (s) o.side = s;
  for (const k in like) if (k !== 'side') { const L = T.get(like[k]), [w, u] = WANT[k] || [R, U], f = L && frame(L, w, u); if (f) o[k] = f; }
  if (!o.door && o.side) o.door = { ...o.side, size: [o.side.size[0] * .3, o.side.size[1] * .6] };
  return o; }
// a picture of the form w:h as large as it fits (k = share of the place)
export const fit = (p, asp, k = 1, o = {}) => { const s = Math.min(p.size[0] / asp, p.size[1]) * k; return { at: p.at, out: p.out, up: p.up, size: [s * asp, s], ...o }; };
export const fill = (p, kx = 1, ky = kx, o = {}) => ({ at: p.at, out: p.out, up: p.up, size: [p.size[0] * kx, p.size[1] * ky], ...o });

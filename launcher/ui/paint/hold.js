// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What is in hand on the car: the frame that lies on the metal, its handles, moving, sizing, turning, the small bar below it, and clicks on what lies on the car. Same functions as a drawer, always on; true = taken, the camera does not get it.
// Works on the flat sheet too: only P.ray, P.hit, P.at (P.lens) are used. A full page that wants it calls down/move/up/wheel/key itself.
//   hold.start(P)           once after P.start
//   hold.quiet(true|false)  no frame, no bar (while a brush is at work on the sticker in hand)
//   lay(P, hit, size, o)    the place for something new of this size at P.hit(ev): upright for who looks at it, snapped -> { place, lines }
import { V } from './engine/gl.js'; import { newId } from './engine/doc.js'; import { el, icon } from './ui.js'; import { dress, partOf, reach, stage as xy } from './dr.js'; import { wire } from './drop.js';
import { body, take, slide, ease, grip, inPlane, resizeOn, turn, turned, frame, foilOf, upright, flatTop } from './engine/hands.js';
const RAD = Math.PI / 180, R = v => [-v[0], v[1], v[2]], twin = p => ({ ...p, at: R(p.at), out: R(p.out), up: R(p.up) }), LAST = ['wear', 'original', 'dirt'], FLAT = .7;
const N = (tag, cls, a = {}) => { const n = document.createElementNS('http://www.w3.org/2000/svg', tag); if (cls) n.setAttribute('class', cls); for (const k in a) n.setAttribute(k, a[k]); return n; };
export const laid = l => !!(l && l.place && !l.place.flat);      // what has a place on the car (not: a whole sheet, a colour, a brush)
const tangent = (v, n) => V.norm(V.sub(v, V.mul(n, V.dot(v, n)))), far = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]), clamp = (v, a, b) => Math.min(b, Math.max(a, v));
let S = null;

// ---------------------------------------------------------------- places
const others = (P, id) => P.doc.layers.filter(l => l.id !== id && laid(l) && !l.hidden && Math.abs(l.place.out[2]) < FLAT).map(l => l.place);
export function lay(P, hit, size, o = {}) { const view = P.camera(), out = hit.n, top = flatTop(out), hand = o.hand || { place: { at: hit.p, out, up: upright(out, view, top), size, limit: 78, reach: .35, ...o.place }, view, top, turn: 0 }; return { ...slide(P.e.car, hand, hit, { want: body(P.e), free: o.free, tol: o.tol || .2, others: others(P, o.id) }), hand }; }
// the way "right" and "up" on the screen mean on the metal, along the lines of the car
function ways(P, p) { const c = P.camera(), rt = V.cross(c.dir, c.up), A = Math.abs(p.out[2]) > FLAT ? [[1, 0, 0], [0, 1, 0]] : [[0, 1, 0], [0, 0, 1]].map((a, i) => i ? a : Math.abs(p.out[0]) > FLAT ? a : [1, 0, 0]), B = A.flatMap(a => [a, V.mul(a, -1)]).map(a => tangent(a, p.out)), best = v => B.reduce((m, a) => V.dot(a, v) > V.dot(m, v) ? a : m), r = best(rt), u = B.filter(a => Math.abs(V.dot(a, r)) < .5).reduce((m, a) => V.dot(a, c.up) - V.dot(a, c.dir) * .2 > V.dot(m, c.up) - V.dot(m, c.dir) * .2 ? a : m); return { r, u }; }
const onMetal = (P, p, at) => { const h = P.e.car.ray(V.add(at, V.mul(p.out, 1)), V.mul(p.out, -1), 2, S.want); return h ? h.p : at; }, round = p => ({ ...p, at: p.at.map(v => Math.round(v * 1000) / 1000) });
// the place as it is seen: a mirrored sticker lies on both sides, the frame lies on the one that faces the camera
function seen(P, l) {
  if (!l.mirror || l.mirror === 'off') S.twin = false;
  else if (P.lens) { const a = P.at(l.place.at, l.place.out), b = P.at(R(l.place.at), R(l.place.out)); if (!a !== !b) S.twin = !a; }
  else { const eye = P.view.eye(), f = p => V.dot(p.out, V.norm(V.sub(eye, p.at))), a = f(l.place), b = f(twin(l.place)); if (b > a + .15) S.twin = true; else if (a > b + .15) S.twin = false; }
  return S.twin ? twin(l.place) : l.place; }
// l.follow: a dropped picture stays inside the part it lies on, and goes along to the next one
export const inside = (P, l, p) => { if (!l.follow) return l.parts; const q = partOf(P, p); return !q || l.parts && l.parts.length === 1 && l.parts[0] === q.name ? l.parts : [q.name]; };
const write = (P, p, label = '', key = null) => { const q = S.twin ? twin(p) : p; P.edit(P.hand, l => ({ ...l, place: q, parts: inside(P, l, q) }), label, key); };
const foil = () => S.f.foil === undefined ? S.f.foil = foilOf(S.P.e.car, S.f.p) : S.f.foil;
function form(P, l) { const p = seen(P, l); if (!S.f || S.f.of !== l.place || S.f.twin !== S.twin) S.f = { of: l.place, twin: S.twin, p, ...calm(frame(P.e.car, p, 14, S.want), p) }; return S.f; }
// a frame across a window, a vent or a wheel arch does not fall into the hole: it spans it, as the foil does (dashed there)
function calm(f, p) { const L = f.sides.flatMap((s, i) => s.slice(0, -1).map(q => ({ q, w: p.size[i % 2] / (s.length - 1) }))), n = L.length, d = L.map(({ q }) => q.on ? V.dot(V.sub(q.p, p.at), p.out) : -1e9), e = [...d], T = 1.4; if (!d.some(v => v > -1e8)) return f; for (let k = 0; k < 2; k++) for (let i = 0; i < 2 * n; i++) { const a = i % n, b = (a + 1) % n; e[b] = Math.max(e[b], e[a] - T * L[a].w); } for (let k = 0; k < 2 * n; k++) { const b = (2 * n - 1 - k) % n, a = (b + 1) % n; e[b] = Math.max(e[b], e[a] - T * L[b].w); }
  L.forEach(({ q }, i) => { const u = V.dot(V.sub(q.p, p.at), p.out); if (e[i] - u > .06 || !q.on) { q.p = V.add(q.p, V.mul(p.out, Math.min(e[i], q.on ? 1e9 : .02) - u)); q.on = false; } }); for (const [i, s] of f.sides.entries()) s[s.length - 1] = f.sides[(i + 1) % 4][0]; f.corners.forEach((c, i) => Object.assign(c, f.sides[i][0])); f.edges.forEach((c, i) => Object.assign(c, f.sides[i][f.sides[i].length >> 1])); return f; }
// is the pointer on the sticker? between the letters of a text counts too
function on(P, ev, l) { const h = P.hit(ev); if (!h) return false; const { p } = form(P, l), g = grip(P.e.car, p, P.ray(ev), S.want, foil()); return !!g && Math.abs(g[0]) <= p.size[0] / 2 && Math.abs(g[1]) <= p.size[1] / 2 && (p.through || V.dot(h.n, p.out) > (p.wrap ? -.2 : Math.cos((p.limit || 78) * RAD))) && Math.abs(V.dot(V.sub(h.p, p.at), p.out)) < Math.max(p.size[0], p.size[1]) * .75 + (p.reach || .35); }
const free = l => laid(l) && !l.hidden && !l.lock;

// ---------------------------------------------------------------- the frame
function build(P) {
  const g = N('g', 'dr-frame'), p = {}; for (const k of ['metal', 'air', 'back']) { p[k + 'D'] = N('path', 'd ' + k); p[k] = N('path', 'l ' + k); g.append(p[k + 'D'], p[k]); } p.stemD = N('path', 'stem d'); p.stem = N('path', 'stem'); p.snap = N('path', 'snap'); const q = N('g', 'grips'); q.append(p.stemD, p.stem);
  const box = r => N('rect', '', { x: -r, y: -r, width: 2 * r, height: 2 * r, rx: 1.5 }); p.corner = [0, 1, 2, 3].map(() => box(7)); p.edge = [0, 1, 2].map(() => box(5)); p.turn = N('g'); const a = N('g', 'arrow', { transform: 'translate(-7.5 -7.5) scale(.625)' }); a.innerHTML = icon('turn').innerHTML; p.turn.append(N('circle', '', { r: 13 }), a); q.append(...p.corner, ...p.edge, p.turn); g.append(q, p.snap); P.over.append(g); return { g, p }; }
function bar(P) {
  const n = el('div', 'dr-tip'), b = {}, add = (k, tip, f) => { const x = el('button', '', '', { click() { f(P.layer()); P.done(); } }); x.append(icon(k)); x.title = tip; b[k] = x; n.append(x); }; add('flip', 'Flip (H)', l => flip(P, l)); add('both', 'On both sides (M)', l => sides(P, l)); add('dup', 'Copy (Ctrl + D)', l => double(P, l, true)); add('lock', 'Lock', l => P.edit(l.id, x => ({ ...x, lock: !x.lock }), l.lock ? 'Unlock' : 'Lock')); add('bin', 'Remove (Del)', l => P.remove(l.id));
  n.addEventListener('pointerdown', e => e.preventDefault()); n.addEventListener('mousedown', e => e.preventDefault()); n.hidden = true; P.over.parentNode.append(n); return { n, b }; }
const show = (n, a) => a ? (n.removeAttribute('display'), n.setAttribute('transform', `translate(${a[0].toFixed(1)} ${a[1].toFixed(1)})`)) : n.setAttribute('display', 'none');
// where the frame is on the stage: { x0, y0, x1, y1, corner: its upper right one } or null (for a box that stands beside it)
export const where = () => S && S.shown && S.box || null;
function hide() { S.box = null; if (!S.shown) return; S.shown = false; S.g.setAttribute('display', 'none'); S.tip.n.hidden = true; S.grips = []; }
function draw() {
  const { P, p } = S; S.stale = false; const l = P.e && P.layer(); if (!laid(l) || l.hidden || S.quiet) return hide();
  if (!S.warm && P.view && !P.view.picker && !P.lens) S.warm = requestIdleCallback(() => { if (!S) return; S.warm = 0; if (P.view && P.view.car && !P.view.picker) P.view.pick(.5, .5); }, { timeout: 1500 });      // what lies in front of the paint is sorted once (70 ms): in a quiet moment, not at the first step of a drag
  const f = form(P, l), car = P.e.car, eye = P.lens ? null : P.view.eye(), clear = q => { if (!eye) return true; const d = V.sub(q, eye), z = V.len(d); return !car.ray(eye, V.mul(d, 1 / z), z - .12); };
  const spot = q => { const a = P.at(q.p, q.n); return a ? [a[0], a[1], clear(q.p)] : null; }, pts = f.sides.map(s => s.map(spot)), D = { metal: '', air: '', back: '' }, fx = v => v.toFixed(1); let long = 1e9; if (P.lens) { const L = pts.flatMap(s => s.slice(1).map((b, i) => b && s[i] ? far(b, s[i]) : 0)).sort((a, b) => a - b); long = Math.max(14, L[L.length >> 1] * 5); }      // on the sheet the metal is cut up: no line from one piece to the next
  let last = '', end = null; pts.forEach((s, j) => { for (let i = 0; i + 1 < s.length; i++) { const a = s[i], b = s[i + 1]; if (!a || !b || far(a, b) > long) { last = ''; continue; } const k = !(a[2] && b[2]) ? 'back' : f.sides[j][i].on && f.sides[j][i + 1].on ? 'metal' : 'air'; D[k] += (k === last && end && far(end, a) < .01 ? '' : `M${fx(a[0])} ${fx(a[1])}`) + `L${fx(b[0])} ${fx(b[1])}`; last = k; end = b; } });
  for (const k in D) { p[k].setAttribute('d', D[k]); p[k + 'D'].setAttribute('d', D[k]); }
  const mid = pts.map(s => s[s.length >> 1]), c = P.at(f.p.at, f.p.out), G = [], ok = a => a && a[2] ? a : null, add = (kind, n, a, h, r) => { show(n, a); if (a && !l.lock) G.push({ kind, x: a[0], y: a[1], h, r, a: c ? Math.atan2(a[1] - c[1], a[0] - c[0]) : 0 }); }, all = pts.flat().filter(ok), w = all.length ? Math.max(...all.map(a => a[0])) - Math.min(...all.map(a => a[0])) : 0, h = all.length ? Math.max(...all.map(a => a[1])) - Math.min(...all.map(a => a[1])) : 0, small = Math.max(4, Math.min(1, Math.min(w, h) / 60) * 13);
  let t = null; const T = P.at(f.turn.p, f.turn.n), M = mid[0], H = pts[0].length >> 1, m = M && pts[0].map((a, i) => [ok(a), Math.abs(i - H)]).filter(a => a[0]).sort((a, b) => a[1] - b[1]).map(a => a[0])[0] || null; if (m) { /* the middle of the top may lie behind a gun or a pillar: the handle stands beside it then */ let d = c && far(c, M) > 3 ? [M[0] - c[0], M[1] - c[1]] : T ? [T[0] - M[0], T[1] - M[1]] : [0, -1], z = Math.hypot(...d); if (T && far(T, M) > 6) { d = [T[0] - M[0], T[1] - M[1]]; z = Math.hypot(...d); } const k = clamp(T ? far(T, M) : 46, 40, 62) / z; t = [m[0] + d[0] * k, m[1] + d[1] * k, true]; }
  add('turn', p.turn, t, null, 17); f.corners.forEach((q, i) => add('corner', p.corner[i], ok(pts[i][0]), q.h, small)); f.edges.slice(1).forEach((q, i) => add('edge', p.edge[i], ok(mid[i + 1]), q.h, small)); const stem = t ? `M${fx(m[0])} ${fx(m[1])}L${fx(t[0])} ${fx(t[1])}` : ''; p.stem.setAttribute('d', stem); p.stemD.setAttribute('d', stem); S.grips = G;
  p.snap.setAttribute('d', S.job && S.job.lines ? S.job.lines.map(q => line(P, f.p, q, spot)).join('') : '');
  S.g.setAttribute('class', 'dr-frame' + (P.lens ? ' lens' : '') + (l.lock ? ' locked' : '')); S.g.removeAttribute('display'); S.shown = true; S.box = all.length ? { x0: Math.min(...all.map(a => a[0])), x1: Math.max(...all.map(a => a[0])), y0: Math.min(...all.map(a => a[1])), y1: Math.max(...all.map(a => a[1])), corner: ok(pts[1][0]) || [Math.max(...all.map(a => a[0])), Math.min(...all.map(a => a[1]))] } : null; if (S.g !== P.over.lastChild && !P.over.lastChild.hasAttribute('pointer-events')) P.over.append(S.g);
  // the small bar: below the lowest place of the frame, above it when there is no room
  const n = S.tip.n; n.classList.toggle('lens', !!P.lens); if (!all.length || S.job && S.job.began) { n.hidden = true; return; } const low = Math.max(...all.map(a => a[1])), top = Math.min(...all.map(a => a[1]), t ? t[1] - 13 : 1e9), X = clamp((Math.min(...all.map(a => a[0])) + Math.max(...all.map(a => a[0]))) / 2, 514, 1143), Y = low + 16 <= 852 ? low + 16 : top - 54 >= 142 ? top - 54 : 852;
  n.style.left = (X / 16).toFixed(3) + '%'; n.style.top = (Y / 10).toFixed(3) + '%'; n.hidden = false; S.tip.b.both.classList.toggle('on', !!l.mirror && l.mirror !== 'off'); S.tip.b.lock.classList.toggle('on', !!l.lock); S.tip.b.flip.classList.toggle('on', !!l.flip); }
// a thin line for what it has snapped to
function line(P, p, q, spot) { const y = tangent([0, 1, 0], p.out), [d, a] = q.kind === 'middle' ? [Math.abs(p.out[1]) > .9 ? tangent([0, 0, 1], p.out) : y, Math.max(...p.size) / 2 + 1.6] : q.kind === 'straight' ? [p.up, p.size[1] / 2 + .5] : [Math.abs(p.out[1]) > .9 ? tangent([1, 0, 0], p.out) : y, p.size[0] / 2 + 2.2], n = 28; let s = '', pen = false; for (let i = 0; i <= n; i++) { const at = V.add(p.at, V.mul(d, a * (2 * i / n - 1))), h = P.e.car.ray(V.add(at, V.mul(p.out, 1.5)), V.mul(p.out, -1), 3, S.want), z = h && spot({ p: V.add(h.p, V.mul(h.n, .012)), n: h.n }); if (!z || !z[2] || P.lens && !pen && 0) { pen = false; continue; } s += `${pen ? 'L' : 'M'}${z[0].toFixed(1)} ${z[1].toFixed(1)}`; pen = true; } return s; }

// ---------------------------------------------------------------- what can be done to it (keys, bar)
const flip = (P, l, up) => laid(l) && P.edit(l.id, x => ({ ...x, flip: !x.flip, ...(up ? { place: { ...x.place, up: V.mul(x.place.up, -1) } } : {}) }), up ? 'Upside down' : 'Flip');
export const sides = (P, l) => l && (laid(l) || l.type === 'brush') && P.edit(l.id, x => ({ ...x, mirror: x.mirror && x.mirror !== 'off' ? 'off' : x.type === 'text' ? 'copy' : 'mirror' }), 'Other side');
// a copy above it, in hand. aside: a little to the side, else nobody sees that there are two
function double(P, l, aside, key = null) { if (!l || LAST.includes(l.type)) return null; const n = { ...l, id: newId(), lock: undefined }; if (aside && laid(l)) { const p = S.twin ? twin(l.place) : l.place, { r, u } = ways(P, p), d = Math.max(.15, Math.min(...p.size) * .22), at = V.add(p.at, V.add(V.mul(r, d), V.mul(u, -d))), q = round({ ...p, at: onMetal(P, p, at) }); n.place = S.twin ? twin(q) : q; } const A = P.doc.layers, i = A.findIndex(x => x.id === l.id) + 1 || A.length; P.set({ ...P.doc, layers: [...A.slice(0, i), n, ...A.slice(i)] }, aside === null ? '' : 'Copy', key, n.id); return n; }
function click(P, ev) {
  const now = performance.now(), a = xy(P, ev), c = S.last, near = c && far(c.a, a) < 6; if (near && now - c.t < 330) { c.t = now; return; }      // the second half of a double click
  const L = P.under(ev).map(q => q.layer).filter(l => (laid(l) || l.type === 'brush') && !l.lock), i = near && L.length ? (L.findIndex(l => l.id === P.hand) + 1) % L.length : 0, l = L[i]; S.last = { a, t: now }; if (l) { if (l.id !== P.hand) P.select(l.id); } else if (laid(P.layer())) P.select(''); }

// ---------------------------------------------------------------- the hand
function start(P, ev, kind, h) { const l = P.layer(), f = form(P, l), p = f.p, at = xy(P, ev), r = P.over.getBoundingClientRect(), j = { kind, h, id: l.id, doc: P.doc, p0: p, now: p, want: p, a0: at, ev, k: [r.width / 1600, r.height / 1000], t: performance.now() };
  if (kind === 'move') { const m = P.at(p.at, p.out); j.off = m ? [m[0] - at[0], m[1] - at[1]] : [0, 0]; const q = reach(P, aim(j, ev)); if (!q || V.len(V.sub(q.p, p.at)) > Math.max(...p.size) * .2 + .4) j.off = [0, 0]; j.hand = take(p, P.camera()); j.copy = ev.altKey; }
  else if (kind === 'turn' || kind === 'spin') j.a = inPlane(p, P.ray(ev)); else { j.foil = foil(); j.a = grip(P.e.car, p, P.ray(ev), S.want, j.foil) || inPlane(p, P.ray(ev)); }
  if (kind !== 'move' && !j.a) return false; S.job = j; j.raf = requestAnimationFrame(run); return true; }
const aim = (j, ev) => ({ clientX: ev.clientX + j.off[0] * j.k[0], clientY: ev.clientY + j.off[1] * j.k[1] });
function run(t) { const j = S && S.job; if (!j) return; j.raf = requestAnimationFrame(run); if (j.fresh) j.fresh = false; else step(t, false); }
// where the sticker should be for this place of the pointer
function goal(P, j) {
  const { ev } = j, car = P.e.car, loose = ev.ctrlKey || !P.snap;
  if (j.kind === 'move') { let h = reach(P, aim(j, ev)); if (!h && j.on) { let a = j.on, b = ev; for (let i = 0; i < 9; i++) { const m = { clientX: (a.clientX + b.clientX) / 2, clientY: (a.clientY + b.clientY) / 2 }, q = reach(P, aim(j, m)); if (q) { a = m; h = q; } else b = m; } if (h) j.on = a; } else if (h) j.on = { clientX: ev.clientX, clientY: ev.clientY };      // beside the car: it goes along its edge
    if (!h) return j.want; const r = slide(car, j.hand, h, { want: S.want, free: loose, others: others(P, j.id) }); j.lines = r.lines; return r.place; }
  const ray = P.ray(ev); if (!ray) return j.want; if (j.kind === 'turn') { const b = inPlane(j.p0, ray); return b ? round(turn(j.p0, j.a, b, { step: ev.shiftKey ? 15 : 0, free: loose })) : j.want; }
  if (j.kind === 'spin') { const b = inPlane(j.p0, ray), m = Math.min(...j.p0.size) * .22, dx = (xy(P, ev)[0] - j.a0[0]) * -.5 * RAD; return Math.hypot(...j.a) > m && b && Math.hypot(...b) > m * .5 ? turn(j.p0, j.a, b, { step: ev.shiftKey ? 15 : 0, free: loose }) : turn(j.p0, [1, 0], [Math.cos(dx), Math.sin(dx)], { step: ev.shiftKey ? 15 : 0, free: loose }); }
  const b = grip(car, j.p0, ray, S.want, j.foil) || inPlane(j.p0, ray); if (!b) return j.want; const q = resizeOn(car, j.p0, j.h, j.a, b, { centre: ev.altKey, free: ev.shiftKey, want: S.want }), k = Math.min(...q.size) < .06 || Math.max(...q.size) > 60; return k ? j.want : q; }
const LABEL = { move: 'Move', corner: 'Size', edge: 'Stretch', turn: 'Turn', spin: 'Turn' };
function step(t, last) {
  const { P, job: j } = S; if (!j.began) { if (far(xy(P, j.ev), j.a0) < 3.5) return; j.began = true; if (j.copy) { j.id = null; double(P, P.layer(), null); j.id = P.hand; } P.cv.style.cursor = j.kind === 'move' ? 'move' : j.kind === 'spin' || j.kind === 'turn' ? 'grabbing' : P.cv.style.cursor; }
  if (j.new || last) { j.want = goal(P, j); j.new = false; } const dt = Math.min(60, t - j.t); j.t = t; if (P.hand !== j.id) return cancel(true);
  const near = (a, b) => V.len(V.sub(a.at, b.at)) < .002 && V.dot(a.out, b.out) > .99999 && V.dot(a.up, b.up) > .99999, q = last || j.kind !== 'move' || near(j.now, j.want) ? j.want : ease(j.now, j.want, 1 - Math.exp(-dt / 25)); if (q === j.now && !last) return; j.now = q; write(P, q); }
// the mouse was let go: one step of undo, whatever happened on the way
function end(P) { const j = S.job; cancelAnimationFrame(j.raf); if (!j.began) { S.job = null; return false; } step(performance.now(), true); if (S.job !== j) return true; S.job = null; S.stale = true; P.set({ ...P.doc }, j.copy ? 'Copy' : LABEL[j.kind]); return true; }
function cancel(gone) { const j = S.job, { P } = S; if (!j) return; S.job = S.press = null; cancelAnimationFrame(j.raf); if (!gone && j.began) P.set(P.H.doc, '', null, P.H.doc.layers.some(l => l.id === j.id) || !j.copy ? j.id : (P.H.doc.layers.find(l => l.place === j.doc.layers.find(x => x.id === j.id)?.place) || { id: '' }).id); S.stale = true; }

const CUR = ['ew-resize', 'nwse-resize', 'ns-resize', 'nesw-resize'], at = (P, ev) => { const a = xy(P, ev); return S.grips.reduce((m, g) => { const d = far([g.x, g.y], a); return d < g.r && (!m || d < m.d) ? { ...g, d } : m; }, null); };
export default {
  start(P) {
    dress(); if (S) { S.off.forEach(f => f()); S.g.remove(); S.tip.n.remove(); cancelAnimationFrame(S.job && S.job.raf); } const { g, p } = build(P); S = { P, g, p, tip: bar(P), grips: [], twin: false, shown: true, job: null, press: null, quiet: false, stale: true, want: body(P.e) };
    wire(P); const me = S, soon = () => { if (S !== me) return; me.stale = true; requestAnimationFrame(() => requestAnimationFrame(() => { if (S === me && me.stale) draw(); })); }, let_go = ev => { const q = me.press; me.press = null; if (S === me && q && far(q, xy(P, ev)) < 4) click(P, ev); };
    P.cv.addEventListener('pointerup', let_go); me.off = [() => P.cv.removeEventListener('pointerup', let_go), P.on('doc', () => { const i = me.lost; if (i && !P.hand && P.layer(i)) { me.lost = ''; P.select(i); } soon(); }), P.on('hand', () => { if (me.job && me.job.id !== null && me.job.id !== P.hand) cancel(true); if (P.hand) { me.had = P.hand; me.lost = ''; } else me.lost = me.had && !P.layer(me.had) ? me.had : ''; soon(); }),      /* what an undo took out of the hand comes back into it with the redo */ P.on('flat', soon), P.on('tool', soon), P.on('car', () => { me.want = body(P.e); me.f = null; soon(); }), P.on('drawn', () => { if (me.stale) draw(); }), P.on('view', () => S === me && draw())]; hide(); soon(); },
  quiet(on) { if (S && S.quiet !== on) { S.quiet = on; draw(); } },
  busy: () => !!(S && S.job && S.job.began),
  down(P, ev) {
    if (!S || S.P !== P) return; S.press = null; if (S.job) cancel(); const l = P.layer(), b = ev.button; if (b === 1) return; if (free(l) && !S.quiet) { const g = b === 0 && at(P, ev); if (g) return start(P, ev, g.kind, g.h) || undefined; if (on(P, ev, l)) { if (b === 0) S.press = xy(P, ev); return start(P, ev, b === 2 ? 'spin' : 'move') || undefined; } }
    if (b === 0) S.press = xy(P, ev); },                                                                              // the camera takes it; if it stays where it was it is a click
  move(P, ev) {
    if (!S || S.P !== P) return; const j = S.job; if (j) { j.ev = ev; j.new = true; j.fresh = true; step(performance.now(), false); return true; } const l = P.layer(), g = at(P, ev), c = g ? g.kind === 'turn' ? 'grab' : CUR[(Math.round(g.a / (Math.PI / 4)) + 8) % 4] : free(l) && !S.quiet && on(P, ev, l) ? 'move' : ''; if (c !== S.cur) { S.cur = c; P.cv.style.cursor = c; } },
  up(P, ev) { if (!S || S.P !== P) return; const j = S.job, q = S.press; if (j) { j.ev = ev; S.cur = null; if (end(P)) { S.press = null; return true; } } S.press = null; if (q && far(q, xy(P, ev)) < 4) { click(P, ev); return true; } return !!j; },
  wheel(P, ev) {
    if (!S || S.P !== P || S.job) return !!(S && S.job); const l = P.layer(); if (!free(l) || S.quiet || !on(P, ev, l)) return; const d = ev.deltaY || ev.deltaX, p = S.f.p; if (!d) return true;
    if (ev.shiftKey) write(P, round({ ...p, up: turned(tangent(p.up, p.out), V.norm(p.out), -Math.sign(d) * 5 * RAD) }), 'Turn', 'wheelturn:' + l.id);
    else { const f = Math.exp(-clamp(d, -240, 240) * (ev.ctrlKey ? .006 : .0009)), s = p.size.map(v => Math.round(v * f * 1000) / 1000); if (Math.min(...s) > .06 && Math.max(...s) < 60) write(P, { ...p, size: s }, 'Size', 'wheel:' + l.id); } return true; },
  dbl() {},
  key(P, ev) {
    if (!S || S.P !== P) return; if (S.job) { if (ev.key === 'Escape') cancel(); return true; } const l = P.layer(), k = ev.key.length === 1 ? ev.key.toLowerCase() : ev.key; if (!l || ev.metaKey || ev.altKey) return;
    if (ev.ctrlKey) { if (k === 'd') { double(P, l, true); return true; } return; } if (k === 'Escape' && laid(l)) { P.select(''); return true; } if (k === 'Delete') { if (LAST.includes(l.type)) return; P.remove(l.id); return true; } if (k === 'm') return !!sides(P, l) || undefined; if (!laid(l) || l.hidden) return;
    const p = form(P, l).p, big = ev.shiftKey, go = (d, a) => { const { r, u } = ways(P, p), m = (big ? .02 : .002) / .3048; write(P, round({ ...p, at: onMetal(P, p, V.add(p.at, V.add(V.mul(r, d * m), V.mul(u, a * m)))) }), 'Nudge', 'nudge:' + l.id); }, spin = a => write(P, { ...p, up: turned(tangent(p.up, p.out), V.norm(p.out), a * (big ? 15 : 1) * RAD) }, 'Turn', 'keyturn:' + l.id), size = f => write(P, { ...p, size: p.size.map(v => clamp(Math.round(v * f * 1000) / 1000, .06, 60)) }, 'Size', 'keysize:' + l.id);
    const DO = { h: () => flip(P, l), j: () => flip(P, l, true), f: () => P.view.face(p.at, p.out, 250), ArrowLeft: () => go(-1, 0), ArrowRight: () => go(1, 0), ArrowUp: () => go(0, 1), ArrowDown: () => go(0, -1), ',': () => spin(1), '<': () => spin(1), ';': () => spin(1), '.': () => spin(-1), '>': () => spin(-1), ':': () => spin(-1), '+': () => size(1.02), '=': () => size(1.02), '*': () => size(1.1), '-': () => size(1 / 1.02), _: () => size(1 / 1.1) }[k];
    if (!DO) return; if (l.lock && k !== 'f') return true; DO(); return true; } };

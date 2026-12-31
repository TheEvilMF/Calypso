// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The brush as the player holds it: six tips with good first values, and the hand - steady, straight, lifted where there is no metal under it.
//   const s = stroke('spray', { colour: '#b3131a', drips: .6 }), pen = new Pen(car, (x, y) => view.rayAt(cam, x, y), s, { steady: .5 });
//   pen.down(x, y, pressure); live.begin(s);  each frame: pen.move(..) for every mouse event since the last one (getCoalescedEvents), then live.grow();   pen.up(); live.grow(); a second long live.run(t); doc = live.end();
import { V } from './gl.js';
import { point } from './doc.js';
export const CM = 30.48;          // 1 unit of a car = 1 foot
// size in units, hard = 1 - softness, opacity = flow. "grain" is the way each tip breaks up: spray = how much mist, flat brush = how dry, chalk = how rough
export const TIPS = {
  spray:    { name: 'Spray can',  tip: 'spray', size: .30, hard: .40, opacity: .95, grain: .9 },
  marker:   { name: 'Marker',     size: .10, hard: .97, opacity: 1 },
  airbrush: { name: 'Airbrush',   size: .55, hard: 0, opacity: .7 },
  flat:     { name: 'Flat brush', tip: 'flat', size: .34, hard: .97, opacity: 1, grain: .6 },
  splatter: { name: 'Splatter',   tip: 'splatter', size: .80, hard: .97, opacity: 1 },
  chalk:    { name: 'Chalk',      tip: 'chalk', size: .16, hard: .55, opacity: .95, grain: .55 } };
const free = () => 1 + Math.floor(Math.random() * 99998);
export const stroke = (tip, o = {}) => { const { name, ...t } = TIPS[tip] || TIPS.spray; return { ...t, colour: '#ffffff', ...(t.tip || o.drips > 0 ? { seed: free() } : {}), ...o, pts: [] }; };
// the four sliders of the panel -> the numbers of a stroke. cm = width, soft / flow / drips 0..100. "Softness" of a flat brush and of chalk = how dry it is
export const sliders = (tip, { cm, soft, flow, drips } = {}) => { const o = {}, dry = tip === 'flat' || tip === 'chalk'; if (cm > 0) o.size = Math.round(cm / CM * 1000) / 1000; if (soft !== undefined) o[dry ? 'grain' : 'hard'] = dry ? soft / 100 : Math.round(Math.min(.98, 1 - soft / 100) * 100) / 100; if (flow !== undefined) o.opacity = flow / 100; if (drips !== undefined && tip !== 'chalk' && tip !== 'airbrush') o.drips = drips / 100; return o; };
export const shown = s => ({ cm: Math.round(s.size * CM * 10) / 10, soft: Math.round(100 * (s.tip === 'flat' || s.tip === 'chalk' ? s.grain || 0 : 1 - s.hard)), flow: Math.round(s.opacity * 100), drips: Math.round(100 * (s.drips || 0)) });

export class Pen {
  // ray(x, y) -> {o, d} of a place on the screen. steady 0..1: the brush follows the hand on a soft lead (up to 45 pixels), wobbles go away, and at the end it comes to where the hand is
  constructor(car, ray, st, o = {}) { this.car = car; this.ray = ray; this.st = st; this.lead = 45 * (o.steady || 0); this.gap = Math.max(.012, st.size * (o.every || .12)); this.lost = true; this.last = null; this.n = 0; }
  down(x, y, p = 1) { this.hand = this.from = [x, y, p]; this.at = [x, y, p]; this.end = [x, y, p]; this.look(x, y, p); return this; }
  // one mouse event. The way between two events is bent through their middles, so a quick hand gives a curve and no corners
  move(x, y, p = 1) { const a = this.from, b = this.end, c = [(b[0] + x) / 2, (b[1] + y) / 2, (b[2] + p) / 2]; this.curve(a, b, c); this.from = c; this.end = [x, y, p]; return this; }
  up() { if (!this.end) return this; this.curve(this.from, this.end, this.end); const z = this.end; for (let i = 0; i < 400 && Math.hypot(z[0] - this.at[0], z[1] - this.at[1]) > .7; i++) this.pull(z); this.look(z[0], z[1], z[2], true); this.end = null; return this; }
  curve(a, b, c) { const n = Math.max(1, Math.ceil((Math.hypot(b[0] - a[0], b[1] - a[1]) + Math.hypot(c[0] - b[0], c[1] - b[1])) / 2)); for (let i = 1; i <= n; i++) { const t = i / n, u = 1 - t; this.pull([0, 1, 2].map(k => u * u * a[k] + 2 * u * t * b[k] + t * t * c[k])); } }
  // the brush comes nearer to the hand: a fixed share for every 2 pixels the hand goes, so it does not depend on the speed of the PC
  pull(h) { const A = this.at, k = this.lead > 0 ? 2 / (2 + this.lead) : 1; for (let i = 0; i < 3; i++) A[i] += (h[i] - A[i]) * k; if (!this.seen || Math.hypot(A[0] - this.seen[0], A[1] - this.seen[1]) >= 1) this.look(A[0], A[1], A[2]); }
  // the place of the body under the brush becomes a point of the stroke when it is far enough from the last one
  look(x, y, p, sure) { const h = this.hit(x, y), was = this.seen; this.seen = [x, y]; if (!h) { this.lost = true; return; } if (this.last && !this.lost && was) { const d = V.len(V.sub(h.p, this.last.p)); if (d < this.gap && !(sure && d > .002)) return; if (d > this.gap * 4) return this.bridge(was, this.last, [x, y], h, p, 0); } this.put(h, p); }
  hit(x, y) { const r = this.ray(x, y); return r && this.car.ray(r.o, r.d); }
  put(h, p) { const q = Math.min(4, Math.max(.02, p)); this.st.pts.push(...point(h.p, h.n, this.lost && this.st.pts.length ? -q : q)); this.last = h; this.lost = false; this.n++; }
  // two places far from each other: a surface seen from the side (then there is metal all the way) or an edge with a gap behind it (then the pen is lifted)
  bridge(a, A, b, B, p, deep) { const d = V.len(V.sub(B.p, A.p)); if (d <= this.gap * 4) return this.put(B, p); const m = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2], M = deep < 7 && this.hit(...m); if (!M || deep >= 7) { this.lost = true; return this.put(B, p); } this.bridge(a, A, m, M, p, deep + 1); this.bridge(m, M, b, B, p, deep + 1); }
  // Shift: a straight line on the screen, laid on the body
  static line(car, ray, st, a, b, p = 1) { const s = { ...st, pts: [] }, pen = new Pen(car, ray, s), n = Math.max(1, Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1]))); pen.down(a[0], a[1], p); for (let i = 1; i <= n; i++) pen.look(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n, p, i === n); return s.pts; } }
// held Shift: only level, upright or 45 degrees
export const straight = (a, b) => { const x = b[0] - a[0], y = b[1] - a[1], q = Math.round(Math.atan2(y, x) / (Math.PI / 4)) * Math.PI / 4, l = x * Math.cos(q) + y * Math.sin(q); return [a[0] + l * Math.cos(q), a[1] + l * Math.sin(q)]; };

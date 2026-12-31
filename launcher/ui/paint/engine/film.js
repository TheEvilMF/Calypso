// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Pearl and colour shift whose colours the player picks. Such a layer (or the base) carries `film` beside the finish 'pearl' or 'flip'; without `film` those two stay exactly what they were in older designs, and an older Paint Shop,
// which does not know the field, shows its own pearl and flip.
//   film = { b, c: '#rrggbb', amount, glitter: 0..1 }      colour shift: the layer's own colour is what is seen straight on, b half way round, c at the edge.   pearl: b lies over the layer's own colour, c = b
// The way from one colour to the next is that of a real thin film: light that comes in at a slant has a shorter way through it than it seems from outside (n = 1.38), so little happens up to 20 degrees, most between 30 and 70.
import { rgb } from './engine.js';
export const isFilm = l => !!(l && l.film && (l.finish === 'pearl' || l.finish === 'flip'));
export const PEARL = { colour: '#e9e4dc', film: { b: '#5aa6ff', c: '#5aa6ff', amount: .8, glitter: .35 } };
// ready mixtures: [id, name, straight on, half way, at the edge]
export const MIXES = [
  ['calypso', 'Calypso', '#5b17a6', '#0a8f8c', '#e8a321'], ['snakeoil', 'Snake oil', '#1f9a2c', '#0b5c74', '#7a1fb8'], ['blowtorch', 'Blowtorch', '#0b49d6', '#7a2fb0', '#ff7a12'], ['widow', 'Black widow', '#14090c', '#6d0612', '#ff2414'],
  ['badblood', 'Bad blood', '#b30f1e', '#a01a78', '#f0b02e'], ['ghoul', 'Ghoul', '#b8b51c', '#1c8f3c', '#0d4fb0'], ['cotton', 'Cotton candy', '#e0368c', '#8a4be0', '#22b8d8'], ['deadsea', 'Dead sea', '#0d7f86', '#1b3fc4', '#a12bd0'] ];
// [id, name, paint, pearl]
export const PEARLS = [['bone', 'Bone', '#efe9df', '#e0a83a'], ['ghost', 'Ghost', '#eef1f4', '#4a9dff'], ['ice', 'Black ice', '#0b0d12', '#2f8cff'], ['rose', 'Rose', '#7d0f2a', '#ff6ab0'], ['venom', 'Venom', '#0f3d1c', '#b6f03c'], ['bruise', 'Bruise', '#2a1550', '#e05ad0'], ['ember', 'Ember', '#3a0b06', '#ff8a2a'], ['tide', 'Tide', '#0d3b66', '#4ff0d8']];
export const mixOf = l => { const f = l.film, L = l.finish === 'pearl' ? PEARLS : MIXES; const m = isFilm(l) && L.find(q => (!l.colour || q[2] === l.colour) && q[3] === f.b && (q[4] || q[3]) === f.c); return m ? m[0] : ''; };
// what goes into the finish: roughness (= how coarse the flakes are), metal (tells the two kinds apart: above .5 colour shift), clear coat, effect
export const filmFinish = l => { const f = l.film, p = l.finish === 'pearl'; return [p ? .20 + .28 * f.glitter : .16 + .34 * f.glitter, p ? .18 : .82, 1, f.amount > 0 ? .53 + .47 * f.amount : .502]; };
const lin = v => v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4, num = v => v <= .0031308 ? v * 12.92 : 1.055 * v ** (1 / 2.4) - .055;
const turned = h => { const c = rgb(h).map(lin), s = Math.sin(2.4), k = Math.cos(2.4), q = .57735, m = (c[0] + c[1] + c[2]) * q * q * (1 - k), x = [q * (c[2] - c[1]), q * (c[0] - c[2]), q * (c[1] - c[0])]; return c.map((v, i) => num(Math.min(1, Math.max(0, v * k + x[i] * s + m)))); };      // the second colour of the older two finishes (hue() in view/shaders.js)
export const colours = (l, look) => isFilm(l) ? [rgb(l.film.b), rgb(l.film.c)] : l.finish === 'pearl' || l.finish === 'flip' ? (t => [t, t])(look && look.pearl ? rgb(look.pearl) : turned(l.colour || '#808080')) : null;
// What a whole design needs: null = none of this paint | { mode: 1, b, c } = the same two colours everywhere: they go along as numbers | { mode: 2, b, c } = different ones: they lie in sheets of their own beside the finish
const memo = new WeakMap(); export function films(doc) {
  if (memo.has(doc)) return memo.get(doc); const F = [], O = [], add = l => { if (l.material) return; const c = colours(l, doc.look); if (c) (isFilm(l) ? F : O).push(c); }, go = L => { for (const l of L) if (!l.hidden && l.opacity !== 0) { if (l.type === 'group') go(l.layers || []); else add(l); } };
  if (!doc.base.hidden && !(doc.layers[0] && doc.layers[0].id === '_base')) add(doc.base); go(doc.layers); const a = F[0], v = !a ? null : { mode: [...F, ...O].every(q => q.join() === a.join()) ? 1 : 2, b: a[0], c: a[1] }; memo.set(doc, v); return v; }
// ---- the same sums as in the shaders (view/shaders.js, livery_hlsl.h in the renderer), for the balls: colours 0..1 in linear light, c = cosine between the surface and the eye
export const toLin = h => rgb(h).map(lin), toNum = c => c.map(v => num(Math.min(1, Math.max(0, v))));
const mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t), step = (a, b, x) => { x = Math.min(1, Math.max(0, (x - a) / (b - a))); return x * x * (3 - 2 * x); };
export const wayIn = c => (1 - Math.sqrt(1 - (1 - c * c) * .5251)) * 3.2168;
export function ramp(a, b, c, x) { const u = step(.05, .42, x), v = step(.52, .90, x), m = mix(mix(a, b, u), c, v), l = m[0] * .2126 + m[1] * .7152 + m[2] * .0722, k = 1 + 2.2 * (u * (1 - u) + v * (1 - v)); return m.map(q => Math.max(0, l + (q - l) * k)); }
// the last seven bytes of the 16 of a design's look (netexport.js, cdz/src/lib.rs): mode, second, third colour. All 0 = no such paint
export const filmBytes = v => v ? [v.mode, ...[...v.b, ...v.c].map(x => Math.round(Math.min(1, Math.max(0, x)) * 255))] : [0, 0, 0, 0, 0, 0, 0];
// ---- choosing one. The first colour is the layer's own: of a fill, a shape, a text; a picture, a pattern, a brush keep theirs and only get the other two
const PRIMER = '#c8c8c8', own = l => l.type === undefined || l.type === 'fill' || l.type === 'base' ? l.fill ? null : l.colour : l.type === 'shape' ? l.shape && l.shape.colour : l.type === 'text' && l.text && typeof l.text.colour === 'string' ? l.text.colour : null;
export const first = own, setFirst = (l, c) => own(l) === null ? l : l.type === 'shape' ? { ...l, shape: { ...l.shape, colour: c } } : l.type === 'text' ? { ...l, text: { ...l.text, colour: c } } : { ...l, colour: c };
const hueOf = h => { const [r, g, b] = rgb(h), M = Math.max(r, g, b), d = M - Math.min(r, g, b); return [d ? ((M === r ? (g - b) / d : M === g ? 2 + (b - r) / d : 4 + (r - g) / d) + 6) % 6 / 6 : 0, d, M]; };
// the ready one that goes with a colour: the nearest hue; grey: the first of the list, black: the black one
export function near(kind, c) { const L = kind === 'pearl' ? PEARLS : MIXES, [h, d, M] = hueOf(c || PRIMER); if (d < .12) return M < .25 ? L[kind === 'pearl' ? 2 : 3] : L[0]; const far = m => { const q = hueOf(m[2]), a = Math.abs(q[0] - h); return (q[1] < .12 ? 1 : 0) + Math.min(a, 1 - a) + .1 * Math.abs(q[2] - M); }; return L.reduce((a, b) => far(b) < far(a) ? b : a); }
export const filmOf = (kind, m, was) => ({ b: m[3], c: m[4] || m[3], amount: was ? was.amount : kind === 'pearl' ? PEARL.film.amount : 1, glitter: was ? was.glitter : PEARL.film.glitter });
export const mixed = (l, kind, m) => { const { material, depth, ...r } = l; return { ...setFirst(r, m[2]), finish: kind, film: filmOf(kind, m, isFilm(l) && l.finish === kind ? l.film : null) }; };      // a ready one, whole
export const filmWear = (l, kind) => { if (isFilm(l) && l.finish === kind && !l.material) return l; const c = own(l), m = near(kind, c), { material, depth, ...r } = l; return kind === 'flip' || c === PRIMER ? mixed(r, kind, m) : { ...r, finish: kind, film: filmOf(kind, m, null) }; };      // the ball was clicked: a pearl goes over the paint that is there
const name2 = q => '#' + q.map(v => Math.round(v * 255).toString(16).padStart(2, '0')).join('');
export const filmNow = l => isFilm(l) ? l.film : (t => ({ b: t, c: t, amount: 1, glitter: .35 }))(name2(turned(own(l) || '#808080')));      // also of the older two, for the drawer
// a design the launcher makes now (looks, Twist it): its pearl and flip are the new ones. Never for a design that comes out of a file
export function modern(doc) { const p = doc.look && doc.look.pearl, on = l => l.type === 'group' ? { ...l, layers: l.layers.map(on) } : (l.finish === 'pearl' || l.finish === 'flip') && !l.film && !l.material ? { ...l, film: { ...filmOf(l.finish, near(l.finish, own(l) || doc.base.colour), null), ...(p && l.finish === 'pearl' ? { b: p, c: p } : {}) } } : l; return { ...doc, base: on(doc.base), layers: doc.layers.map(on) }; }
// ---- a ball of it, drawn by hand: n = its width in points, t = time in seconds (light and glitter move), a = first colour. -> ImageData
const NUM = Uint8ClampedArray.from({ length: 1025 }, (_, i) => Math.round(255 * num(i / 1024))), hash = (x, y) => { let h = Math.imul(x, 1597334677) ^ Math.imul(y, 3812015801 | 0); h = Math.imul(h ^ h >>> 15, 2246822519 | 0); h = Math.imul(h ^ h >>> 13, 3266489917 | 0); return (h ^ h >>> 16) >>> 0; };
export function ball(n, a, kind, f, t = 0) {
  const A = toLin(a), B = toLin(f.b), C = toLin(f.c), k = f.amount, pearl = kind === 'pearl', L = Array.from({ length: 65 }, (_, i) => { const x = i / 64; return pearl ? mix(A, B, k * .26 * step(.45, 1, x)) : mix(A, ramp(A, B, C, x).map(v => v * (1 - .38 * step(.40, 1, x))), k); }), im = new ImageData(n, n), d = im.data, R = n / 2, w = t * .9, l = [-.42 + .30 * Math.sin(w), .62 + .10 * Math.cos(w * .7), .66], q = Math.hypot(...l), h = [l[0] / q, l[1] / q, l[2] / q + 1], hl = Math.hypot(...h), G = f.glitter, beat = t * 2.2;
  for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) {
    const X = (x + .5 - R) / (R - .5), Y = -(y + .5 - R) / (R - .5), r = X * X + Y * Y, rim = (1 - Math.sqrt(r)) * (R - .5); if (rim < -.5) continue; const Z = Math.sqrt(Math.max(0, 1 - r)), X1 = wayIn(Z), c = L[Math.min(64, Math.round(X1 * 64))], nl = Math.max(0, (X * l[0] + Y * l[1] + Z * l[2]) / q), nh = Math.max(0, (X * h[0] + Y * h[1] + Z * h[2]) / hl), g = (1 - Z) ** 5;
    const sky = .16 + .84 * step(-.15, .75, Y * 2 * Z), sharp = nh ** 420 * 1.6 + (.05 + .5 * g) * step(.35, .62, 2 * Y * Z) * .55, wide = nh ** 14, lum = .16 + .62 * nl; let s = 0; if (G > 0) { const z = hash(x, y), p = (z & 1023) / 1023, e = Math.sin((z >>> 10 & 1023) / 163 + beat * (.5 + p)); s = p > 1 - .10 * G ? Math.max(0, e) ** 6 * (.4 + 1.6 * nl) * G : 0; }
    const o = (y * n + x) * 4; for (let i = 0; i < 3; i++) { const v = pearl ? c[i] * (lum + .12 * sky) + B[i] * k * (.55 * wide + .30 * X1 * X1 * sky) + sharp + s * (.3 + B[i]) : c[i] * (lum + .55 * sky * .7 + 1.1 * wide) + sharp + s * (.25 + 1.4 * c[i]); d[o + i] = NUM[Math.min(1024, Math.max(0, v * 1024 | 0))]; } d[o + 3] = 255 * Math.min(1, Math.max(0, rim + .5)); }
  return im; }

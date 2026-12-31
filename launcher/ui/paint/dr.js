// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What Picture, Graphics, Text and the sticker in hand share: the style sheet, names of the parts, places for something new, rows of the lower right panel. Every class of our own begins with dr- (drawers.css).
import { el, put, slider, toggle, chips, seg, metres } from './ui.js'; import { V, dropTex } from './engine/gl.js'; import { pick } from './engine/panels.js'; import { picId } from './engine/engine.js'; import { each } from './engine/doc.js';
export function dress() { if (document.getElementById('dr-css')) return; document.head.append(Object.assign(document.createElement('link'), { id: 'dr-css', rel: 'stylesheet', href: new URL('./drawers.css', import.meta.url).href })); }
export const capital = s => s ? s[0].toUpperCase() + s.slice(1) : s, clamp = (v, a, b) => Math.min(b, Math.max(a, v)), sleep = ms => new Promise(r => setTimeout(r, ms));
// the mouse on the stage (1600 x 1000 units), whatever the size of the window
export const stage = (P, ev) => { const r = P.over.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * 1600, (ev.clientY - r.top) / r.height * 1000]; };
export const client = (P, x, y) => { const r = P.over.getBoundingClientRect(); return { clientX: r.left + x / 1600 * r.width, clientY: r.top + y / 1000 * r.height }; };

// ---- the parts of this car as a player calls them: [{ id: 'Fenders', name: 'Fenders', parts: ['front fender', 'rear fender'], one: 'fender' }]
const KNOWN = [['Hood', ['hood']], ['Fenders', ['front fender', 'rear fender'], 'fender'], ['Doors', ['door']], ['Roof', ['roof']], ['Trunk', ['trunk']], ['Nose', ['nose']], ['Tail', ['tail']], ['Sides', ['side']], ['Sills', ['sill']], ['Side frames', ['side frame']]], HIDDEN = ['details', 'underside'];
export function zones(P) { if (P.e._zones) return P.e._zones; const has = new Set(P.e.panels.list.map(p => p.name)), done = new Set(), L = []; for (const [name, parts, one] of KNOWN) { const q = parts.filter(p => has.has(p)); if (!q.length) continue; q.forEach(p => done.add(p)); L.push({ id: name, name, parts: q, one: one || q[0] }); } for (const p of has) if (!done.has(p) && !HIDDEN.includes(p)) L.push({ id: p, name: capital(p), parts: [p], one: p }); return P.e._zones = L; }
export const zoneOf = (P, name) => zones(P).find(z => z.parts.includes(name));
// the part a sticker lies on = what is under its middle -> { name, side, key } or null
export function partOf(P, p) { if (!p || p.flat) return null; const c = P.e.car, L = P.e.panels, o = V.add(p.at, V.mul(p.out, 1.5)), d = V.mul(p.out, -1), h = c.ray(o, d, 5, t => !HIDDEN.includes(L.list[L.of[t]].name)) || c.ray(o, d, 5); return h ? L.list[L.at(h.tri, h.p)] : null; }
const R = v => [-v[0], v[1], v[2]]; export const twin = p => ({ ...p, at: R(p.at), out: R(p.out), up: R(p.up) });
// how large that part is and where its middle lies (places.js has the right side only) -> { at, out, up, size }
export function placeOf(P, panel) { const like = P.e.panels.zones && P.e.panels.zones.like || {}, own = panel && P.places[panel.name], p = own || (panel && Object.keys(like).filter(k => k !== 'side' && like[k] === panel.name).map(k => P.places[k]).find(Boolean)); return p ? panel.side === 'left' ? twin(p) : p : null; }

// ---- where something new goes
// what the camera looks at: the middle of the free part of the picture, or the nearest metal round it -> P.hit() result or null
export function front(P) { const mid = [828, 505], good = h => h && !HIDDEN.includes(h.panel.name) && !/^(sill|side frame)$/.test(h.panel.name); let any = null; for (let i = 0; i < 90; i++) { const r = i ? 26 * Math.sqrt(i) : 0, a = i * 2.39996, h = P.hit(client(P, mid[0] + Math.cos(a) * r, mid[1] + Math.sin(a) * r)); if (good(h) && placeOf(P, h.panel)) return h; any ||= h; } return any; }
// P.hit(), but not through the holes of the body: behind a wheel or a pane lies its inside. A gun close over the metal does not matter
export function reach(P, ev) { const h = P.hit(ev); if (!h || P.lens) return h; const k = P.view.pick(...P.xy(ev)); if (!k || k.paint) return h; const eye = P.view.eye(); return V.len(V.sub(h.p, eye)) - V.len(V.sub(k.point, eye)) > (/tyre|rim|glass/.test(k.kind) ? .7 : 4.5) ? null : h; }
// share = part of the width of the panel; never higher than the panel. up = which way is up there (a picture on the hood seen from the side has its width along the car)
export function sizeFor(P, panel, asp, share = .6, up = null) { const p = placeOf(P, panel); if (!p) { const s = Math.min(2, 2 * asp) * share / .6; return [s, s / asp]; } const [w, h] = up && Math.abs(V.dot(up, p.up)) < .6 ? [p.size[1], p.size[0]] : p.size, s = Math.max(.12, Math.min(w * share, h * .92 * asp)); return [s, s / asp]; }
export const sideways = p => Math.abs(p.out[2]) < .7 && Math.abs(p.out[0]) > .45;      // on a side of the car: only there the other side makes sense
export const other = (P, p, kind = 'mirror') => P.both && sideways(p) ? kind : 'off';

// ---- rows of the lower right panel. node.sync() reads the layer again (the page calls it at every 'doc')
export const row = (P, n, read) => { n.sync = () => { const l = P.layer(); if (l) n.set(read(l)); }; n.sync(); return n; };
export const only = (n, P, when) => { const was = n.sync; n.sync = () => { const l = P.layer(); if (!l) return; n.hidden = !when(l); was(); }; n.sync(); return n; };      // a row that is there for some places only
export const signed = v => (v > 0 ? '+' : '') + Math.round(v);
export const labelled = (text, ...kids) => put(el('div', 'row dr-row'), el('span', '', text), ...kids);
const BLEND = [['normal', 'Normal'], ['multiply', 'Multiply'], ['screen', 'Screen'], ['add', 'Add'], ['texture', 'Texture']];
// "More": what stands in no drawing but in the notes (editor.md 5): how it mixes with the paint below, torn edges, only on the layer below. extra = rows of the drawer that come first
export function more(P, extra = []) {
  const box = el('div', 'dr-more'), b = el('button', 'dr-fold', 'Blend'), fold = on => { box.hidden = !on; b.classList.toggle('on', on); more.open = on; }; b.addEventListener('click', () => fold(box.hidden));
  const blend = row(P, chips(BLEND.map(([id, name]) => ({ id, name })), 'normal', v => P.edit(P.hand, l => ({ ...l, blend: v }), 'Blend')), l => l.blend || 'normal'), torn = row(P, slider('Torn edges', { show: v => String(Math.round(v * 100)) }, v => P.edit(P.hand, l => ({ ...l, worn: v }), 'Torn edges', 'worn:' + P.hand)), l => l.worn || 0), clip = row(P, toggle('Only on the layer below', false, on => P.edit(P.hand, l => ({ ...l, clip: on }), 'Only on the layer below')), l => l.clip);
  put(box, ...extra, blend, torn, clip); fold(!!more.open); const n = put(el('div', 'dr-moreall'), b, box); n.sync = () => { for (const k of box.children) if (k.sync) k.sync(); }; return n; }
// what only an older step still uses leaves the card (P.back lays it there again): cut pictures, graphics in colours that were only tried
export function tidy(P) { if (!P.e || !P.live || P.live.pen) return; const use = new Set(); for (const l of each(P.doc.layers)) { if (l.picture) use.add(picId(l)); if (l.pattern && l.pattern.picture) use.add(l.pattern.picture); } for (const [id, t] of P.e.pics) if (!use.has(id) && (/^[0-9a-f]{40}$/.test(id) || /^art:[^?]+\?/.test(id))) { dropTex(P.gl, t); P.e.pics.delete(id); } }
export { chips, seg, metres, pick };

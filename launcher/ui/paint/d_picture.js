// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Drawer "Picture" (drawing 03): the player's own pictures. Drop, Ctrl V or choose; the grid keeps what was brought once; how it lies on the car.
import { row as pieces } from './pieces.js'; import { laid, wrap } from './nextone.js'; import { el, put, icon, head, button, say, file, menu, slider, rows } from './ui.js'; import * as mine from './mine.js'; import * as back from './background.js'; import { carry, drop, over, own, plain, said, warm } from './drop.js'; import { dress, row, more, signed, only, sideways } from './dr.js'; import { fitting, light, lies } from './fitting.js'; import * as art from './artlist.js';
const KIND = 'image/png,image/jpeg,image/webp,image/gif,image/bmp,image/avif,image/svg+xml', FILL = ['ace', 'wings', 'tribal', 'crown', 'eight-ball', 'bolt', 'skull', 'flames-side', 'star-red']; let D = null;
const choose = async P => { const F = await file(KIND, true); if (F.length) await drop(P, F, null); };
// ---- the grid: own pictures newest first; as long as there are fewer than nine, some of the graphics fill the places (as drawn)
const urls = new Map(), url = i => { const u = urls.get(i.id); if (u && u.of === i.thumb) return u.url; if (u) URL.revokeObjectURL(u.url); const n = { of: i.thumb, url: URL.createObjectURL(i.thumb) }; urls.set(i.id, n); return n.url; };
async function what(P, i) { const p = await mine.best(i.id); if (!p) { say('This picture is not there any more.', true); mine.drop(i.id); return null; } P.pictures.set(p.id, p); const c = mine.cut(p.id), full = c && await mine.get(c.from); if (full) P.pictures.set(full.id, full); mine.used(i.id); const w = own(p, i.name); w.place = lies({}); return w; }
function tiles(P, grid, list) {
  const l = P.layer(), pic = l && l.type === 'picture' ? l.picture : '', cut = pic && mine.cut(pic), from = cut ? cut.from : pic, need = [...list.map(i => ({ key: i.id, i })), ...FILL.slice(0, Math.max(0, 9 - list.length)).map(n => ({ key: 'art:' + n, art: n }))], was = new Map([...grid.children].map(n => [n.dataset.key, n]));
  grid.replaceChildren(...need.map(q => { let n = was.get(q.key); const src = q.art ? art.url(q.art) : url(q.i), on = q.art ? pic === 'art:' + q.art : from === q.key; if (!n || q.i && n.dataset.src !== src) { n = put(el('button', 'a' + (q.art && art.LIGHT.has(q.art) ? ' lt' : '')), Object.assign(el('img'), { src, draggable: false })); n.dataset.key = q.key; n.dataset.src = src; n.title = q.art ? art.NAME[q.art] : plain(q.i.name); carry(P, n, wrap(P, () => q.art ? art.what(P, q.art) : what(P, q.i)), { label: 'Picture', done: (r, w) => said(P, laid(P, r, w)) });
      if (q.i) n.addEventListener('contextmenu', ev => { ev.preventDefault(); const [x, y] = P.stage(ev); menu([{ name: 'Remove from my pictures', icon: 'bin', on: () => { mine.drop(q.i.id); say('Gone from your pictures.', false, 'Designs that wear it keep it.'); } }], x, y); }); } n.classList.toggle('on', on); return n; })); }

export default {
  id: 'picture',
  // while the drawer is open
  open(P, box) {
    dress(); box.classList.add('dr'); const plus = Object.assign(button('', () => choose(P), 'dr-plus', 'plus'), { title: 'Choose pictures' }), zone = put(el('button', 'zone dr-zone', '', { click: () => choose(P) }), icon('pic'), put(el('div'), el('b', '', 'Drop pictures here'), 'or press ', el('span', 'key', 'Ctrl'), ' ', el('span', 'key', 'V'))), grid = el('div', 'grid dr-grid'), fit = fitting(P); put(box, head('My pictures', plus), zone, grid, pieces(P), fit);
    let list = []; const load = async () => { list = await mine.list(); if (D && D.grid === grid) tiles(P, grid, list); }, soon = () => { if (!D || D.grid !== grid) return; tiles(P, grid, list); fit.sync(); light(P, true); }; D = { P, grid, off: [mine.on(load), P.on('doc', soon), P.on('hand', soon)] }; load(); soon(); warm(); },
  close(P) { if (!D) return; D.off.forEach(f => f()); D = null; light(P, false); back.hide(); },
  over, drop, light: P => light(P, true),
  // the lower right panel for a picture of the player's
  owns: l => l.type === 'picture' && !l.picture.startsWith('art:') && !(l.place && l.place.flat),          // a picture of the whole sheet is flat.js's
  props(P, box, l) {
    dress(); const adj = (label, k, min, max, to, from) => row(P, slider(label, { min, max, step: 1, mid: true, show: signed }, v => P.edit(P.hand, x => ({ ...x, adjust: { ...x.adjust, [k]: to(v) } }), label, k + ':' + P.hand)), x => from((x.adjust || {})[k]));
    const bg = button('Background ..', () => back.show(P), 'ghost dr-wide', 'wand');
    put(box, rows.title(P), only(rows.side(P), P, x => sideways(x.place) || x.mirror && x.mirror !== 'off'), rows.strength(P), adj('Brightness', 'light', -50, 50, v => v / 100, v => Math.round((v || 0) * 100)), adj('Color', 'sat', -50, 50, v => 1 + v / 50, v => Math.round(((v === undefined ? 1 : v) - 1) * 50)), rows.scratches(P), rows.finish(P), more(P, [rows.turn(P), bg])); },
  // the mouse on the car while this drawer is open belongs to hold.js
};

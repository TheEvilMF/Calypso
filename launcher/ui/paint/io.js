// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Page <-> launcher: the only file that knows messages and addresses (the other side: Services\PaintMessages.cs, PaintFiles.cs). Outside the launcher (page.py, a browser) it answers from memory and sends files to POST /file/<name>.
import { CARS } from './view/cars.js';
const here = location.hostname === 'ui.calypso', base = here ? 'https://disc.calypso' : '/disc', subs = {}, tell = (w, x) => { for (const f of subs[w] || []) f(x); };
const NEW = { dtooth: [929, 'Dark Tooth'], pizzaboy: [930, 'Pizza Boy'], spectre: [931, 'Spectre'], thumper: [932, 'Thumper'], wwidow: [933, 'White Widow'], minion: [928, 'Minion'], mrslam: [906, 'Mr. Slam'], dragula: [916, 'Dragula'], crazy8: [925, 'Crazy 8'], yellowjacket: [926, 'Yellow Jacket'], twister: [927, 'Twister'] };
const get = async (p, kind = 'arrayBuffer') => { const r = await fetch(base + p, { cache: 'no-store' }); if (!r.ok) throw new Error('missing: ' + p); return r[kind](); };
const raw = async b => b instanceof Uint8Array ? b : new Uint8Array(b instanceof ArrayBuffer ? b : await b.arrayBuffer());
// ---- the launcher
const mem = new Map(), wait = new Map(); let playing = false, last = 0;
if (here) { chrome.webview.addEventListener('sharedbufferreceived', e => { const n = e.additionalData.buffer, f = wait.get(n); wait.delete(n); if (f) f(e.getBuffer()); else mem.set(n, e.getBuffer()); });
  for (const [ev, what] of [['paintChosen', 'chosen'], ['paintSheet', 'sheet']]) Bridge.on(ev, m => tell(what, m)); Bridge.on('gameStarted', () => tell('playing', playing = true)); Bridge.on('gameExited', () => tell('playing', playing = false)); }
async function big(cmd, args, parts) {      // large things go through memory that both share: parts = { name: Uint8Array, Blob or null }
  const L = [], data = []; let at = 0; for (const k in parts) if (parts[k]) { const d = await raw(parts[k]); L.push([k, at, d.length]); data.push(d); at += d.length + 15 & ~15; }
  const { buffer } = await Bridge.call('paint.buffer', { bytes: at }), m = mem.get(buffer) || await new Promise(r => wait.set(buffer, r)); mem.delete(buffer); const u = new Uint8Array(m); data.forEach((d, i) => u.set(d, L[i][1]));
  try { return await Bridge.call(cmd, { ...args, buffer, parts: L }); } finally { chrome.webview.releaseBuffer(m); } }
// ---- without a launcher
const D = new Map(), T = new Map(), url = (b, type) => URL.createObjectURL(new Blob([b], { type })), post = (n, b) => fetch('/file/' + n, { method: 'POST', body: b }).catch(() => 0); let next = 1;
export const io = {
  here, playing: () => playing, last: () => last,                                                                // is a game running; the car (number) of the last match, 0 = none yet: both are known after the first list()
  on(what, f) { (subs[what] ||= new Set()).add(f); return () => subs[what].delete(f); },                          // 'playing' (true, false), 'chosen' (the game or somebody else changed what is worn), 'sheet' ({ token }: the watched picture was saved again)
  // the cars of this PC, in the order of the strip: [{ name: 'crimson', type: 901, title: 'Crimson Fury', there: true, isNew: false }]
  async cars() { return here ? Bridge.call('paint.cars') : [...Object.entries(CARS).map(([name, c]) => ({ name, type: c.type, title: c.title, there: true, isNew: false })), ...Object.entries(NEW).map(([name, [type, title]]) => ({ name, type, title, there: true, isNew: true }))]; },
  car: name => get('/car/' + name + '.cvm'),                                                                       // -> ArrayBuffer
  thumb: name => here ? base + '/thumb/' + name + '.jpg' : T.get(name) || '',                                      // address of the car's small picture; none yet: the page makes one (P.shot) and gives it to keepThumb
  async keepThumb(name, jpeg) { if (here) return big('paint.thumb', { name }, { jpeg }); T.set(name, url(jpeg, 'image/jpeg')); },
  // the player's designs, newest first: [{ id, name, car, type, changed: '2026-12-22T..Z', number: 0 = never put on, pads: [who wears it], stale: true = changed since it was put on, share: 'yes' | 'put' | 'stale' | 'show', from: null or { item, creator, wheel } = a paint job out of the Showcase: to be worn, not to be opened }]
  async list() { if (!here) return [...D.values()].map(({ file, undo, ...d }) => d).reverse(); const r = await Bridge.call('paint.list'); playing = r.playing; last = r.last; return r.designs; },
  preview: id => here ? base + '/designs/' + id + '.jpg?' + Date.now() : (D.get(id) || {}).small || '',
  async open(id) { if (!here) { const d = D.get(id); return { file: d.file, undo: d.undo }; } return { file: await raw(await get('/designs/' + id + '.calypsopaint')), undo: await get('/designs/' + id + '.undo').then(raw, () => null) }; },
  async save({ id, name, car, type, file, undo, preview }) { if (here) return big('paint.save', { id }, { file, undo, preview }); if (!/^[0-9a-f]{32}$/.test(id)) console.error('io.save: a design has 32 hex digits as its id, the launcher refuses this one: ' + id); const was = D.get(id) || { number: 0, pads: [] }; D.delete(id); D.set(id, { ...was, id, name, car, type, file, undo, changed: new Date().toISOString(), stale: !!was.number, small: url(preview, 'image/jpeg') }); },
  async remove(id) { if (here) return Bridge.call('paint.remove', { id }); D.delete(id); },
  // "Put it on my car": all three files on the disk, then the lists -> { number }.  words from base.js, look = the 16 bytes of the .cdz
  async put({ doc, name, car, type, words, look, pads, colour, finish, cdz }) { if (here) return big('paint.put', { doc, name, type, words, look, pads }, { colour, finish, cdz }); await post('put_colour.dds', colour); await post('put_finish.dds', finish); await post('put.cdz', cdz); await post('put.json', JSON.stringify({ doc, name, car, type, words, look, pads })); for (const d of D.values()) if (d.type === type) d.pads = d.pads.filter(p => !pads.includes(p)); Object.assign(D.get(doc), { number: next, pads, stale: false }); return { number: next++ }; },
  async wear(id, pads = [0]) { if (here) return Bridge.call('paint.wear', { id, pads }); const w = D.get(id); for (const d of D.values()) if (d.type === w.type) d.pads = d.pads.filter(p => !pads.includes(p)); w.pads = pads; return { number: w.number }; },      // one out of the Showcase that is here already
  async paint(id) { return here ? raw(await get('/designs/' + id + '.cdz')) : D.get(id).cdz; },                 // its paint, for shown.js
  _bring(d) { D.set(d.id, d); },                                                                                    // (tests without a launcher)
  async off(type, pads = [0]) { if (here) return Bridge.call('paint.off', { type, pads }); for (const d of D.values()) if (d.type === type) d.pads = d.pads.filter(p => !pads.includes(p)); },                         // factory paint
  async saveAs(name, bytes) { if (here) return big('paint.saveAs', { name }, { bytes }); await post(name, bytes); return { path: name }; },                          // asks where -> { path } or null
  async share({ design, title, canWear }, { jpeg, small }) { if (here) return big('show.share', { design, title, canWear }, { jpeg, small }); await post('show.jpg', jpeg); await post('show_small.jpg', small); return Bridge.call('show.share', { design, title, canWear }); },         // on the wall of the Showcase -> { item }
  async clip(name, png) { if (here) return big('paint.clip', { name }, { png }); await post(name, png); },         // the FILE and the picture go onto the clipboard
  async pick() { const r = here ? await Bridge.call('paint.pick') : null; return r && { ...r, bytes: await io.again(r.token) }; },                                       // a picture that is watched from now on -> { token, name, bytes } or null
  again: async token => raw(await get('/designs/sheet/' + token)),
  async fonts() { try { const L = [...new Set((await queryLocalFonts()).map(f => f.family))]; if (L.length) return L; } catch { } return ['Bahnschrift', 'Impact', 'Segoe Script', 'Arial Black', 'Georgia', 'Consolas']; } };      // families on this PC, without the five we ship

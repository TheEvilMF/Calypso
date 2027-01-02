// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Earlier versions of every design, and the designs that were deleted (30 days). Both lie on this PC only, in the page's own store "calypso-versions".
//   kept(P, { id, file, preview })   put.js, just before a design is saved: takes the state that is about to be written over, when there is a reason to
//   worn(P)                          put.js, when the car wears it
//   list(design) -> [{ id, t, why, jpg }], newest first      bytes(id) -> the .calypsopaint file      trash(d), deleted(car), bringBack(id)      store(name, kinds) = a small store of this kind, also for pieces.js
import { io } from './io.js'; import { newId } from './engine/doc.js';
const MOST = 12, EACH = 60 << 20, ALL = 200 << 20, DAYS = 30 * 864e5, EVERY = 6e5;

// ---- a store: kinds = { name of the list: [what it can be searched by] }. Without one (no room, switched off) `ready` gives false and the page does not show what needs it
export function store(name, kinds) { let db = null; const ready = new Promise(yes => { let q; const end = () => yes(!!db); try { q = indexedDB.open(name, 1); } catch { return end(); } const t = setTimeout(end, 3000);
    q.onupgradeneeded = () => { for (const k in kinds) { const s = q.result.createObjectStore(k, { keyPath: 'id' }); for (const i of kinds[k]) s.createIndex(i, i); } }; q.onerror = q.onblocked = end; q.onsuccess = () => { clearTimeout(t); db = q.result; end(); }; });
  const ask = (kind, mode, f) => ready.then(() => new Promise((yes, no) => { if (!db) return yes(undefined); const t = db.transaction(kind, mode), q = f(t.objectStore(kind)); if (mode === 'readonly') q.onsuccess = () => yes(q.result); else t.oncomplete = () => yes(q.result); q.onerror = t.onabort = () => no(q.error || t.error); }));
  return { ready, all: (kind, by, key) => ask(kind, 'readonly', s => by ? s.index(by).getAll(key) : s.getAll()).then(r => r || []), get: (kind, id) => ask(kind, 'readonly', s => s.get(id)), put: (kind, o) => ask(kind, 'readwrite', s => s.put(o)), del: (kind, id) => ask(kind, 'readwrite', s => s.delete(id)) }; }
const DB = store('calypso-versions', { info: ['design'], data: [], bin: ['car'] }), raw = async b => new Uint8Array(b instanceof ArrayBuffer ? b : b.buffer && b.byteLength !== undefined ? b : await new Response(b).arrayBuffer());
const sum = async b => [...new Uint8Array(await crypto.subtle.digest('SHA-1', b))].map(x => x.toString(16).padStart(2, '0')).join(''), subs = new Set(), tell = () => { for (const f of subs) f(); }; export const on = f => { subs.add(f); return () => subs.delete(f); }; export const ready = DB.ready;
const jpegOf = async id => { const u = io.preview(id); return u ? raw(await (await fetch(u)).arrayBuffer()) : null; };

// ---- what is kept, and when
const seen = new Map(), own = d => d.layers.filter(l => !l.lock && !['wear', 'original', 'dirt'].includes(l.type));
// a step that turns the whole design over: nothing of it is left (a Look, Twist it), or much came in at once
const big = (was, { doc, label }) => label === 'The newer fit' ? 'the newer fit' : /^Layers of /.test(label) ? 'the added layers' : own(was).length && !own(was).some(l => doc.layers.some(x => x.id === l.id)) && own(doc).length ? label : '';
let chain = Promise.resolve(); const quiet = f => chain = chain.then(f).catch(e => { console.warn('versions: ' + e); });
export const kept = (P, f) => quiet(async () => { if (!await DB.ready) return; const H = P.H, step = H.steps[H.at]; let s = seen.get(f.id);
  if (!s || s.H !== H) { for (const k of seen.values()) k.last = null; seen.set(f.id, s = { t: Date.now(), H }); let old = null; if (P.page.designs.some(d => d.id === f.id)) try { old = { file: await raw((await io.open(f.id)).file), preview: await jpegOf(f.id) }; } catch { } if (old) await add(f.id, 'As it was opened', old); }
  else if (s.last) { const i = H.steps.indexOf(s.step), from = i < 0 ? H.at : i + 1, why = H.steps.slice(from, H.at + 1).map((x, n) => from + n ? big(H.steps[from + n - 1].doc, x) : '').find(Boolean); if (why && step !== s.step) await add(f.id, 'Before ' + why, s.last); }
  if (Date.now() - s.t > EVERY && !io.playing()) await add(f.id, '', f); Object.assign(s, { last: f, step }); });
export const worn = P => quiet(async () => { const d = P.H && P.H.doc, s = d && seen.get(d.id); if (s && s.last) await add(d.id, 'On your car', s.last); });
async function add(design, why, { file, preview }) { const s = seen.get(design); if (s) s.t = Date.now(); if (!file || file.length > EACH) return; const hash = await sum(file), L = await DB.all('info', 'design', design), same = L.find(v => v.hash === hash);
  if (same) { if (why === 'On your car' && same.why !== why) await DB.put('info', { ...same, why }); return tell(); }
  const id = newId(); await DB.put('data', { id, file }); await DB.put('info', { id, design, t: Date.now(), why, hash, size: file.length, jpg: preview }); await thin(design); tell(); }
// twelve of a design: the first and the newest stay, out goes the one whose neighbours lie nearest. What a car has worn counts four times. Over 200 MB the oldest of all go
async function thin(design) { const L = (await DB.all('info', 'design', design)).sort((a, b) => a.t - b.t), w = i => (L[i + 1].t - L[i - 1].t) * (L[i].why === 'On your car' ? 4 : L[i].why ? 2 : 1); while (L.length > MOST) { let low = 1; for (let i = 2; i < L.length - 1; i++) if (w(i) < w(low)) low = i; await drop(L.splice(low, 1)[0].id); }
  const A = (await DB.all('info')).sort((a, b) => a.t - b.t); let all = A.reduce((n, v) => n + v.size, 0); while (all > ALL && A.length > 1) { const v = A.shift(); all -= v.size; await drop(v.id); } }
const drop = async id => { await DB.del('info', id); await DB.del('data', id); };
export const list = async design => { await chain; return (await DB.all('info', 'design', design)).sort((a, b) => b.t - a.t); };
export const bytes = async id => { const d = await DB.get('data', id); return d ? d.file : null; };

// ---- deleted designs
export async function trash(d) { const f = await io.open(d.id), file = await raw(f.file), undo = f.undo ? await raw(f.undo) : null; await DB.put('data', { id: 'bin' + d.id, file, undo }); await DB.put('bin', { id: d.id, name: d.name, car: d.car, type: d.type, t: Date.now(), jpg: await jpegOf(d.id).catch(() => null) }); }
export async function deleted(car) { if (!await DB.ready) return []; const A = await DB.all('bin'), now = Date.now(); for (const b of A) if (now - b.t > DAYS) { await DB.del('bin', b.id); await DB.del('data', 'bin' + b.id); for (const v of await DB.all('info', 'design', b.id)) await drop(v.id); } return A.filter(b => b.car === car && now - b.t <= DAYS).sort((a, b) => b.t - a.t); }
const blank = async () => { const c = new OffscreenCanvas(560, 315); c.getContext('2d').fillRect(0, 0, 560, 315); return new Uint8Array(await (await c.convertToBlob({ type: 'image/jpeg' })).arrayBuffer()); };
export async function bringBack(id) { const b = await DB.get('bin', id), f = await DB.get('data', 'bin' + id); if (!b || !f) return false; const jpg = b.jpg && b.jpg.length ? b.jpg : await blank(); await io.save({ id, name: b.name, car: b.car, type: b.type, file: f.file, undo: f.undo, preview: jpg });      // the launcher takes no design without a picture
  await DB.del('bin', id); await DB.del('data', 'bin' + id); return true; }

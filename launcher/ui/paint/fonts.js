// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Fonts: the five we ship (SIL OFL 1.1: fonts/), those of this PC, and whether a font is there.
//   load() before the first design is opened      has(name) for P.hasFont      list() -> the families of this PC, asked once in a quiet moment (up to 2 s), known() what is there of them now      weight(name)
import { io } from './io.js';
export const SHIPPED = { 'Metal Mania': 'MetalMania-Regular.ttf', 'Anton': 'Anton-Regular.ttf', 'Rubik Dirt': 'RubikDirt-Regular.ttf', 'Rubik Distressed': 'RubikDistressed-Regular.ttf', 'Bebas Neue': 'BebasNeue-Regular.ttf' };
const there = new Set(); let loading = null;                // a shipped font whose file is missing counts as not there: the stored picture of a text is shown then
export const load = () => loading ||= Promise.all(Object.entries(SHIPPED).map(([name, file]) => new FontFace(name, 'url(' + new URL('./fonts/' + file, import.meta.url) + ')').load().then(f => { document.fonts.add(f); there.add(name); }, () => 0)));
let x, asked = null, all = null; const wide = f => (x.font = '80px ' + f, x.measureText('Wmgi08&lo').width), seen = new Map(), plain = n => String(n).replace(/["\\;{}]/g, '');
export const has = name => { if (name in SHIPPED && there.has(name)) return true; if (all && all.includes(name)) return true; if (!seen.has(name)) { x ||= new OffscreenCanvas(8, 8).getContext('2d'); seen.set(name, ['serif', 'monospace'].some(k => wide('"' + plain(name) + '", ' + k) !== wide(k))); } return seen.get(name); };
export const known = () => all, quiet = f => (window.requestIdleCallback || (g => setTimeout(g, 300)))(f, { timeout: 1200 });
// the browser may refuse before the first click of the player: then a handful of names comes back, and the next list() asks once more
export const list = () => (all && all.length < 12 && (asked = null), asked) || (asked = new Promise(yes => quiet(() => io.fonts().then(L => yes(all = [...new Set(L.map(plain))].filter(n => n && !(n in SHIPPED) && n[0] !== '@').sort((a, b) => a.localeCompare(b, 'en', { sensitivity: 'base' }))), () => yes(all = ['Arial', 'Bahnschrift', 'Georgia', 'Impact', 'Segoe Script', 'Segoe UI'].filter(has))))));
// the first eight rows as drawn: ours and three of Windows
export const FIRST = ['Metal Mania', 'Impact', 'Anton', 'Rubik Dirt', 'Rubik Distressed', 'Bebas Neue', 'Bahnschrift', 'Segoe Script'];
export const rows = () => { const L = FIRST.filter(n => n in SHIPPED ? there.has(n) : has(n)); return [...L, ...(all || []).filter(n => !L.includes(n))]; };

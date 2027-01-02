// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What the pages Looks, Twist it, Paint card and "Same paint on another car" share: their stylesheet, a quiet moment, small pictures one after another, taking a ready design.
import { el, icon, put } from './ui.js'; import { made } from './roll.js'; import { withLocked } from './stay.js';
const wait = ms => new Promise(r => setTimeout(r, ms)); let css = null;
export const dress = () => css ||= new Promise(r => { const l = Object.assign(document.createElement('link'), { id: 'tw-css', rel: 'stylesheet', href: new URL('./tw.css', import.meta.url).href }); l.onload = l.onerror = r; document.head.append(l); });
// ---- a quiet moment: no key, no wheel, nothing held, the camera stands still. Whatever costs more than one picture waits for it, so the page never sticks to the mouse
const hand = { t: 0, held: false }; for (const e of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'wheel', 'keydown']) addEventListener(e, ev => { if (e !== 'pointermove' || ev.buttons) hand.t = performance.now(); if (e.startsWith('pointer')) hand.held = !!ev.buttons; }, { passive: true, capture: true });
export async function calm(P, ms = 180) { for (;;) { const rest = hand.t + ms - performance.now(); if (rest > 0 || hand.held || P.view && P.view.fly) await wait(Math.max(40, rest)); else break; } await new Promise(r => requestAnimationFrame(() => setTimeout(r, 0))); }
// ---- small pictures of THIS car in other designs, one after another
export class Pictures {
  constructor(P) { this.P = P; this.e = P.e; this.Q = []; }
  add(make, w, h, done, o = {}) { this.Q.push({ make, w, h, done, o }); this.run(); }                      // make = a document, or a function that makes it when its turn comes; done(address of the picture)
  async run() { if (this.on) return; this.on = true; const { P, e } = this; try { while (this.Q.length) { await calm(P); const q = this.Q.shift(); if (!q || this.dead || P.e !== e) break; if (q.o.off && q.o.off()) continue;
    try { const b = await P.shot(q.w, q.h, { doc: typeof q.make === 'function' ? q.make() : q.make, view: [-.86, .16], area: [.90, .84], quality: .86, ...q.o.shot }); if (!this.dead && P.e === e) q.done(URL.createObjectURL(b)); } catch (x) { if (!this.dead && P.e === e) console.error(x); } } } finally { this.on = false; } }
  stop() { this.dead = true; this.Q.length = 0; } }
// ---- a ready design on the car. What the player has named himself keeps its name, a name that came from here is replaced
const own = n => { const k = (n || '').trim(); return !k || /^(untitled|new paint( \d+)?)$/i.test(k) || made(k) || made(k.replace(/ \d+$/, '')); };
export function wearing(P, d) { const old = P.H.doc; let name = old.name; if (own(name)) { const had = new Set((P.page ? P.page.designs : []).filter(x => x.id !== old.id).map(x => x.name.toLowerCase())); name = d.name; for (let i = 2; had.has(name.toLowerCase()); i++) name = d.name.slice(0, 21) + ' ' + i; } return { ...old, name, base: d.base, look: d.look, wheels: d.wheels, layers: withLocked(old, d.layers) }; }
export async function take(P, d, label) { const e = P.e; for (const l of d.layers) await P.paints(l); return P.e === e ? P.set(wearing(P, d), label, null, '') : null; }      // one step of undo
// ---- pieces
export const legend = (...L) => put(el('span', 'tw-legend'), ...L.map(([keys, text]) => put(el('span'), ...keys.map(k => el('b', 'key', k)), text)));
export const tile = (name, click, colour = '') => { const n = put(el('button', 'tw-d', '', { click }), el('i'), el('b', '', name)); n.title = name; if (colour) n.firstChild.style.background = colour; n.picture = u => { n.classList.toggle('has', !!u); n.style.backgroundImage = u ? `url("${u}")` : ''; return n; }; return n; };
export const item = (ic, name, text, click) => { const b = el('b', '', name), s = el('small', '', text), n = put(el('button', 'm', '', { click }), icon(ic), put(el('div'), b, s)); n.say = (a, c) => { b.textContent = a; s.textContent = c; }; return n; };

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Page 09, "Twist it": a whole paint job with every press (roll.js throws the dice). The real car wears it at once, but nothing is changed until it is taken: whoever leaves has his own paint back.
import { button, chips, el, head, put, say, slider } from './ui.js'; import { MOODS, roll } from './roll.js'; import { Pictures, calm, dress, legend, take, tile, wearing } from './tw.js'; import { locked, loose, stay } from './stay.js';
const MOST = 8, STAND = [850, 433, 1040, 540], LOOK = [-.86, .16], S = { mood: 'Anything', crazy: .6, keep: [] }, CARS = new Map();      // the rolls of every car stay as long as the launcher runs
const of = name => { if (!CARS.has(name)) CARS.set(name, { rolls: [], at: -1 }); return CARS.get(name); };
export const rolls = name => of(name).rolls;      // [{ doc, name, url }], oldest first: the drawer "Looks" shows them, too
let T = null;      // what belongs to the open page

function draw() { const { P, C } = T, r = C.rolls[C.at]; T.name.textContent = r ? r.name : ''; T.sub.textContent = r ? `${P.title} \u00b7 roll ${C.at + 1} of ${C.rolls.length}` : P.title;
  T.strip.replaceChildren(...Array.from({ length: MOST }, (_, i) => { const q = C.rolls[i]; if (!q) return el('div', 'tw-d none'); if (!q.tile) { q.tile = tile(q.name, () => T && show(C.rolls.indexOf(q)), q.tones && q.tones[0]); q.tile.picture(q.url); } q.tile.classList.toggle('on', i === C.at); return q.tile; })); }
// a roll goes to the end of the strip, the ninth pushes the first one out
function add(r) { const { C } = T; C.rolls.push(r); while (C.rolls.length > MOST) { const old = C.rolls.shift(); C.at--; if (old.url) URL.revokeObjectURL(old.url); } T.pics.add(() => wearing(T.P, r.doc), 352, 244, u => { r.url = u; if (r.tile) r.tile.picture(u); }, { off: () => !C.rolls.includes(r) }); return r; }
function dice(more = {}) { const { P, C } = T; return roll(P, { mood: S.mood, crazy: S.crazy, had: new Set(C.rolls.map(r => r.name)), ...more }); }
async function show(i) { const t = T, { P, C } = t, r = C.rolls[i]; if (!r) return; C.at = i; r.seen = true; draw(); const e = P.e; for (const l of r.doc.layers) await P.paints(l); if (T !== t || P.e !== e || C.rolls[C.at] !== r) return; P.set(wearing(P, r.doc), '', null, ''); }      // no label = no step of undo
async function again() {
  const t = T; if (!t || t.putting) return; if (t.busy) { t.more = true; return; } t.busy = true;
  try { const { P, C } = t, from = S.keep.length ? C.rolls[C.at] || { doc: loose(P.H.doc) } : null; add(dice({ keep: S.keep, from })); await show(C.rolls.length - 1); await new Promise(r => requestAnimationFrame(() => setTimeout(r, 0))); } catch (e) { console.error(e); say('That one went wrong. Once more, please.', true); }
  finally { t.busy = false; if (T === t) { if (t.more) { t.more = false; again(); } else fill(); } } }
// the strip is never half empty: ideas for the free places, made while nobody touches anything
async function fill() { const t = T; if (!t || t.filling) return; t.filling = true; try { while (T === t && t.C.rolls.length < MOST) { await calm(t.P, 260); if (T !== t || t.busy || t.putting || t.C.rolls.length >= MOST) break; add(dice()); draw(); } } catch (e) { console.error(e); } finally { t.filling = false; } }
function mood(v) { S.mood = v; const { C } = T, r = C.rolls[C.at]; C.rolls = C.rolls.filter(q => q.seen); C.at = C.rolls.indexOf(r); again(); }      // what nobody has seen yet was made for the old mood
async function accept() { const t = T, r = t && t.C.rolls[t.C.at]; if (!r || t.putting) return false; const { P } = t; return !!await take(P, r.doc, 'Twist it') && (t.taken = r, true); }
async function mine() { const { P } = T || {}; if (await accept()) { const n = P.doc.name; await P.go(''); say(n + ' is yours now.', false, 'Every part of it is a layer you can change.'); } }
async function wear() { const t = T; if (!t || t.putting || !await accept()) return; t.putting = true; try { await t.P.page.put(t.put); } finally { t.putting = false; } }

const M = { id: 'twist', title: 'Twist it', key: 'R', full: true, owns: () => false,
  async open(P, box, arg) { await dress(); if (P.tool !== M || !P.H) return; const C = of(P.name); if (P.hand) P.select(''); P.page.root.classList.add('tw-on'); P.page.stand(STAND, 1); P.page.look(LOOK, 450);
    const name = el('div', 'nm'), sub = el('p'), strip = el('div', 'tw-rolls'), crazy = slider('Tame', { value: S.crazy, show: () => 'Insane' }, v => { S.crazy = v; }), putB = button('Put it on my car', wear, 'ghost', 'check'); crazy.addEventListener('settled', ev => { ev.stopPropagation(); again(); });
    T = { P, C, name, sub, strip, put: putB, pics: new Pictures(P) }; const part = (h, n) => put(el('div'), head(h), n);
    put(box, put(el('div', 'tw-head'), el('h1', '', 'Twist it'), name, sub), put(el('div', 'tw-opts'), part('Mood', chips(MOODS, S.mood, mood)), part('How crazy', crazy), part('Keep from this one', chips([{ id: 'colours', name: 'Colors' }, { id: 'graphics', name: 'Graphics' }, { id: 'finish', name: 'Finish' }, ...locked(P.H.doc).length ? [{ id: 'locked', name: 'Locked layers' }] : []], stay.on ? [...S.keep, 'locked'] : S.keep, v => { const was = stay.on; if (locked(P.H.doc).length) stay.on = v.includes('locked'); S.keep = v.filter(k => k !== 'locked'); if (was !== stay.on) show(T.C.at); }, { many: true }))), strip,
      put(el('div', 'tw-bot'), button('Twist it again', again, 'plate', 'dice'), button('Take it and change it', mine, 'ghost', 'brush'), putB, legend([['Space'], 'Twist'], [['\u2190', '\u2192'], 'Look back'], [['Enter'], 'Take it'])));
    if (arg && arg.rolls) { C.rolls = []; for (const r of arg.rolls) add({ ...r, seen: true }); C.at = arg.at || 0; } draw(); if (C.rolls.length) { await show(Math.max(0, C.at)); fill(); } else again(); },
  close(P) { const t = T; T = null; if (t) t.pics.stop(); P.page.root.classList.remove('tw-on'); if (P.H && P.live && P.doc !== P.H.doc) P.set(P.H.doc, '', null, ''); },
  key(P, ev) { if (!T) return false; if (ev.ctrlKey || ev.metaKey) return !/^s$/i.test(ev.key); const k = ev.key; if (k === ' ') { if (!ev.repeat) again(); return true; } if (k === 'ArrowLeft' || k === 'ArrowRight') { const { C } = T; show(Math.min(C.rolls.length - 1, Math.max(0, C.at + (k === 'ArrowLeft' ? -1 : 1)))); return true; } if (k === 'Enter') { if (!ev.repeat) mine(); return true; } return false; },
  pad(P, press) { if (!T) return false; const { C } = T; for (const b of press) { if (b === 0) again(); if (b === 2) mine(); if (b === 3 || b === 9) wear(); if (b === 14 || b === 15) show(Math.min(C.rolls.length - 1, Math.max(0, C.at + (b === 14 ? -1 : 1)))); } return press.some(b => [0, 2, 3, 9, 14, 15].includes(b)); } };
export default M;

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The page SHOWCASE: the paint jobs of all players on one wall. Look, rate, comment, put one on your own car, share your own (ui/paint/post.js makes the picture and sends it).
   Everything real is done by the launcher (Services/ShowMessages.cs, the commands show.*; contract: our notes); pictures come from https://disc.calypso/show/.
   Titles, names and comments are strangers' words: they only ever go in as textContent (h() below), never as HTML.
   window.Showcase = { state, on(f), enter(), open(item), refresh() }: what the paint shop needs of it. */
'use strict';
{
const LIMITS = { title: 24, comment: 200, jpeg: 307200, small: 61440, cdz: 1048576 };
const V = { st: { open: 'asking', name: null, write: false, why: null, limits: LIMITS }, sort: 'new', type: 0, kept: new Map(), no: 0, busy: false, said: '', cars: null, one: null, layer: '', f: null, subs: new Set(), here: false, busyOf: null, worn: new Map() };
const TABS = [['new', 'Newest'], ['top', 'Top rated'], ['down', 'Most downloaded'], ['mine', 'Mine']], FRESH = 60000;

/* ---- small things ---- */
const h = (tag, cls = '', text = '', on = {}) => { const n = document.createElement(tag); if (cls) n.className = cls; if (text !== '') n.textContent = text; for (const k in on) n.addEventListener(k, on[k]); return n; };
const put = (n, ...kids) => { n.append(...kids.filter(k => k !== null && k !== undefined && k !== false)); return n; };
const ICON = { down: '<path d="M12 4v11M7 10.5l5 5 5-5M5 20h14"/>', talk: '<path d="M4 5h16v11H10l-5 4v-4H4z"/>', lock: '<path d="M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 0 1 7 0v3"/>', check: '<path d="M4.5 12.5l5 5 10-11"/>', plus: '<path d="M12 5v14M5 12h14"/>', flag: '<path d="M6 21V4h11l-2.5 4 2.5 4H6"/>',
  prev: '<path d="M15 5l-7 7 7 7"/>', next: '<path d="M9 5l7 7-7 7"/>', car: '<path d="M3 15v-3l3-1 2.5-4h7L19 11l2 1v3zM7 18a1.8 1.8 0 1 0 0-3.6A1.8 1.8 0 0 0 7 18zM17 18a1.8 1.8 0 1 0 0-3.6 1.8 1.8 0 0 0 0 3.6z"/>', bin: '<path d="M5 7h14M10 7V4h4v3M7 7l1 13h8l1-13"/>', x: '<path d="M6 6l12 12M18 6L6 18"/>', big: '<path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"/>' };
const icon = (name, cls = '') => { const n = document.createElementNS('http://www.w3.org/2000/svg', 'svg'); n.setAttribute('viewBox', '0 0 24 24'); n.setAttribute('class', 'i ' + cls); n.setAttribute('aria-hidden', 'true'); n.innerHTML = ICON[name]; return n; };
/* the page's own buttons: all of them can be reached with the arrows (data-f) */
const btn = (text, click, cls = 'ghost', ic = '') => { const n = h('button', 'btn ' + cls, '', { click }); n.dataset.f = ''; if (ic) n.append(icon(ic)); if (text) n.append(h('span', '', text)); return n; };
const stars = (v, cls = '') => { const n = h('span', 'stars ' + cls), i = h('i'); i.style.width = clamp(v, 0, 5) * 20 + '%'; n.append(i); return n; };
const many = (n, one, more) => n === 1 ? '1 ' + one : num(n) + ' ' + more;
const short = n => n < 10000 ? num(n) : n < 1e6 ? (n / 1000).toFixed(n < 1e5 ? 1 : 0) + 'k' : (n / 1e6).toFixed(1) + 'M';
const when = iso => { const d = new Date(iso), n = new Date(); if (isNaN(d)) return ''; const day = x => Math.floor((x - x.getTimezoneOffset() * 60000) / 864e5), k = day(n) - day(d), m = Math.max(0, Math.round((n - d) / 60000));
  return m < 2 ? 'just now' : m < 60 ? `${m} minutes ago` : k <= 0 ? (m < 120 ? 'an hour ago' : `${Math.floor(m / 60)} hours ago`) : k === 1 ? 'yesterday' : k < 7 ? `${k} days ago` : `${d.getDate()} ${'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split(' ')[d.getMonth()]}${d.getFullYear() === n.getFullYear() ? '' : ' ' + d.getFullYear()}`; };
const root = () => $('#s-showcase'), q = s => $(s, root());
const call = (cmd, a) => Bridge.call('show.' + cmd, a || {});
const lim = k => (V.st.limits && V.st.limits[k]) || LIMITS[k];
const carName = type => ((V.cars || []).find(c => c.type === type) || {}).title || 'This car';
/* what he may not do, said once in plain words */
function allowed() { if (V.st.open === 'open' && V.st.write) return true; toast(V.st.open !== 'open' ? 'The Showcase is closed right now.' : V.st.why || 'You need a name for that. You pick it in the game, the first time you open ONLINE.', true); return false; }

/* ---- the lists: one for each tab and car, kept for a minute ---- */
const key = () => V.sort + ':' + V.type;
const now = () => V.kept.get(key()) || null;
async function load(more = false) {
  const k = key(), had = V.kept.get(k); if (V.st.open !== 'open' || (more && (V.busy || !had || had.next === null))) return;
  const my = ++V.no; V.busy = true; if (!more && !had) wall();
  try {
    const r = await call('list', { sort: V.sort, type: V.type, from: more ? had.next : 0 }); if (my !== V.no) return;
    const known = new Set(more ? had.items.map(i => i.id) : []), items = r.items.filter(i => !known.has(i.id));      // (somebody hung up a new one meanwhile: the parts overlap)
    V.kept.set(k, { items: more ? [...had.items, ...items] : items, next: r.next ?? null, total: r.total | 0, at: performance.now(), top: had && !more ? 0 : had ? had.top : 0 }); V.said = '';
    V.busy = false; more ? grow(items) : wall();
  } catch (e) { if (my !== V.no) return; V.busy = false; if (more) { V.kept.get(k).next = null; toast(e.message, true); } else if (had) toast(e.message, true); else { V.said = e.message; wall(); } }
  finally { if (my === V.no) { V.busy = false; foot(); } }
}
function see() { const l = now(); nobody(); if (l) { wall(); q('.wall').scrollTop = l.top || 0; } if (!l || performance.now() - l.at > FRESH) load(); else ++V.no, V.busy = false; tabs(); foot(); }
function sort(s) { if (V.sort === s && now()) return; V.sort = s; V.said = ''; if (!now()) wall(); see(); }
function only(type) { V.type = type; if (V.sort === 'mine' && type) V.sort = 'new'; close(''); see(); }
/* an item has changed: everywhere it stands */
function follow(i) {
  for (const l of V.kept.values()) { const n = l.items.findIndex(x => x.id === i.id); if (n >= 0) l.items[n] = i; }
  const c = [...$$('.pj', root())].find(c => c.dataset.id === i.id); if (c) fill(c, i); if (V.one && V.one.item.id === i.id) { V.one.item = i; one(); }
}
function gone(id) { for (const l of V.kept.values()) { const n = l.items.findIndex(x => x.id === id); if (n >= 0) { l.items.splice(n, 1); l.total = Math.max(0, l.total - 1); } } }

/* ================================================================ the wall ================================================================ */
function card(i, hero) { const c = h('button', 'pj-s pj' + (hero ? ' first' : ''), '', { click: () => open(i.id) }); c.dataset.f = ''; c.dataset.id = i.id; put(c, h('span', 'pic'), h('span', 'ov'), h('span', 'tags')); fill(c, i); return c; }
function fill(c, i) {
  const ov = $('.ov', c), tags = $('.tags', c), who = put(h('span', 'who'), h('span', 'car', i.carTitle), h('span', 'by', i.mine ? 'by you' : 'by ' + i.by)), rate = put(h('span', 'rate'), stars(i.stars), i.votes ? h('b', '', i.stars.toFixed(1)) : null, h('span', 'mut', i.votes ? `(${short(i.votes)})` : 'no votes yet'));
  const n = (ic, v, t) => { const s = put(h('span', 'n'), icon(ic), h('b', '', short(v))); s.title = t; return s; };
  ov.replaceChildren(h('b', 'ttl', i.title), who, put(h('span', 'nums'), rate, put(h('span', 'cnt'), n('down', i.downloads, many(i.downloads, 'player has it', 'players have it')), n('talk', i.comments, many(i.comments, 'comment', 'comments')))));
  tags.replaceChildren(...[i.worn > 0 && !i.mine && put(h('span', 'tag have'), icon('check'), 'You have it'), i.mine && h('span', 'tag', 'Yours'), !i.canWear && put(h('span', 'tag look'), icon('lock'), 'Look only')].filter(Boolean));
  c.setAttribute('aria-label', `${i.title}, ${i.carTitle}, by ${i.by}`); const p = $('.pic', c); if (p.dataset.url !== (i.small || i.picture)) { p.dataset.url = i.small || i.picture; picture(p, i, c.classList.contains('first')); }
}
/* the small picture for the wall. On a large screen, or for the first one, the big one takes its place as soon as it stands still in sight */
function picture(p, i, hero) {
  const m = h('img'); m.alt = ''; m.decoding = 'async'; m.draggable = false; m.addEventListener('load', () => p.classList.add('has')); m.addEventListener('error', () => { p.classList.add('no'); p.replaceChildren(icon('car')); });
  m.loading = 'lazy'; m.src = i.small || i.picture; p.classList.remove('has', 'no'); p.replaceChildren(m); if (i.small && i.picture && (hero || sharp())) { p.dataset.big = i.picture; eye.observe(p); }
}
const sharp = () => root().getBoundingClientRect().width / 1600 * (devicePixelRatio || 1) > 1.35;      // (a card is wider than 650 real pixels then, the small picture has 480)
const eye = new IntersectionObserver(L => { for (const e of L) { const p = e.target; clearTimeout(p.soon); if (!e.isIntersecting) continue; p.soon = setTimeout(() => { eye.unobserve(p); const m = $('img', p), b = new Image(), u = p.dataset.big; if (!m || !u) return; b.src = u; b.decode().then(() => { if (m.isConnected) m.src = u; }, () => 0); }, 350); } }, { threshold: .2 });
const invite = text => { const c = h('button', 'pj invite', '', { click: share }); c.dataset.f = ''; return put(c, icon('plus'), h('b', '', text)); };
const mid = (head, text, ...b) => put(h('div', 'say'), h('h3', '', head), h('p', '', text), b.length ? put(h('div', 'btns'), ...b) : null);
const frames = (n, cls) => put(h('div', 'grid ' + cls), ...Array.from({ length: n }, (_, i) => h('div', 'pj' + (i ? '' : ' first'))));

function wall() {
  const w = q('.wall'); if (!w) return; if (V.auto) nobody(); const l = now(), st = V.st, shut = st.open === 'closed'; root().classList.toggle('shut', shut); w.classList.remove('still'); w.onscroll = null;
  const show = (...n) => { w.replaceChildren(...n); w.classList.add('still'); w.scrollTop = 0; };
  if (shut) show(put(h('div', 'shutter'), h('span', 'slats'), mid('Closed right now', (st.note || '').replace(/^The Showcase is closed right now\. */, '') || 'The Showcase is having a break. It opens by itself when it is back.', btn('Paint a car meanwhile', () => go('paint'), 'plate'))));
  else if (st.open === 'asking' || (!l && !V.said)) show(frames(5, 'wait'));
  else if (!l) show(frames(5, 'dim'), mid('That did not work', V.said, btn('Try again', () => { V.said = ''; load(); }, 'plate')));
  else if (!l.items.length) {
    if (V.sort === 'mine') show(frames(5, 'dim'), st.write ? mid('Nothing of yours here yet', 'Share your best paint job. Everybody with Calypso sees it, rates it and can write to you.', btn('Share a paint job', share, 'plate')) : mid('Nothing of yours here yet', st.why || '', btn('See the newest', () => sort('new'), 'plate')));
    else if (V.type) show(frames(5, 'dim'), mid(`No ${carName(V.type)} here yet`, 'Paint one and yours is the first.', btn('Share a paint job', share, 'plate'), btn('See every car', () => only(0))));
    else show(frames(5, 'dim'), mid('The walls are empty', 'Share the very first paint job. Everybody with Calypso sees it here.', btn('Be the first', share, 'plate')));
  } else {
    const g = h('div', 'grid'), first = V.sort !== 'mine'; put(g, ...l.items.map((i, n) => card(i, first && n === 0))); w.replaceChildren(g); w.onscroll = () => { const k = now(); if (k) k.top = w.scrollTop; near(); }; if (l.next === null) g.append(invite(l.items.length < 3 ? 'Yours could hang here' : 'Share yours, too')); near();
  }
  keepFocus(); tabs(); foot(); legend();
}
/* more of them, under those that hang there already */
function grow(items) { const g = q('.wall .grid'), l = now(); if (!g || !l) return; put(g, ...items.map(i => card(i, false))); if (l.next === null) g.append(invite('Share yours, too')); near(); }
function near() { const w = q('.wall'), l = now(); if (l && l.next !== null && !V.busy && w.scrollHeight - w.scrollTop - w.clientHeight < 700) load(true); }
function tabs() {
  for (const t of $$('.mtabs [data-tab]', root())) t.classList.toggle('on', t.dataset.tab === V.sort);
  const f = q('.which'); f.classList.toggle('on', !!V.type); f.replaceChildren(icon('car'), h('span', '', V.type ? carName(V.type) : 'Every car')); q('.every').classList.toggle('hidden', !V.type);
}
function foot() {
  const f = q('.foot'), l = now(), st = V.st, w = !st.write && st.open === 'open'; f.classList.toggle('warn', w && !!st.why); f.textContent = w && st.why ? st.why : st.open === 'open' && l && l.total ? [many(l.total, 'paint job', 'paint jobs'), st.name && 'you are ' + st.name].filter(Boolean).join(' \u00b7 ') : ''; f.title = f.textContent;
  q('.share').classList.toggle('dim', st.open !== 'open' || !st.write);
}

/* ================================================================ one paint job, over the whole page ================================================================ */
async function open(id, known) {
  const l = now(), item = known || (l && l.items.find(i => i.id === id)); if (!item) return; const o = V.one = { item, comments: null, next: null, said: '', busy: false, draft: V.one && V.one.item.id === id ? V.one.draft : '' }; V.layer = 'one'; V.back = id; build(); one(); nobody(); keepFocus(); legend(); wearing();
  try { const r = await call('item', { id }); if (V.one !== o) return; Object.assign(o, { comments: r.comments, next: r.next ?? null }); follow(r.item); talk(); } catch (e) { if (V.one !== o) return; o.said = e.message; talk(); }
}
/* is it on his car right now? (worn only says that he has it) */
async function wearing() { const o = V.one; try { const r = await Bridge.call('paint.list'), d = r && r.designs && r.designs.find(d => d.from && d.from.item === o.item.id); o.on = !!d && (d.pads || []).includes(0); } catch { o.on = undefined; } if (V.one === o) deed(); }
function close(to) {
  if (V.layer === 'one' && to === '') { V.one = null; const p = q('.one'); p.classList.remove('on', 'whole'); p.replaceChildren(); }
  if (V.layer === 'pick') q('.pick').classList.remove('on'); V.layer = to || (V.one ? 'one' : ''); nobody(); if (!V.layer && V.back) { V.f = [...$$('.pj', root())].find(c => c.dataset.id === V.back) || null; if (V.f) V.f.scrollIntoView({ block: 'nearest' }); V.back = ''; } keepFocus(); legend();
}
function build() {
  const p = q('.one'), air = h('canvas', 'air'), frame = h('button', 'shot-l', '', { click: () => whole() }), side = (d, name) => { const b = h('button', 'step ' + d, '', { click: () => step(d === 'prev' ? -1 : 1) }); b.title = name; b.append(icon(d)); return b; }; air.width = 48; air.height = 30; frame.dataset.f = ''; frame.title = 'The picture alone';
  const box = h('textarea'); box.maxLength = lim('comment'); box.rows = 2; box.spellcheck = false; box.placeholder = 'Say something about it'; box.setAttribute('aria-label', 'Your comment'); box.dataset.f = ''; box.value = V.one.draft || '';
  box.addEventListener('input', () => { if (/[\r\n]/.test(box.value)) box.value = box.value.replace(/[\r\n]+/g, ' '); V.one.draft = box.value; count(); });
  box.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') { e.preventDefault(); say(); } else if (e.key === 'Escape') { e.preventDefault(); box.blur(); } }); for (const ev of ['focus', 'blur']) box.addEventListener(ev, () => { q('.write').classList.toggle('in', ev === 'focus'); legend(); });
  const list = h('div', 'talks'); list.addEventListener('scroll', () => { if (list.scrollHeight - list.scrollTop - list.clientHeight < 400) older(); }, { passive: true });
  p.replaceChildren(air, frame, side('prev', 'The one before'), side('next', 'The next one'), h('div', 'under'), h('div', 'deeds'), put(h('div', 'talk'), h('h4', 'tk'), put(h('div', 'write'), box, put(h('div', 'wr'), h('span', 'cnt'), btn('Post it', say, 'plate send'))), h('p', 'whynot'), list), put(h('button', 'icon out', '', { click: () => close('') }), icon('x'))); $('.out', p).title = 'Back to the wall';
  p.classList.add('on'); p.classList.remove('whole'); count(); q('.pick').classList.remove('on'); const i = V.one.item, m = h('img'), b = new Image(); m.alt = ''; m.draggable = false; frame.append(m);
  const breath = () => { const x = air.getContext('2d'); try { x.filter = 'blur(2px)'; x.drawImage(m, -3, -3, 54, 36); } catch { } }; m.addEventListener('load', breath, { once: true }); m.src = i.small || i.picture; b.src = i.picture; b.decode().then(() => { if (m.isConnected) m.src = i.picture; }, () => { if (m.isConnected && !m.naturalWidth) { frame.classList.add('no'); frame.replaceChildren(icon('car'), h('span', '', 'The picture is not to be had right now.')); } });
}
function whole(on = !q('.one').classList.contains('whole')) { if (V.one) q('.one').classList.toggle('whole', on); legend(); }
function step(d) { const l = now(); if (!l || !V.one) return; const n = l.items.findIndex(i => i.id === V.one.item.id) + d; if (n < 0 || n >= l.items.length) return; if (l.next !== null && n > l.items.length - 6) load(true); const w = q('.one').classList.contains('whole'); open(l.items[n].id); whole(w); }
/* what stands under the picture */
function one() {
  const i = V.one.item, l = now(), n = l ? l.items.findIndex(x => x.id === i.id) : -1, car = h('button', 'lk', i.carTitle, { click: () => only(i.type) }); car.title = 'Show only this car'; car.dataset.f = '';
  q('.under').replaceChildren(put(h('div', 'what'), h('h2', '', i.title), put(h('p'), car, h('span', '', ' \u00b7 painted by '), h('b', '', i.mine ? 'you' : i.by), h('span', '', ' \u00b7 ' + when(i.when)))),
    put(h('div', 'sum'), put(h('div', 'sc'), h('b', '', i.votes ? i.stars.toFixed(1) : '\u2013'), put(h('span'), stars(i.stars, 'mid'), h('small', '', i.votes ? many(i.votes, 'vote', 'votes') : 'no votes yet'))), put(h('div', 'sc'), h('b', '', short(i.downloads)), put(h('span'), icon('down'), h('small', '', i.downloads === 1 ? 'download' : 'downloads')))));
  q('.step.prev').classList.toggle('hidden', n <= 0); q('.step.next').classList.toggle('hidden', n < 0 || n >= l.items.length - 1); deed(); q('.tk').textContent = i.comments ? many(i.comments, 'comment', 'comments') : 'Comments';
}
function deed() {
  const { item: i, on } = V.one, B = V.busyOf && V.busyOf.id === i.id ? V.busyOf : null, d = q('.deeds'), at = V.f && d.contains(V.f) ? V.f.dataset.k : '', name = (n, k) => { n.dataset.k = k; return n; }; let main;
  if (i.mine) main = put(h('div', 'mine'), name(flip('Others can put it on their car', i.canWear, v => change('allow', { on: v }, i)), 'allow'), name(btn('Take it down', () => ask('Take it down?', `${i.title} leaves the Showcase for good, with its stars and comments. Your own paint job stays in the Paint Shop.`, [['Keep it'], ['Take it down', drop]]), 'ghost', 'bin'), 'drop'));
  else {
    if (!i.canWear && !i.worn) main = put(h('div', 'only'), icon('lock'), put(h('span'), h('b', '', 'Look only'), h('small', '', 'Its creator keeps this one off other cars.')));
    else { main = name(btn('', wear, 'plate wear' + (B ? ' busy' : on ? ' done' : '')), 'wear'); if (on && !B) main.append(icon('check')); main.append(h('span', '', B ? B.done < 100 ? `Fetching it ${B.done | 0}%` : 'Putting it on' : on ? 'On your car' : i.worn ? 'Put it on again' : 'Put it on my car')); if (B) main.style.setProperty('--done', B.done + '%'); }
    const vote = h('div', 'vote' + (V.st.write ? '' : ' off')), row = h('span', 'five'), say = h('small', '', i.myStars ? 'Your vote' : 'Your vote?'), light = n => [...row.children].forEach((s, k) => s.classList.toggle('lit', k < n));
    for (let s = 1; s <= 5; s++) { const b = name(h('button', 'st', '', { click: () => rate(s), mouseenter: () => light(s) }), 'st' + s); b.dataset.f = ''; b.title = ['Not for me', 'Fair', 'Good', 'Great', 'Killer'][s - 1]; b.setAttribute('aria-label', many(s, 'star', 'stars')); row.append(b); } row.addEventListener('mouseleave', () => light(i.myStars)); row.light = light; light(i.myStars); put(vote, say, row);
    const r = name(btn(i.reported ? 'Reported' : 'Report', () => report(), 'ghost low' + (i.reported ? ' off' : ''), 'flag'), 'report'); main = [main, vote, r];
  }
  d.replaceChildren(...[].concat(main)); if (at) V.f = [...$$('[data-k]', d)].find(x => x.dataset.k === at) || null; keepFocus();
}
const flip = (text, on, f) => { const b = h('button', 'flip' + (on ? ' on' : ''), '', { click: () => f(!on) }); b.dataset.f = ''; b.setAttribute('role', 'switch'); b.setAttribute('aria-checked', on); return put(b, h('i'), h('span', '', text)); };
/* one of the small commands that give the item back */
async function change(cmd, a, i = V.one.item) { try { const r = await call(cmd, { id: i.id, ...a }); if (r && r.item) follow(r.item); return r || true; } catch (e) { toast(e.message, true); if (V.one) deed(); return null; } }
async function rate(s) { const i = V.one.item; if (!allowed()) return; if (i.myStars === s) return; const was = i.myStars; follow({ ...i, myStars: s }); const r = await change('rate', { stars: s }, i); if (!r) follow({ ...i, myStars: was }); else toast(`${many(s, 'star', 'stars')} for ${i.title}`); }
async function drop() { const i = V.one.item; if (!await change('delete', {}, i)) return; gone(i.id); close(''); wall(); toast(`${i.title} is out of the Showcase.`); }
async function report(c) {
  const i = V.one.item; if (!allowed() || (c || i).reported) return;
  ask(c ? 'Report this comment?' : 'Report this paint job?', c ? 'We look at it and take it away when it does not belong here.' : 'Hate, nudity, work taken from somebody else: we look at it and take it down when it does not belong here.', [['Back'], ['Report it', async () => {
    try { await call('report', c ? { id: i.id, comment: c.id } : { id: i.id }); (c || i).reported = true; toast('Thank you. We look at it.'); if (V.one && V.one.item.id === i.id) c ? talk() : follow({ ...V.one.item, reported: true }); } catch (e) { toast(e.message, true); } }]]);
}
async function wear() {
  const i = V.one.item, o = V.one; if (V.busyOf) { toast('One at a time. The last one is not done yet.'); return; } if (o.on) { toast(`It is on your ${i.carTitle}.`); return; } if (V.st.open !== 'open' && !i.worn) { allowed(); return; }
  V.busyOf = { id: i.id, done: 0 }; deed();
  try { const r = await call('wear', { id: i.id, pads: [0] }); o.on = true; follow(r.item); toast(`${i.title} is on your ${i.carTitle}. ` + (S.running ? 'The game shows it now.' : 'Start a match and drive it.')); }
  catch (e) { toast(e.message, true); } finally { V.busyOf = null; if (V.one) deed(); }
}

/* ---- comments ---- */
function count() { const b = q('.write textarea'), n = q('.write .cnt'); if (!b) return; n.textContent = b.value.length ? `${b.value.length} of ${lim('comment')}` : ''; q('.send').classList.toggle('dim', !b.value.trim()); }
function talk(keep) {
  const o = V.one, list = q('.talks'), top = keep ? list.scrollTop : 0, w = V.st.write && V.st.open === 'open', at = V.f && V.f.dataset.c; q('.write').classList.toggle('hidden', !w); const no = q('.whynot'); no.classList.toggle('hidden', w); no.textContent = w ? '' : V.st.open === 'open' ? V.st.why || '' : 'The Showcase is closed right now.';
  if (!o.comments) list.replaceChildren(h('p', 'none', o.said || 'One moment\u2026')); else if (!o.comments.length) list.replaceChildren(h('p', 'none', w ? 'Nobody has said anything yet. You could be the first.' : 'Nobody has said anything yet.'));
  else { list.replaceChildren(...o.comments.map(said)); if (o.next !== null) list.append(h('p', 'none', 'One moment\u2026')); } list.scrollTop = top; if (at) V.f = [...$$('[data-c]', list)].find(x => x.dataset.c === at) || null; keepFocus(); legend();
}
function said(c) {
  const i = V.one.item, n = h('div', 'cm'), top = put(h('div', 'cb'), h('b', '', c.mine ? 'You' : c.by), c.by === i.by ? h('span', 'cr', 'creator') : null, h('small', '', when(c.when))), t = (text, f) => { const b = h('button', 'lk', text, { click: e => { e.stopPropagation(); f(); } }); return b; };
  n.dataset.f = ''; n.dataset.c = c.id; n.deed = c.canDelete ? () => unsay(c) : () => report(c); put(top, put(h('span', 'cd'), c.canDelete ? t('Delete', () => unsay(c)) : null, c.mine ? null : c.reported ? h('small', '', 'Reported') : t('Report', () => report(c)))); return put(n, top, h('p', '', c.text));
}
function took(r) { const o = V.one; if (!o || !r) return; o.comments = r.comments; o.next = r.next ?? null; follow(r.item); talk(); }
async function say() { const o = V.one, b = q('.write textarea'), text = b.value.replace(/\s+/g, ' ').trim(); if (!text || o.busy || !allowed()) return; o.busy = true; q('.send').classList.add('busy'); const r = await change('comment', { text }); o.busy = false; if (V.one !== o) return; q('.send').classList.remove('busy'); if (r) { o.draft = b.value = ''; count(); took(r); } }
function unsay(c) { const i = V.one.item; ask('Delete this comment?', c.mine ? 'Your comment is gone then.' : `The comment of ${c.by} is gone then.`, [['Keep it'], ['Delete it', async () => { const r = await change('uncomment', { comment: c.id }, i); if (r && V.one && V.one.item.id === i.id) took(r); }]]); }
async function older() { const o = V.one; if (!o || o.next === null || o.busy) return; o.busy = true; try { const r = await call('comments', { id: o.item.id, from: o.next }); if (V.one !== o) return; const k = new Set(o.comments.map(c => c.id)); o.comments.push(...r.comments.filter(c => !k.has(c.id))); o.next = r.next ?? null; } catch (e) { o.next = null; toast(e.message, true); } finally { o.busy = false; } if (V.one === o) talk(true); }

/* ================================================================ which car, which design ================================================================ */
function pick(head, text, body, ...b) { const p = q('.pick'); V.layer = 'pick'; nobody(); p.replaceChildren(put(h('div', 'pk' + (body.childElementCount ? '' : ' slim')), h('h3', '', head), text ? h('p', '', text) : null, body, put(h('div', 'btns'), ...b, btn('Back', () => close(V.one ? 'one' : ''))))); p.classList.add('on'); keepFocus(true); legend(); }
async function cars() { try { V.cars = V.cars || await Bridge.call('paint.cars'); } catch (e) { toast(e.message, true); return; } const tile = (type, title) => { const b = h('button', 'ct' + (type === V.type ? ' on' : ''), title, { click: () => only(type) }); b.dataset.f = ''; return b; };
  pick('Which car?', '', put(h('div', 'cts'), tile(0, 'Every car'), ...[...V.cars].sort((a, b) => a.title.localeCompare(b.title)).map(c => tile(c.type, c.title)))); V.f = q('.ct.on'); keepFocus(true); }
/* SHARE: his own paint jobs; the picture and the title are made in the paint shop */
async function share() {
  if (!allowed()) return; let L; try { const [a, c] = await Promise.all([Bridge.call('paint.list'), V.cars || Bridge.call('paint.cars')]); V.cars = c; L = a.designs.filter(d => !d.from); } catch (e) { toast(e.message, true); return; }
  if (!L.length) { pick('Paint one first', 'You have no paint job of your own yet. Make one in the Paint Shop, then come back and share it.', h('div'), btn('Open the paint shop', () => { close(''); go('paint'); }, 'plate')); return; }
  const tile = d => { const b = h('button', 'dt', '', { click: () => toShop(d) }), p = h('span', 'pic'); b.dataset.f = ''; p.style.backgroundImage = `url("${DISC_BASE}designs/${encodeURIComponent(d.id)}.jpg?${Date.parse(d.changed) || 0}")`; return put(b, p, h('b', '', d.name), h('small', '', carName(d.type) + ' \u00b7 ' + when(d.changed))); };
  pick('Which one do you want to share?', V.st.today === 0 ? 'You have shared all you can for today. Tomorrow there is room again.' : '', put(h('div', 'dts'), ...L.map(tile)));
}
/* go() only writes the address; the page itself changes a moment later (hashchange). -> true: it is there; false: he has gone somewhere else meanwhile, or it never came (then with a word) */
async function arrive(r, name) {
  if (S.route !== r) go(r);
  for (const t = performance.now(); S.route !== r; await new Promise(g => setTimeout(g, 20))) {
    if (location.hash !== '#' + r) return false;
    if (performance.now() - t > 5000) { toast(`${name} did not open. Please try it once more.`, true); return false; }
  }
  return true;
}
async function toShop(d) {
  close('');
  try {
    if (!await arrive('paint', 'The Paint Shop')) return;
    for (let i = 0; i < 200 && !window.PaintShop && S.route === 'paint'; i++) await new Promise(r => setTimeout(r, 50));
    if (S.route !== 'paint') return; if (!window.PaintShop) { toast('The Paint Shop did not open. Please try it once more.', true); return; }
    const g = await PaintShop.enter(); if (S.route !== 'paint') return;
    await g.tool(''); if (!(g.P && g.P.H && g.P.H.doc.id === d.id)) await g.open(d.id); if (S.route === 'paint') await g.tool('post');
  } catch (e) { toast(e.message, true); }
}

/* ================================================================ mouse, keys, controller ================================================================ */
function nobody() { if (V.f) V.f.classList.remove('focus'); V.f = null; }
const layer = () => V.layer === 'pick' ? q('.pick') : V.layer === 'one' ? q('.one') : root();
const inWall = e => V.layer !== '' || !e.closest('.one, .pick');
const spots = () => $$('[data-f]', layer()).filter(e => inWall(e) && e.offsetParent !== null && !e.classList.contains('off'));
function focus(e, jump) { V.auto = false; if (V.f && V.f !== e) V.f.classList.remove('focus'); V.f = e || null; if (!e) return; e.classList.add('focus'); if (jump) e.scrollIntoView({ block: 'nearest', inline: 'nearest' }); const row = q('.five'); if (row && row.light) row.light(row.contains(e) && document.body.classList.contains('kb') ? [...row.children].indexOf(e) + 1 : V.one.item.myStars); }
const START = { '': '.pj', one: '.wear, .flip, .st, .shot-l', pick: '.ct.on, .dt, .ct, .btn' };
function keepFocus(jump) { if (!root()) return; const L = spots(); if (V.f && V.f.isConnected && L.includes(V.f)) { const a = V.auto; focus(V.f, jump); V.auto = a; return; } focus(L.find(e => e.matches(START[V.layer])) || L.find(e => e.matches('.say .plate')) || L.find(e => e.matches('.btn.plate')) || L[0], jump); V.auto = true; }      // (auto: he has not chosen it himself)
/* the nearest one in that direction: what stands in line counts more than what is near */
function move(d) {
  const L = spots(), a = V.f && L.includes(V.f) ? V.f.getBoundingClientRect() : null; if (!a) { keepFocus(true); return; } let best = null, least = Infinity; const across = d === 'left' || d === 'right', sign = d === 'right' || d === 'down' ? 1 : -1;
  for (const e of L) { if (e === V.f) continue; const b = e.getBoundingClientRect(), [as, ae, bs, be, ac, bc, x0, x1, y0, y1] = across ? [a.left, a.right, b.left, b.right, (a.top + a.bottom) / 2, (b.top + b.bottom) / 2, a.top, a.bottom, b.top, b.bottom] : [a.top, a.bottom, b.top, b.bottom, (a.left + a.right) / 2, (b.left + b.right) / 2, a.left, a.right, b.left, b.right];
    const gap = sign > 0 ? bs - ae : as - be; if (gap < -8 && !(sign > 0 ? bs > as + 8 && be > ae + 8 : be < ae - 8 && bs < as - 8)) continue; const over = Math.min(x1, y1) - Math.max(x0, y0), off = over > 4 ? 0 : -over + 60, s = Math.max(0, gap) + off * 2.5 + Math.abs(ac - bc) * .12; if (s < least) { least = s; best = e; } }
  if (best) focus(best, true); else if (V.layer === '' && d === 'up') q('.wall').scrollTop = 0;
}
function input(a) {
  const t = document.activeElement; if (t && t.tagName === 'TEXTAREA') { t.blur(); if (a === 'back' || a === 'ok') return true; }
  if (V.layer === 'one' && q('.one').classList.contains('whole')) { if (a === 'left' || a === 'prevcat') step(-1); else if (a === 'right' || a === 'nextcat') step(1); else if (a === 'ok' || a === 'back') whole(false); return true; }
  if (['up', 'down', 'left', 'right'].includes(a)) { move(a); return true; } if (a === 'tab') { const L = spots(); focus(L[(L.indexOf(V.f) + 1) % L.length], true); return true; }
  if (a === 'ok') { const f = V.f; if (!f || !f.isConnected) { keepFocus(true); return true; } if (f.tagName === 'TEXTAREA') f.focus(); else if (f.deed) f.deed(); else f.click(); return true; }
  if (a === 'back') { if (!V.layer) return false; close(V.layer === 'pick' && V.one ? 'one' : ''); return true; }
  if (V.layer === 'one') { if (a === 'prevcat') step(-1); else if (a === 'nextcat') step(1); else if (a === 'x' && !q('.write').classList.contains('hidden')) { focus(q('.write textarea')); q('.write textarea').focus(); } return true; }
  if (V.layer === '') { if (a === 'prevcat' || a === 'nextcat') { const n = TABS.findIndex(t => t[0] === V.sort); sort(TABS[(n + (a === 'nextcat' ? 1 : 3)) % 4][0]); } else if (a === 'x') cars(); else if (a === 'y') share(); } return true;
}
function legendItems() {
  if (V.layer === 'pick') return [['a', 'Take it', 'ok'], ['b', 'Back', 'back']]; if (V.layer === 'one') { if (q('.one').classList.contains('whole')) return [['rt', 'Next one', 'nextcat'], ['b', 'Back', 'back']]; if (q('.write').classList.contains('in')) return [['a', 'Post it', 'ok'], ['b', 'Leave it', 'back']]; return [['a', 'Select', 'ok'], ['rt', 'Next one', 'nextcat'], !q('.write').classList.contains('hidden') && ['x', 'Comment', 'x'], ['b', 'Back to the wall', 'back']].filter(Boolean); }
  const l = now(), st = V.st; return [st.open === 'open' && l && l.items.length && ['a', 'Open', 'ok'], st.open !== 'closed' && ['rt', 'Next list', 'nextcat'], st.open !== 'closed' && ['x', 'Car', 'x'], st.open === 'open' && st.write && ['y', 'Share', 'y'], ['b', 'Back', 'back']].filter(Boolean);
}
const legend = () => { if (S.route === 'showcase') renderLegend(); };

/* ================================================================ the page ================================================================ */
function take(st) { const was = V.st; V.st = { ...st, limits: { ...LIMITS, ...(st.limits || {}) } }; for (const f of V.subs) { try { f(V.st); } catch (e) { console.error(e); } } if (!q('.wall')) return;
  if (st.open === 'open' && was.open !== 'open') { V.said = ''; if (V.here) load(); } if (V.one) { talk(true); deed(); } if (was.open !== st.open || was.write !== st.write || was.why !== st.why || was.note !== st.note) wall(); else foot(); }
async function enter() { V.here = true; if (!V.cars) Bridge.call('paint.cars').then(c => { V.cars = c; tabs(); }, () => 0); try { take(await call('open')); } catch (e) { console.warn('show.open', e.message); take({ open: 'closed', write: false, why: null, name: null }); } if (V.here && V.st.open === 'open') { const l = now(); if (!l || performance.now() - l.at > FRESH) load(); } }
function leave() { V.here = false; if (V.layer) { V.back = ''; if (V.one) { V.layer = 'one'; q('.pick').classList.remove('on'); } close(''); } Bridge.fire('show.leave'); }
Bridge.on('show', m => m.state && take(m.state));
Bridge.on('showBusy', m => { for (const f of V.subs) if (f.busy) f.busy(m); if (m.what === 'wear' && V.busyOf && (!m.id || m.id === V.busyOf.id)) { V.busyOf.done = clamp(m.done | 0, 0, 100); if (V.one) deed(); } });

addPage('showcase', {
  html: `<div class="page-title">Showcase</div><button class="btn plate share" data-f><span>Share a paint job</span></button>
    <div class="mtabs">${TABS.map(([k, t]) => `<button data-tab="${k}">${t}</button>`).join('')}<span class="filt"><button class="every hidden">Every car</button><button class="which"></button></span></div>
    <div class="wall"></div><div class="foot"></div><div class="one"></div><div class="pick"></div>`,
  enter() { if (!V.bound) { V.bound = true; bind(); wall(); } enter(); }, leave,
  draw() { if (V.bound) { keepFocus(); foot(); } }, input, legend: legendItems,
});
function bind() {
  for (const t of $$('.mtabs [data-tab]', root())) t.addEventListener('click', () => sort(t.dataset.tab)); q('.which').addEventListener('click', cars); q('.every').addEventListener('click', () => only(0)); q('.share').addEventListener('click', share);
  root().addEventListener('mousemove', e => { if (document.body.classList.contains('kb')) return; const f = e.target.closest('[data-f]'); if (f && f !== V.f) { if (V.f) V.f.classList.remove('focus'); V.f = f; f.classList.add('focus'); } });      // (the arrows go on from where the mouse was)
  q('.pick').addEventListener('click', e => { if (e.target === e.currentTarget) close(V.one ? 'one' : ''); });
}
/* the paint shop has hung one up: it is shown at once */
function hung(item) { V.kept.clear(); V.sort = 'new'; V.type = 0; arrive('showcase', 'The Showcase').then(ok => { if (!ok) return; load(); open(item.id, item); toast(`${item.title} hangs in the Showcase.`); }); }
window.Showcase = { get state() { return V.st; }, on(f) { V.subs.add(f); return () => V.subs.delete(f); }, enter: async () => { try { take(await call('open')); } catch { take({ open: 'closed', write: false, why: null, name: null }); } return V.st; }, open: hung, rest: () => setTimeout(() => { if (S.route !== 'showcase' && location.hash !== '#showcase') Bridge.fire('show.leave'); }, 1000), refresh: () => V.kept.clear() };
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The page MODS: what others have made for the game on GameBanana, one press and it is loaded, looked at, put in place and on (GET MODS), and what is here (YOUR MODS). The game's own page MODS has the
   same two lists in the same order and says the same things. Everything real is done by the launcher (Services/ModShop.cs, the commands shop.* in ModsMessages.cs); this page asks no server itself,
   and pictures come from the launcher too (https://disc.calypso/gb/<number>). Names and texts are strangers': always through esc().
   A mod that brings its own program is another thing (Services/ModHouse.cs, ModProgram.cs): one question before it is loaded, then it is played by itself with PLAY, never on or off. */
'use strict';
{
const MB = 1048576, OFFLINE = 'Mods are for playing offline. While one is on, online play is off.';
const M = { now: null, tab: 'get', at: { get: 0, mine: 0 }, asked: false, opened: 0, lastWords: '', shown: '', scroll: { get: 0, mine: 0 }, busy: false, steps: {} };
const size = b => b < MB ? `${Math.max(1, Math.ceil(b / 1024))} KB` : b < 10 * MB ? `${(b / MB).toFixed(1)} MB` : b < 1000 * MB ? `${Math.round(b / MB)} MB` : `${(b / MB / 1024).toFixed(1)} GB`;
/* why it cannot be done: short in the list, whole beside it (the game's words, tm_mods_page.cpp) */
const WHY = {
  program: ['Has a program in it', 'Has a program in it. Can not be installed here.'], start: ['Not known how', 'Calypso does not know how this starts.'], scan: ['Scan not clean', 'GameBanana\u2019s virus scan is not clean. Can not be installed.'],
  windows: ['Windows only', 'Windows only.'], player: ['Not in this Calypso', 'Only in a Calypso that was installed.'], blocked: ['Not to be had', 'Can not be installed here.'], setup: ['Set up first', 'Set up the game first.'], ask: ['Not asked', 'Press Install once more.'],
  newer: ['A newer one', 'There is a newer one by now. Look at it and press Install again.'], changed: ['Damaged', 'Files it needs are damaged. Remove it and get it again.'],
  make: ['Not built', 'Its game could not be built. Try again. The report is logs/older_game.txt.'], memory: ['Not enough memory', 'This PC has not enough free memory to build its game. Close other programs and try again.'],
  other: ['An older Calypso', 'Its files say that it needs an older Calypso. Look at it and press Install again.'],
  links: ['Wrong drive', 'This drive can not do that. It needs NTFS.'], long: ['Too long a name', 'The folder of Calypso has too long a name for it.'], taken: ['Taken by Windows', 'Windows took a file of this mod away. It is not installed.'],
  old: ['Too old', 'It is made for an older Calypso that this PC can not make any more.'], nocalypso: ['No answer', 'The older Calypso it needs could not be loaded. Try again.'],
  ps3: ['Made for the PS3', 'Made for the PS3, not for Calypso.'], checking: ['Not checked yet', 'GameBanana is still checking it. Try again later.'],
  big: ['Too big', 'Too big for a mod.'], damaged: ['Damaged', 'The download was damaged. Try again.'], locked: ['Locked', 'It is locked with a password. Can not be installed here.'],
  packed: ['Not a zip file', 'It is packed in a way Calypso can not open.'], empty: ['Nothing for Calypso', 'There is nothing in it that Calypso knows.'], evil: ['Not allowed', 'A file in it has a name that is not allowed. Can not be installed here.'],
  noanswer: ['No answer', 'GameBanana does not answer. Your mods work as before.'], gone: ['Gone', 'It is not on GameBanana any more.'], write: ['Could not be written', 'It could not be written into the mods folder. Try again.'],
};
const why = (w, need, brief) => w === 'room' ? (brief ? 'Not enough room' : need > 0 ? `Not enough room: ${size(need)} needed.` : 'Not enough room on this drive.') : (WHY[w] || ['Not known here', 'Calypso does not know where this belongs.'])[brief ? 0 : 1];
const changes = m => [m.files && (m.files === 1 ? '1 game file' : `${num(m.files)} game files`), m.textures && (m.textures === 1 ? '1 texture' : `${num(m.textures)} textures`), m.balance && 'the game\u2019s numbers'].filter(Boolean).join(', ');

const now = () => M.now || { kind: 'newest', words: '', list: [], mine: [], jobs: [], problems: [], back: 0, say: '', busy: true };
const job = n => now().jobs.find(j => j.n === n), works = j => !!j && !['done', 'failed'].includes(j.step), failed = j => !!j && j.step === 'failed';
const mineOf = n => now().mine.find(m => m.n === n);
/* one that is here and is played by itself: {kind, version, own, buttons, bad, how, first, needs}. A tool (kind tool) is on or off like all others, with a button more */
const houseOf = x => { const h = x && (x.own || (x.mod && x.mod.have ? mineOf(x.n) : null) || {}).house; return h && h.kind !== 'tool' ? h : null; };
/* it can not be installed here. (Set up first is another thing: that he can do) */
const dead = x => !!x.mod && x.mod.can === 2 && !x.mod.have && x.mod.why !== 'setup';
const live = n => { const r = now().run; return r && r.n === n ? r : null; };

/* ---- what there is to choose: {id, mod, own} or a line of ours {id, deed} ---- */
function items(tab = M.tab) {
  const v = now();
  if (tab === 'get') { const l = v.list.map(m => ({ id: 'm' + m.n, n: m.n, mod: m })); return [...l.filter(m => !dead(m)), ...l.filter(dead)]; }
  return [...(v.mine.some(m => m.on) ? [{ id: 'off' }] : v.back ? [{ id: 'back' }] : []), ...v.mine.map(m => ({ id: 'm' + m.n, n: m.n, own: m })), { id: 'folder' }, { id: 'look' }];
}
function chosen() { const l = items(), i = l.findIndex(x => x.id === M.at[M.tab]); return l[i < 0 ? (M.tab === 'mine' && l[0] && !l[0].own && l[1] && l[1].own ? 1 : 0) : i]; }

/* ---- what a press does ---- */
async function shop(cmd, args) {
  try { const r = await Bridge.call('shop.' + cmd, args); if (r) take(r); return true; } catch (e) { toast(e.message, true); return false; }
}
function take(v) { M.now = v; Mods.follow(v); guest(v.run); ended(v); draw(); tell(); }
function show(kind, words, anew) { M.at.get = 0; M.scroll.get = 0; M.now = { ...now(), kind, words: words || '', list: [], say: '', busy: true, more: false }; draw(); shop('state', { kind, words: words || '', anew: !!anew }); }
/* the main one: what the big button says */
function verb(x) {
  if (!x) return '';
  if (x.id === 'off') return 'All off'; if (x.id === 'back') return 'Turn on'; if (x.id === 'folder') return 'Open'; if (x.id === 'look') return Mods.looking ? 'Looking\u2026' : 'Look again';
  const j = job(x.n), m = x.mod || x.own, on = x.own ? m.on : m.have === 2, no = dead(x);
  const h = houseOf(x), r = live(x.n); if (r) return r.step === 'copy' ? 'Stop' : r.step === 'run' ? 'End it' : '';
  if (works(j)) return 'Stop'; if (failed(j) && !no) return 'Try again'; if (h) return h.bad ? 'Remove' : h.first || 'Play';
  return x.own || m.have ? (on ? 'Turn off' : 'Turn on') : m.can === 1 ? 'Install' : m.can !== 2 ? '' : m.why === 'setup' ? 'Open Setup' : 'Open its page';
}
async function press(x) {
  if (!x || M.busy) return;
  if (x.id === 'folder') { openFolder('mods'); return; } if (x.id === 'look') { draw(); await Mods.load(true); shop('state'); return; }
  M.busy = true;
  try {
    if (x.id === 'off') { M.at.mine = 'back'; if (await shop('alloff')) toast(S.running ? 'All mods are off, from the next start of the game.' : 'All mods are off. You can play online.'); return; }
    if (x.id === 'back') { M.at.mine = 'off'; if (await shop('backon')) next(); return; }
    const j = job(x.n), m = x.mod || x.own, no = dead(x), on = x.own ? m.on : m.have === 2;
    const h = houseOf(x), r = live(x.n);
    if (r) { if (r.step === 'copy') await shop('end'); else if (r.step === 'run') ask(`End ${r.name}?`, 'What it has not saved is lost.', [['Back'], ['End it', () => shop('end')]]); }
    else if (works(j)) await shop('stop', { n: x.n });
    else if (failed(j) && !no) { if (x.mod) get(x.mod); else update(x.own); }
    else if (h) { if (h.bad) remove(mineOf(x.n)); else await start(x.n, h.first); }
    else if (x.own || m.have) { if (await shop('set', { n: x.n, on: !on }) && !on) next(); }
    else if (m.can === 1) get(m);
    else if (m.can === 2) { if (m.why === 'setup') go('setup'); else page(x.n); }
  } finally { M.busy = false; draw(); }
}
const next = () => { if (S.running) toast(NEXT_START); };
const page = n => shop('page', { n });
/* PLAY, or another of its buttons */
const start = (n, what) => shop('play', { n, what: what || 'play' });
/* the one question before a mod with a program: what it is, who made it, what was looked at and what not. BACK stands first */
const SAVES = ['', 'It has its own save.', 'It has its own save. That starts as a copy of yours, and what you earn there stays there.'];
function trust(m, deed, act) {
  const g = m.prog || {}, more = [g.version && (g.load > 0 ? `Made for Calypso ${g.version}. It gets that one beside yours: ${size(g.load)}.` : `Made for Calypso ${g.version}. It plays with that one.`), g.make && 'Its game is built on this PC first, once: 10 to 40 minutes, without your disc.', SAVES[g.own | 0], m.flashing && 'The author warns: flashing lights.'].filter(Boolean).join(' ');
  ask(`${m.name} brings its own program`, `${m.author ? `Made by ${m.author}. ` : ''}GameBanana\u2019s virus scan: clean. Calypso has not checked it.\nA program can do anything on this PC that you can. Install it only if you trust the maker.${more ? '\n' + more : ''}`, [['Back'], [act || 'Install', deed]]);
}
/* an older copy of it lies in Calypso's own folder, put in by hand as its maker says: his files, so he is asked */
function byHand(m, then) {
  const l = (m.prog && m.prog.hand) || []; if (!l.length) { then(); return; }
  ask('An older one is here', `${l.join(' and ')}: put into Calypso by hand. ${l.length > 1 ? 'They work' : 'It works'} on your own game as long as ${l.length > 1 ? 'they are' : 'it is'} there. Take ${l.length > 1 ? 'them' : 'it'} away? Nothing is lost: ${l.length > 1 ? 'they go' : 'it goes'} into mods/_by_hand.`,
    [['Back'], ['Take away', async () => { if (await shop('away', { n: m.n })) then(); }], ['Leave there', then]]);
}
function update(m) { if (m.house) trust({ ...m, prog: m.prog || { own: m.house.own } }, () => shop('update', { n: m.n, file: m.newer | 0, sure: true }), 'Update'); else shop('update', { n: m.n }); }
function get(m, way) {
  if (m.flashing && !m.prog && !(way && way.sure)) { ask('Flashing lights', `The author of ${m.name} warns: flashing lights.`, [['Back'], ['Install', () => get(m, { ...way, sure: true })]]); return; }
  if (m.ways && m.ways.length > 1 && !(way && way.file)) {
    ask('Which one?', `${m.name} has more than one.`, [...m.ways.map(w => [[w.name, w.version, size(w.size)].filter(Boolean).join(' \u00b7 ') + (w.text ? ' \u00b7 ' + w.text : ''), () => get(m, { ...way, file: w.file, no: w.no })]), ['Back']], true); return; }
  const g = m.prog, f = way && way.file ? way : g || {}, load = () => shop('get', { n: m.n, file: f.file || 0, no: f.no || 0, sure: !!g }); if (g) byHand(m, () => trust(m, load)); else load();      // (yes counts for the file he was asked about)
}
function remove(m) { if (m && m.ours) ask(`Remove ${m.name}?`, m.house && m.house.kind !== 'tool' ? `All of it goes, its own save too. The save of your own game stays. You can get it again from GameBanana.` : 'You can get it again from GameBanana.', [['Back'], ['Remove', () => shop('remove', { n: m.n })]]); }      // (a folder he put there himself stays his)

/* ---- the page ---- */
const left = s => s < 60 ? `about ${Math.max(1, Math.ceil(s))} s left` : `about ${Math.ceil(s / 60)} min left`;
const label = (on, off) => on ? '<b class="on">On</b>' : `<span class="mut">${off}</span>`;
function right(x) {
  const m = x.mod || x.own, j = job(x.n), r = live(x.n); if (r) return `<b class="on">${r.step === 'copy' ? 'Starting' : r.step === 'look' ? 'Has ended' : 'Runs'}</b>`;
  if (works(j)) {
    const v = j.total > 0 ? clamp(j.done / j.total, 0, 1) : 0, w = j.step === 'wait' ? 'Waits its turn' : j.step === 'load' ? `Loading ${Math.floor(v * 100)}%` : j.step === 'again' ? `No answer, trying again ${Math.floor(v * 100)}%` : j.step === 'check' ? 'Checking' : j.step === 'calypso' ? `Its Calypso ${Math.floor(v * 100)}%` : j.step === 'cars' ? 'Making its cars' : j.step === 'code' ? `Building its game ${Math.floor(v * 100)}%` : j.step === 'house' ? 'Putting in place' : 'Unpacking';
    return `<span class="jb">${w}</span>${j.step === 'wait' ? '' : `<span class="pbar"><i style="width:${(j.step === 'check' || j.step === 'cars' ? 1 : v) * 100}%"></i></span>`}`; }
  if (failed(j)) return `<span class="warn">${why(j.why, j.need, true)}</span>`;
  if (x.own) return (m.gone ? '<span class="mut">Gone from GameBanana</span>' : m.update ? '<span class="warn">Update</span>' : '') + (houseOf(x) ? '<span class="mut">Plays by itself</span>' : label(m.on, 'Off'));
  if (houseOf(x)) return '<b class="on">Installed</b>'; if (m.have) return label(m.have === 2, 'Installed, off'); if (m.can === 2) return `<span class="mut">${why(m.why, 0, true)}</span>`; if (!m.can) return '<span class="mut">\u2026</span>';
  return `${m.prog ? '<span class="mut">Own program</span>' : ''}${m.likes ? `<span class="mut">${num(m.likes)} ${m.likes === 1 ? 'like' : 'likes'}</span>` : ''}<span class="mut">${size(m.size)}</span>`;
}
const thumb = (m, big) => m.picture ? `<span class="${big ? 'big' : 'th'}" style="background-image:url('${DISC_BASE}gb/${m.n | 0}')"></span>` : `<span class="${big ? 'big' : 'th'} nopic"><b>${esc((String(m.name).match(/[\p{L}\p{N}]/u) || ['?'])[0].toUpperCase())}</b></span>`;
const LINES = { off: 'All off, play online', back: () => now().back === 1 ? 'Turn it on again' : 'Turn them on again', folder: 'Mods folder', look: 'Look in it again' };
function row(x, sel) {
  const cls = `row${x.id === sel ? ' sel' : ''}`;
  if (!x.n) { const t = LINES[x.id]; return `<div class="${cls} line" data-id="${x.id}"><span class="l">${typeof t === 'function' ? t() : t}</span></div>`; }
  const m = x.mod || x.own, no = dead(x);
  return `<div class="${cls} mod${no ? ' no' : ''}" data-id="${x.id}">${thumb(m)}<span class="l"><b>${esc(m.name)}</b><small>${m.author ? 'by ' + esc(m.author) : '&nbsp;'}</small></span><span class="v">${right(x)}</span></div>`;
}
const middle = (h, p) => `<div class="mid"><h4>${h}</h4><p>${p}</p></div>`;
function list() {
  const v = now(), l = items(), sel = (chosen() || {}).id;
  if (M.tab === 'mine') {
    const mods = l.filter(x => !['folder', 'look'].includes(x.id)), own = l.filter(x => ['folder', 'look'].includes(x.id));
    return (v.mine.length ? mods.map(x => row(x, sel)).join('') : `<div class="none">No mods yet. Choose one under Get mods, or put a mod\u2019s folder, or its .zip, into the mods folder.</div>`)
      + '<div class="row head">Folder</div>' + own.map(x => row(x, sel)).join('') + v.problems.map(p => `<div class="none warn">${esc(p)}</div>`).join('');
  }
  if (!l.length) {
    if (v.busy) return middle('Looking at GameBanana\u2026', 'There you find what others have made for this game.');
    if (v.say === 'noanswer') return middle('GameBanana does not answer', 'Is this PC online? Your mods work as before.') + '<div class="mid2"><button class="btn plate" data-again>Try again</button></div>';
    return v.kind === 'find' ? middle(`Nothing found for \u201c${esc(v.words)}\u201d`, 'Try a shorter word, or the name of an arena.') : middle('Nothing there yet', 'Nobody has put a mod for this game on GameBanana.');
  }
  let head = false; const out = [];
  for (const x of l) { if (!head && dead(x)) { head = true; out.push('<div class="row head">Can not be installed here</div>'); } out.push(row(x, sel)); }
  if (v.more) out.push(`<div class="none">${v.busy ? 'Looking for more\u2026' : ''}</div>`);
  return out.join('');
}
function side(x) {
  if (!x) return '';
  const own = { off: ['Your mods', ['They all go off, and online play is on again. Your choice is kept: they come back as they were with one press.']], back: ['Your mods', ['They were turned off for online play. They come back as they were.', 'Online play is off again then.']],
    folder: ['Mods folder', ['Put a mod\u2019s folder, or its .zip, in here and choose Look in it again. README.txt in it says how to make one.', 'Two mods that change the same thing: the first one in the list wins.']],
    look: ['Look in it again', ['Reads the mods folder again and unpacks a .zip you put there. A .zip with a program in it is not opened here: get that one under Get mods.']] }[x.id];
  const btn = (act, text, cls = 'ghost') => text ? `<button class="btn ${cls}" data-do="${act}">${esc(text)}</button>` : '';
  if (own) return `<h4>${own[0]}</h4>${own[1].map(p => `<p>${p}</p>`).join('')}<div class="btns">${btn('main', verb(x), 'plate')}</div>`;
  const m = x.mod || x.own, j = job(x.n), here = x.own || (x.mod.have ? mineOf(x.n) : null), no = dead(x);
  const warn = failed(j) ? why(j.why, j.need) : x.mod && m.can === 2 && !m.have ? why(m.why) : x.own && m.gone ? 'Gone from GameBanana. Yours stays.' : here && here.update ? here.again ? `It was put in for another Calypso than it is made for. Update puts that right: ${size(here.size)}.` : `There is a newer one: ${size(here.size)}.` : '';
  const facts = [m.author && 'by ' + esc(m.author), m.version && 'version ' + esc(m.version), x.mod && !m.have && m.can === 1 && size(m.size)].filter(Boolean).join(' &nbsp; '), what = changes(m), same = m.same || here && here.same;
  const gb = x.mod || m.ours, h = houseOf(x), g = h || (x.mod && !m.have && m.prog && m.prog.kind !== 'tool' ? m.prog : null), r = live(x.n), any = here && here.house;
  const program = g ? ['Brings its own program. You play it by itself, offline.', g.version && `Made for Calypso ${esc(g.version)}. It plays with that one.`, ['', 'Has its own save.', 'Has its own save. It starts as a copy of yours.'][g.own | 0]] : [x.mod && !m.have && m.prog && 'Brings a program that makes its files.'];
  const how = g && !(h && h.bad) ? h && h.needs ? `Play one match of your own game first. Then press ${h.first || 'Settings'} here.` : g.how : '', says = m.text || (now().list.find(q => q.n === x.n) || {}).text || '';
  return `${m.picture ? thumb(m, true) : ''}<h3>${esc(m.name)}</h3><p class="note">${facts}</p>${works(j) && j.step === 'load' && j.total > 0 ? `<p class="how">${size(j.done)} of ${size(j.total)}${j.speed > 0 ? `, ${(j.speed / MB).toFixed(1)} MB a second, ${left((j.total - j.done) / j.speed)}` : ''}</p>` : ''}${warn ? `<p class="warn">${warn}</p>` : ''}${how ? `<p class="how">${esc(how)}</p>` : ''}${says && g ? '<p class="cap">Its maker writes</p>' : ''}<p class="txt${how ? ' less' : ''}">${esc(says)}</p>`
    + `<p class="note">${[...program, what && 'Changes: ' + what + '.', m.flashing && '<span class="warn">The author warns: flashing lights.</span>', same && `<span class="warn">Same files as: ${esc(same)}. The first one in the list wins.</span>`, m.licence && 'License: ' + esc(m.licence)].filter(Boolean).join('<br>')}</p>`
    + `<div class="btns">${btn('main', verb(x), 'plate')}${any && !works(j) && !r && !any.bad ? (h && h.first ? btn('b:play', 'Play') : '') + any.buttons.filter(b => !(h && b === h.first)).map(b => btn('b:' + b, b)).join('') : ''}${here && !works(j) && !r ? btn('update', here.update && 'Update') + btn('top', x.own && here.on && now().mine.findIndex(q => q.on) !== now().mine.indexOf(here) && 'Put first') + btn('remove', here.ours && verb(x) !== 'Remove' && 'Remove') : ''}${gb && verb(x) !== 'Open its page' ? btn('page', 'Its page') : ''}</div>`;
}
function draw() {
  if (S.route !== 'mods') return;
  const v = now(), x = chosen(), box = $('#mList'), sd = $('#mSide');
  for (const t of $$('#s-mods [data-tab]')) t.classList.toggle('on', t.dataset.tab === M.tab); $('#mCount').textContent = v.mine.length || '';
  $('#mTools').classList.toggle('hidden', M.tab !== 'get'); for (const k of $$('#mTools [data-kind]')) k.classList.toggle('on', k.dataset.kind === v.kind);
  const html = list(); if (box.dataset.was !== html) { const top = M.shown === M.tab ? box.scrollTop : M.scroll[M.tab]; box.innerHTML = box.dataset.was = html; box.scrollTop = top; } M.shown = M.tab;
  const s = side(x); if (sd.dataset.was !== s) { sd.innerHTML = sd.dataset.was = s; } sd.classList.toggle('hidden', !s);
  const old = M.tab === 'get' && v.say === 'noanswer' && v.list.length; $('#mFoot').textContent = old ? 'GameBanana does not answer. This is the list of the last time.' : S.running ? 'What you change here is in the game from its next start.' : OFFLINE; $('#mFoot').classList.toggle('warn', !!old);
  if (x && x.mod && !x.mod.can && M.opened !== x.n && !v.busy) { M.opened = x.n; shop('open', { n: x.n }); }      // (its files are not known yet: this one before the others)
  renderLegend();
}
function pick(x, seen) { if (!x) return; M.at[M.tab] = x.id; draw(); if (seen) { const el = $('#mList .row.sel'); if (el) el.scrollIntoView({ block: 'nearest' }); if (items()[0] === x) $('#mList').scrollTop = 0; } more(); }
function more() { const v = now(), b = $('#mList'); if (M.tab === 'get' && v.more && !v.busy && b.scrollTop + b.clientHeight > b.scrollHeight - 300) shop('more'); }
function tab(t) { if (M.tab === t) return; M.scroll[M.tab] = $('#mList').scrollTop; M.tab = t; if (t === 'mine') shop('updates'); draw(); }

addPage('mods', {
  html: `<div class="page-title">Mods</div>
    <div class="mtabs"><button data-tab="get">Get mods</button><button data-tab="mine">Your mods <span id="mCount"></span></button>
      <span id="mTools"><button data-kind="newest">Newest</button><button data-kind="liked">Most liked</button><input id="mFind" maxlength="32" placeholder="Search" spellcheck="false" autocomplete="off" aria-label="Search mods"></span></div>
    <div class="mlist" id="mList"></div><div class="side" id="mSide"></div><div class="mfoot" id="mFoot"></div>`,
  draw() { if (!M.asked) { M.asked = true; bind(); enter(); } draw(); },
  enter: () => M.asked && enter(),
  link, wants,
  input(a) {
    const l = items(), i = l.indexOf(l.find(x => x.id === (chosen() || {}).id)), x = l[i];
    if (a === 'up' || a === 'down') { pick(l[clamp(i + (a === 'up' ? -1 : 1), 0, l.length - 1)], true); return true; }
    if (a === 'prevcat' || a === 'nextcat' || a === 'tab' || a === 'left' || a === 'right') { tab(a === 'left' ? 'get' : a === 'right' ? 'mine' : M.tab === 'get' ? 'mine' : 'get'); return true; }
    if (a === 'ok') { if (x) press(x); else if (now().say === 'noanswer') show(now().kind, now().words, true); return true; }
    if (a === 'x') { if (M.tab === 'get') $('#mFind').focus(); else if (x && x.own && !works(job(x.n)) && !live(x.n)) remove(x.own); return true; }
    if (a === 'y') { if (M.tab === 'get') show(now().kind === 'newest' ? 'liked' : 'newest'); else if (x && x.own) { const v = now(); if (x.own.update) update(x.own); else if (x.own.on && v.mine.findIndex(q => q.on) !== v.mine.indexOf(x.own)) shop('top', { n: x.n }); } return true; }
    if (a === 'back') { if (M.tab === 'get' && now().kind === 'find') { $('#mFind').value = ''; show('newest'); return true; } return false; }
    return false;
  },
  legend: () => {
    const x = chosen(), v = now(), own = M.tab === 'mine' && x && x.own;
    return [[verb(x) || v.say === 'noanswer'] && (verb(x) || v.say === 'noanswer') && ['a', verb(x) || 'Try again', 'ok'],
      M.tab === 'get' ? ['x', 'Search', 'x'] : own && own.ours && !works(job(x.n)) && !live(x.n) && ['x', 'Remove', 'x'],
      M.tab === 'get' ? ['y', v.kind === 'newest' ? 'Most liked' : 'Newest', 'y'] : own && own.update ? ['y', 'Update', 'y'] : own && own.on && v.mine.findIndex(q => q.on) !== v.mine.indexOf(own) && ['y', 'Put first', 'y'],
      ['rt', M.tab === 'get' ? 'Your mods' : 'Get mods', 'nextcat'], ['b', 'Back', 'back']].filter(Boolean);
  },
});
/* GameBanana's own button has opened Calypso (ModLink.cs): that mod is shown, and he is asked. Any website can do that, so BACK is what stands there first */
async function link() {
  if (M.linking || Ask.open) return; M.linking = true;
  try {
    const l = await Bridge.call('shop.link'); if (!l) return; if (S.route !== 'mods') go('mods'); if (!l.there) { toast('That mod is not there for this game.', true); return; }
    M.tab = 'get'; M.at.get = 'm' + l.n; await shop('state'); const m = now().list.find(q => q.n === l.n); pick(chosen(), true); if (!m) return;
    if (m.have) toast(`${m.name} is installed.`); else if (m.can !== 1) toast(`${m.name}: ${why(m.why)}`, true);
    else { const w = (m.ways || []).filter(q => q.file === l.file); ask(`Install ${m.name}?`, [m.author && 'by ' + m.author, size(w.length ? w[0].size : m.size)].filter(Boolean).join(', '), [['Back'], ['Install', () => get(m, w.length === 1 ? { file: w[0].file, no: w[0].no } : null)]]); }
  } catch (e) { toast(e.message, true); } finally { M.linking = false; }
}
/* the launcher was opened, or the game made room, for a mod with a program: PLAY is pressed on it here. n 0: only what there is to say of the last one */
async function wants(n, what) {
  if (n) { go('mods'); M.tab = 'mine'; M.at.mine = 'm' + n; } await shop('state'); if (!n) return; pick(chosen(), true); if (mineOf(n)) await start(n, what); else toast('It is not here any more.', true);
}
/* a mod's own program runs: music and controller are its, as with the game */
function guest(r) {
  const was = M.run; M.run = r || null; if (!!was === !!r) return;
  if (r) { Music.hold(true); padStop(); if (r.step === 'copy') toast(`${r.name} is starting\u2026`); } else if (!S.running) { quietInput(); Music.hold(false); padStart(); refreshState(); }
}
/* what has to be said after it has ended (ModProgram.Said), one box after the other; the save is a question */
const SAID = {
  back: s => [`${s.name} changed Calypso\u2019s own files`, `They are put back as they were: ${s.text}`], parts: s => [`${s.name} changed parts of Calypso`, 'They could not be put back. Start Calypso-Setup.exe once more, or unzip Calypso again over this folder. Your game stays.'],
  game: s => ['Your game files changed', `${s.name} did that. Run the setup again: it puts them right, without your disc.`], disc: s => ['Show your disc once more', `${s.name} changed files of your game. The setup copies them from your disc again.`],
  others: s => [`${s.name} changed other things of yours`, `Different now: ${s.text}. Calypso has no copy of them. Get them again if something looks wrong.`], silent: s => ['Its program part did not start', `The game ran without ${s.name}. Windows may have stopped it. Remove it and install it again.`],
  fault: s => [/^0x/.test(s.text) ? `${s.name} stopped with a fault` : `${s.name} did not start`, /^0x/.test(s.text) ? `That is a fault of the mod (${s.text}). Calypso is as it was.` : s.text],
};
function tell() {
  const s = (now().said || []).find(q => q.word !== 'save' || !now().run); clearTimeout(M.telling); if (!s) return; if (Ask.open) { M.telling = setTimeout(tell, 700); return; }
  if (s.word === 'save') { ask('Your save is different', `${s.name} changed the save of your own game. Put the old one back?`, [['Put it back', () => shop('heard', { id: s.id, yes: true })], ['Keep it', () => shop('heard', { id: s.id })]]); return; }
  const [head, text] = (SAID[s.word] || SAID.fault)(s); ask(head, text, [['Close'], ...(s.word === 'game' || s.word === 'disc' ? [['Open Setup', () => go('setup')]] : [])]); shop('heard', { id: s.id });
}
function enter() { const v = M.now; shop('state', v && v.list.length ? {} : { kind: v ? v.kind : 'newest', words: v ? v.words : '' }); }
function bind() {
  const box = $('#mList'), at = e => { const r = e.target.closest('.row[data-id]'); return r && items().find(x => x.id === r.dataset.id); };
  $$('#s-mods [data-tab]').forEach(b => b.addEventListener('click', () => tab(b.dataset.tab)));
  $$('#mTools [data-kind]').forEach(b => b.addEventListener('click', () => { $('#mFind').value = ''; show(b.dataset.kind); }));
  box.addEventListener('click', e => { if (e.target.closest('[data-again]')) { show(now().kind, now().words, true); return; } const x = at(e); if (!x) return; if (x.n) pick(x); else press(x); });      // (a click chooses, the button beside the picture does it: nobody installs by looking)
  box.addEventListener('dblclick', e => { const x = at(e); if (x && x.n) press(x); });
  box.addEventListener('scroll', more, { passive: true });
  $('#mSide').addEventListener('click', e => {
    const b = e.target.closest('[data-do]'), x = chosen(); if (!b || !x) return; const d = b.dataset.do;
    if (d === 'main') press(x); else if (d === 'page') page(x.n); else if (d === 'remove') remove(mineOf(x.n)); else if (d === 'update') update(mineOf(x.n)); else if (d.startsWith('b:')) start(x.n, d.slice(2)); else shop(d, { n: x.n });
  });
  const f = $('#mFind'); f.addEventListener('keydown', e => {
    if (e.key === 'Enter') { const w = f.value.trim(); if (w.length > 1) show('find', w); else if (now().kind === 'find') show('newest'); else if (w) toast('Two letters at least.', true); }
    else if (e.key === 'Escape') { f.value = ''; if (now().kind === 'find') show('newest'); } });
}
/* it is installed: where it is in the game, and the button to press first */
function here(n) {
  const m = mineOf(n), h = m && m.house; if (!h) return false; const first = h.first || 'Play';
  ask(`${m.name} is installed`, [h.needs ? `Play one match of your own game first. Then press ${first} here.` : h.how || 'It is played by itself, offline.', m.update ? '' : 'You find it under Your mods.'].filter(Boolean).join('\n'), h.needs ? [['Close']] : [[first, () => start(n, h.first)], ['Later']]); return true;
}
/* the launcher says that something is different */
Bridge.on('mods', m => { if (!m.mods) return; M.now = m.mods; Mods.follow(m.mods); guest(m.mods.run); ended(m.mods); draw(); tell(); });
/* one is done, or could not be done: said once, whichever comes first with it, a message of the launcher or the answer to something the page asked */
function ended(v) {
  const first = M.shown === '';      // (nothing was shown yet: what is over since long is not news)
  for (const j of v.jobs) {
    const was = M.steps[j.n]; M.steps[j.n] = j.step; if (was === j.step || (was === undefined && first)) continue;
    if (j.step === 'done') { if (!(j.plays && S.route === 'mods' && !Ask.open && here(j.n))) toast(j.plays ? `${j.name} is installed. Press ${((mineOf(j.n) || {}).house || {}).first || 'Play'} to start it.` : `${j.name} is installed and on.` + (S.running ? ' ' + NEXT_START : '')); }
    else if (j.step === 'failed') toast(`${j.name}: ${why(j.why, j.need)}`, true);
  }
  for (const n of Object.keys(M.steps)) if (!v.jobs.some(j => j.n === +n)) delete M.steps[n];
}
Bridge.on('playMod', m => { S.running = false; S.pid = 0; S.step = ''; wants(m.n | 0, m.what); });      // (he pressed PLAY on it in the game, and the game has ended for it)
}

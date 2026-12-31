// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The setup on a player's PC (PlayerSetup.cs; what works behind it: tools/player/setup_player.py). One question: where is your disc? Then one button.
   What is shown follows from what is known: a trouble > it works > ready > the disc he showed > the question. */
const Install = { disc: null, looking: false, found: null, how: false, idx: 0, timer: 0, top: 0, key: '' };
{
const I = Install, su = () => (S.state && S.state.setup) || {}, gb = n => (n / 1e9).toFixed(n < 1e11 ? 1 : 0) + ' GB', el = () => $('#s-install');
const LANES = [['disc', 'Your disc', .25], ['update', 'Update 1.06', .08], ['build', 'The game', .55], ['last', 'Last steps', .12]];
const btn = (act, text, cls = 'ghost') => `<button class="btn ${cls}" data-i="${act}">${text}</button>`;
const HOW = `<h4>From your disc to this PC</h4>
  <p><b>You already play it on a PC?</b>Use the same disc image or folder your PS3 emulator uses.</p>
  <p><b>Your PC has a Blu-ray drive?</b>Some drives can read PS3 discs. The free program PS3 Disc Dumper makes a folder from the disc. Show Calypso that folder.</p>
  <p><b>You have a PS3 that can copy?</b>Copy the disc there, as a folder or a disc image, and bring it to this PC.</p>`;

function share(s) {
  let p = 0;
  for (const [k, , w] of LANES) { const l = (s.lanes || {})[k]; if (l) p += w * Math.min(1, l.done / l.total); }
  I.top = Math.max(I.top, p); return Math.min(99, Math.floor(100 * I.top));           // never back, 100 only when it is ready
}
const about = s => s.paused ? 'Paused' : s.left < 0 ? 'Looking at your PC' : s.left < 60 ? 'Almost done' : s.left >= 5400 ? `About ${Math.round(s.left / 3600)} hours left` : `About ${Math.round(s.left / 60)} minute${s.left < 90 ? '' : 's'} left`;
function amount(k, l, some) {
  if (!l) return some ? 'Waits for the others' : 'In a moment';
  const mb = n => (n / 1e6).toFixed(0);
  return l.done >= l.total ? l.text : k === 'disc' ? `${l.text}. ${(l.done / 1e9).toFixed(1)} of ${gb(l.total)}` : k === 'update' && !/emulator/.test(l.text) ? `Downloading from PlayStation. ${mb(l.done)} of ${mb(l.total)} MB` : l.text;
}

const evilNext = () => ['next', 'work'].includes(making().state) && !making().percent;
function page() {
  const s = su(), d = I.disc;
  if (s.running) return {
    kind: 'work', eb: s.paused ? 'Nothing runs now' : 'Setting up your game', h: about(s), lead: '',
    body: `<div class="bar" role="progressbar" aria-label="Setup"><i></i></div><div class="nums"><span id="insNote"></span><b id="insPct"></b></div>
      <ol class="lanes">${LANES.map(([k, name], i) => `<li data-l="${k}"><i>${i + 1}</i><b>${name}</b><span></span><u><i></i></u></li>`).join('')}</ol>
      <div class="btns">${s.paused ? btn('go', 'Go on', 'plate') : btn('pause', 'Pause')}${btn('stop', 'Stop')}</div>
      <p class="small">You can use the PC meanwhile, close Calypso or turn the PC off. It carries on where it was.</p>` };
  if (s.stop) return { kind: 'stop', eb: 'The setup waits for you', h: s.stop.head, lead: esc(s.stop.text), body: `<div class="btns">${btn('again', 'Go on', 'plate big')}${btn('other', 'Another disc')}${btn('report', 'Copy report')}</div><p class="small">What is done stays.</p>` };
  if (s.done) return { kind: 'ready', eb: 'Twisted Metal 1.06', h: 'Ready to play', lead: 'Built for this PC from your own disc.', body: `<div class="btns">${btn('play', 'Play', 'plate big')}${evilNext() ? btn('noevil', 'Without Evil HD') : ''}</div>${evilNext() ? `<p class="small"><b>Evil HD is next:</b> the textures of your game, redrawn with two to four times the detail. ${makingNeeds()}</p>` : ''}` };
  if (I.looking) return { kind: 'look', eb: 'Your disc', h: 'Having a look', lead: 'This can take a minute.', body: '' };
  if (d && !d.ok) return { kind: 'no', eb: 'Not this one', h: d.head, lead: esc(d.text), body: `<div class="btns">${btn('image', 'Disc image', 'plate')}${btn('folder', 'Folder', 'plate')}</div>` };
  if (d && d.needKey) return { kind: 'key', eb: 'One more thing', h: d.keyWrong ? 'This key does not fit' : 'This disc image is locked', lead: d.keyWrong ? 'Look for the one that was made with this image.' : 'A small key file was made together with it: often the same name, ending in .dkey. Pick that file, or type its 32 letters and numbers.',
    body: `<input id="insKey" maxlength="40" spellcheck="false" autocomplete="off" aria-label="Key, 32 letters and numbers" placeholder="32 letters and numbers">
      <div class="btns">${btn('key', 'Open it', 'plate')}${btn('keyfile', 'Pick the key file')}${btn('other', 'Another disc')}</div>
      <p class="small">No key? Make the copy again with a program that unlocks it, such as PS3 Disc Dumper. Its folder needs no key.</p>` };
  if (d) {
    const need = 18e9, room = d.free >= need || !!s.disc;
    return { kind: 'yes', eb: 'Your disc', h: d.head, lead: 'The American version, BCUS-98106. Calypso adds the game\u2019s last update, 1.06.',
      body: `<dl class="facts"><dt>Goes to</dt><dd>${pathHtml(d.home || '')}</dd><dt>Needs</dt><dd class="${room ? '' : 'bad'}">18 GB<small>${gb(d.free)} free on this drive${room ? '' : '. Make some room, then look again.'}</small><small>Evil HD, sharper textures made afterwards, takes 11 GB more. You can do without it.</small></dd>
        <dt>Takes</dt><dd>10 to 40 minutes<small>More with a slow internet connection. You can use the PC meanwhile.</small></dd></dl>
        <div class="btns">${btn('start', 'Set up the game', 'plate big')}${btn('other', 'Another disc')}</div>` };
  }
  /* a mod with a program of its own has written into the game's files (ModSafe.cs) */
  const MOD = 'A mod changed your game';
  if (s.disc && s.lost) return { kind: 'carry', eb: MOD, h: 'Show your disc once more', lead: s.here ? `The damaged files are copied again from your disc. It is still at ${pathHtml(s.disc)}. Your saves and settings stay.` : `The damaged files are copied again from your disc. It is not at ${pathHtml(s.disc)} any more. Your saves and settings stay.`,
    body: `<div class="btns">${s.here ? btn('again', 'Go on', 'plate big') + btn('other', 'Another disc') : btn('image', 'Disc image', 'plate big') + btn('folder', 'Folder', 'plate big')}</div>` };
  if (s.disc && s.mod && !s.cars) return { kind: 'carry', eb: MOD, h: 'Put it right again', lead: 'It takes up to 30 minutes, without your disc. Your saves and settings stay.', body: `<div class="btns">${btn('again', 'Go on', 'plate big')}</div>` };
  if (s.disc && s.code) return { kind: 'carry', eb: 'The game\u2019s code was damaged', h: 'Build it again', lead: 'It takes 10 to 30 minutes, without your disc. Your saves and settings stay.', body: `<div class="btns">${btn('again', 'Go on', 'plate big')}</div>` };
  if (s.disc && s.cars) return { kind: 'carry', eb: s.mod ? MOD : 'This Calypso has other cars', h: s.mod ? 'Make the cars again' : 'Make the new cars', lead: 'It takes about two minutes, without your disc. Your saves and settings stay.', body: `<div class="btns">${btn('again', 'Go on', 'plate big')}</div>` };
  if (s.disc && s.again) return { kind: 'carry', eb: 'This Calypso is newer than your game', h: 'Prepare it again', lead: 'It takes 10 to 40 minutes, without your disc. Your saves and settings stay.', body: `<div class="btns">${btn('again', 'Go on', 'plate big')}</div>` };
  if (s.disc) return { kind: 'carry', eb: 'Half way there', h: 'Carry on', lead: 'What is done stays. The setup goes on where it was.', body: `<div class="btns">${btn('again', 'Go on', 'plate big')}${btn('other', 'Another disc')}</div>` };
  return { kind: 'ask', eb: 'First things first', h: 'Where is your disc?', lead: 'Calypso plays Twisted Metal from your own PS3 disc. Show it the disc image or the folder.', body: `<div class="btns">${btn('image', 'Disc image', 'plate big')}${btn('folder', 'Folder', 'plate big')}</div><div class="btns">${btn('how', I.how ? 'Close the help' : 'How do I get it from my disc?', 'link')}</div>` };
}

let shown = '';
function draw() {
  const p = page(), s = su(), box = $('.ins', el()), side = $('.ins-side', el()), key = JSON.stringify([p.kind, p.eb, p.kind === 'work' ? '' : p.h, p.body.length, I.how, I.found && I.found.length]);
  if (key !== shown) {
    shown = key; I.idx = 0; box.innerHTML = `<div class="eb">${p.eb}</div><h1>${esc(p.h)}</h1><p class="lead">${p.lead}</p>${p.body}`;
    const list = p.kind === 'ask' && !I.how && I.found && I.found.length;
    side.classList.toggle('hidden', !(list || (I.how && p.kind === 'ask')));
    side.innerHTML = list ? '<h4>Found on this PC</h4>' + I.found.map((f, i) => `<button data-i="use:${i}">${esc(f.name)}<small>${f.bytes ? gb(f.bytes) + ' \u00b7 ' : ''}${pathHtml(f.path)}</small></button>`).join('') + '<p style="margin:12px 0 0"><small>Calypso looked at file names on your own drives. Nothing leaves this PC.</small></p>' : HOW;
    items().forEach((b, i) => { b.addEventListener('click', () => press(b.dataset.i)); b.addEventListener('mouseenter', () => { I.idx = i; focus(); }); });
    const k = $('#insKey'); if (k) { k.value = I.key; k.addEventListener('input', () => { I.key = k.value; }); k.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') press('key'); if (e.key === 'Escape') k.blur(); }); setTimeout(() => k.focus(), 50); }
  }
  if (p.kind === 'work') {
    const n = share(s); $('h1', box).textContent = p.h; $('.bar i', box).style.width = n + '%'; $('.bar', box).setAttribute('aria-valuenow', n); $('#insPct').textContent = n + ' %'; const note = $('#insNote'); note.textContent = s.note || ''; note.className = s.note ? 'note' : '';
    for (const [k] of LANES) { const l = (s.lanes || {})[k], li = $(`[data-l=${k}]`, box), ok = l && l.done >= l.total; li.className = !l ? 'wait' : ok ? 'ok' : ''; li.firstChild.textContent = ok ? '\u2713' : LANES.findIndex(x => x[0] === k) + 1; $('span', li).textContent = amount(k, l, Object.keys(s.lanes || {}).length); $('u i', li).style.width = (l ? 100 * l.done / l.total : 0) + '%'; }
  }
  focus(); renderLegend();
}
const items = () => $$('[data-i]', el());
function focus() { const a = items(); I.idx = clamp(I.idx, 0, Math.max(0, a.length - 1)); a.forEach((b, i) => b.classList.toggle('focus', i === I.idx)); }

async function look(path, key) {
  I.looking = true; draw();
  try { I.disc = camelize(await Bridge.call('install.look', key ? { path, key } : { path })); if (!I.disc.path) I.disc.path = path; } catch (e) { I.disc = null; toast(e.message, true); }
  I.looking = false; if (I.disc && I.disc.ok && !I.disc.needKey) I.key = '';
  draw(); if (I.disc && I.disc.needKey) I.lockedPath = path;
}
async function begin(path) {
  I.top = 0;
  try { S.state.setup = camelize(await Bridge.call('install.start', path ? { path } : {})); } catch (e) { toast(e.message, true); return; }
  I.disc = null; follow(); draw();
}
function follow() {
  if (I.timer) return;
  I.timer = setInterval(async () => {
    let s; try { s = camelize(await Bridge.call('setup.status')); } catch (e) { return; }
    const was = su(); S.state.setup = s; if (S.route === 'install') draw();
    if (!s.running) { clearInterval(I.timer); I.timer = 0; if (was.running) { try { S.state = camelize(await Bridge.call('state')); applyStatus(S.state); } catch (e) { } loadArt(); loadSongs(); show(S.route); } }
    else if (was.lanes && was.lanes.disc && was.lanes.disc.done < was.lanes.disc.total && s.lanes.disc && s.lanes.disc.done >= s.lanes.disc.total) { try { S.state = camelize(await Bridge.call('state')); } catch (e) { } loadArt(); loadSongs(); }      // the disc is there: its music plays
  }, 700);
}
async function press(a) {
  const [k, v] = a.split(':');
  if (k === 'image' || k === 'folder' || k === 'keyfile') {
    let r; try { r = camelize(await Bridge.call('install.pick', { what: k === 'keyfile' ? 'key' : k })); } catch (e) { toast(e.message, true); return; }
    if (r && r.path) { if (k === 'keyfile') look(I.lockedPath, r.path); else look(r.path); }
  } else if (k === 'use') look(I.found[+v].path);
  else if (k === 'key') { const t = I.key.replace(/[^0-9a-f]/gi, ''); if (t.length !== 32) toast(`32 are needed. These are ${t.length}.`, true); else look(I.lockedPath, t); }
  else if (k === 'how') { I.how = !I.how; draw(); }
  else if (k === 'other') { I.disc = null; if (S.state.setup) { S.state.setup.stop = null; S.state.setup.disc = null; } draw(); seek(); }
  else if (k === 'start') begin(I.disc.path);
  else if (k === 'again') begin();
  else if (k === 'pause' || k === 'go') { S.state.setup = camelize(await Bridge.call('install.tell', { word: k })); draw(); }
  else if (k === 'stop') { await Bridge.call('install.tell', { word: 'stop' }); }
  else if (k === 'noevil') { await tellMaker('no'); draw(); toast('Evil HD is not made. You find it on the page Evil HD.'); }
  else if (k === 'play') { go('home'); play(); }
  else if (k === 'report') { try { await navigator.clipboard.writeText((await Bridge.call('install.report')).text); toast('Copied. Your name and folders are not in it.'); } catch (e) { toast(e.message, true); } }
}
async function seek() { if (I.found) return; try { I.found = camelize(await Bridge.call('install.found')) || []; } catch (e) { I.found = []; } if (S.route === 'install') draw(); }

addPage('install', {
  html: '<div class="ins"></div><div class="ins-side hidden"></div>',
  draw() { if (su().running) follow(); else if (!su().disc) seek(); draw(); },
  input(a) {
    const n = items().length;
    if (['up', 'left', 'down', 'right', 'tab'].includes(a)) { if (n) I.idx = (I.idx + (a === 'up' || a === 'left' ? -1 : 1) + n) % n; focus(); return true; }
    if (a === 'ok') { const b = items()[I.idx]; if (b) press(b.dataset.i); return true; }
    if (a === 'back') { if (I.how) { I.how = false; draw(); } else if (I.disc) press('other'); else return !!needsSetup(); return true; }
    return false;
  },
  legend: () => [['a', 'Select', 'ok'], ...(I.how || I.disc || !needsSetup() ? [['b', 'Back', 'back']] : [])],
});
}

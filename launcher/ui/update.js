// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A newer Calypso (Updater.cs). Quiet: on the first page it stands where "New in this version" stands, with UPDATE NOW and LATER; it opens over the page only before a start with online
   play on and before the setup, where it matters. While Calypso has no address to ask, state.update is null and nothing of this is seen. */
const Upd = { later: '', asked: '', offline: false, u: null, noFile: false };
{
const mb = n => `${Math.max(1, Math.round(n / 1e6))} MB`, v = () => 'Calypso ' + Upd.u.version;
const call = async (cmd, args) => { try { take(camelize(await Bridge.call('update.' + cmd, args || {}))); } catch (e) { toast(e.message, true); } };
const ANEW = 'It prepares your game again after it: 10 to 40 minutes, without your disc.';
const newer = () => !!Upd.u && Upd.u.phase !== 'none' && !(Upd.u.phase === 'new' && Upd.later === Upd.u.version);
const back = () => !!Upd.u && !!Upd.u.back && !newer() && !S.running;           // the game of this version was never at its title: the version before it is still here
/* Linux: Wine and the window's engine lie in the AppImage he downloaded, and only a new one brings newer ones (Updater.cs, Shell) */
const file = () => !!Upd.u && !!Upd.u.appImage && !Upd.noFile && !newer() && !back();
/* the game's files are not Calypso's own any more (GameFiles.cs). A newer version goes first: it puts the program right as well */
const changed = () => !!(S.state && S.state.files) && !!S.settings.online && !Upd.noChange && !newer() && !back() && !file();
const more = () => newer() || back() || file() || changed();
const FILE = 'https://github.com/TheEvilMF/Calypso/releases/latest';

function take(u) {
  const was = Upd.u; Upd.u = u || null; if (!u) return;
  if (u.said || u.arrived) {
    Bridge.fire('update.seen');
    if (u.said) ask('The update did not work', u.said, [['Close']]); else toast(`Calypso is now ${u.arrived}.`);
  }
  if (S.route === 'home') renderHome(); else if (S.route === 'online') renderSettings();
  setup();
  if (u.phase === 'placing' && (!was || was.phase !== 'placing')) toast('One moment. Calypso opens again by itself.');
  else if (u.phase === 'failed' && was && was.phase !== 'failed' && S.route !== 'home') toast('The update did not work. ' + u.text, true);
}
/* on the page of the setup: a newer version first, or the way back when this one could not be prepared */
function setup() {
  const u = Upd.u; if (!u || S.route !== 'install' || Ask.open || ((S.state && S.state.setup) || {}).running) return;
  if (u.phase === 'new' && Upd.asked !== u.version) {
    Upd.asked = u.version; ask(`${v()} is here`, 'Take it before you set up the game.', [['Update now', now], ['Later']]);
  } else if (u.back && u.phase !== 'placing' && Upd.askedBack !== u.back) {
    Upd.askedBack = u.back; ask(`Go back to Calypso ${u.back}?`, `Your old version is still here, with your game as it was.`, [['Go back', () => call('back')], ['Not now']]);
  }
}
const now = () => { Upd.later = ''; call('now'); if (S.route !== 'home' && S.route !== 'install') go('home'); };

function draw() {
  const on = more(), box = $('#upd'), u = Upd.u; $('#news').classList.toggle('hidden', on); box.classList.toggle('hidden', !on); if (!on) return;
  const line = changed() ? 'They work offline. ' + (!S.state.files.program ? 'To play online, Calypso needs the files it made.' : 'To play online, ' + (S.state.files.linux ? 'start the newest AppImage once with --repair' : 'close Calypso and start the newest Calypso-Setup.exe once more') + ': it puts the right ones back. Your saves, designs and music stay.')
    : file() ? 'Parts of Calypso can only be renewed with a new AppImage, and yours is too old by now. Download the new file and put it in the place of the old one. Your game, saves and settings stay.' : !newer() ? `The game of Calypso ${u.here} did not get to its title. Your old version, ${u.back}, is still here.` : {
    new: (u.total ? mb(u.total) + '. ' : 'It is loaded already. ') + (u.anew ? 'After it your game is prepared again: 10 to 40 minutes, without your disc.' : u.cars ? 'After it the new cars are made from your game: about two minutes.' : u.total ? 'You can play while it loads.' : ''),
    loading: `${mb(u.done)} of ${mb(u.total)}. You can play meanwhile.`,
    waiting: S.running ? 'It is loaded, and put in place when your game has ended.' : 'It is loaded, and put in place in a moment.',
    placing: 'One moment. Calypso opens again by itself.', failed: u.text,
  }[u.phase] || '';
  const btns = changed() ? [['nochange', 'Later']] : file() ? [['file', 'Open the page'], ['nofile', 'Later']] : !newer() ? [['back', 'Go back to ' + u.back], ['stay', 'Keep it']] : { new: [['now', 'Update now'], ['later', 'Later']], loading: [['stop', 'Stop']], failed: [['now', 'Try again'], ['later', 'Later']] }[u.phase] || [], key = changed() ? 'changed' + !!S.state.files.program : newer() ? u.phase + u.version : file() ? 'file' + u.appImage : 'back' + u.back;
  if (box.dataset.key !== key) {
    box.dataset.key = key;
    const head = changed() ? 'Your game files are changed' : file() ? 'You need a new AppImage' : !newer() ? 'Did the game start?' : { new: `${v()} is here`, loading: `Loading ${v()}`, failed: 'The update did not work' }[u.phase] || v();
    box.innerHTML = `<div><h4>${esc(head)}</h4>` + (newer() && u.phase === 'new' ? `<ul>${(u.news || []).map(n => `<li>${esc(n)}</li>`).join('')}</ul>` : '') + (!changed() && u.phase === 'loading' ? '<div class="pbar"><i></i></div>' : '') +
      '<p class="line"></p>' +
      `</div><div class="upd-btns">${btns.map(([a, t]) => `<button class="btn ${a === 'now' || a === 'back' || a === 'file' ? 'plate' : 'ghost'}" data-act="upd:${a}">${t}</button>`).join('')}</div>`;
    $$('button', box).forEach(b => { b.addEventListener('click', () => act(b.dataset.act)); b.addEventListener('mouseenter', () => { S.homeIdx = homeItems().indexOf(b); renderHome(); }); });
  }
  $('.line', box).textContent = line; const bar = $('.pbar i', box); if (bar) bar.style.width = 100 * Math.min(1, u.done / Math.max(1, u.total)) + '%';
}
function deed(a) {
  if (a === 'nochange') { Upd.noChange = true; render(); } else if (a === 'file') window.open(FILE); else if (a === 'nofile') { Upd.noFile = true; render(); } else if (a === 'now') now(); else if (a === 'stop' || a === 'back' || a === 'stay') call(a);
  else if (a === 'later') { Upd.later = Upd.u.version; if (Upd.u.phase === 'failed') Upd.u.phase = 'new'; render(); }
}

/* before a start with online play on: the server lets only the newest version in. true: he is asked, the start waits for his answer */
async function gate() {
  const own = S.settings.onlineServer || (S.state && S.state.onlineServer); if (!Upd.u || !S.settings.online || !own || Mods.on() || Upd.offline) return false;
  if (Upd.u.phase === 'none') { S.launching = true; render(); try { Upd.u = camelize(await Bridge.call('update.check', { wait: 3000 })); } catch (e) { } S.launching = false; render(); }
  if (!Upd.u || !['new', 'failed'].includes(Upd.u.phase)) return false;
  ask(`${v()} is here`, 'Playing online needs it. Everything else works without it.' + (Upd.u.anew ? ' ' + ANEW : ''), [['Update now', now], ['Play without it', () => { Upd.offline = true; play(); }]]);
  return true;
}
/* Settings, Online: the same as a line */
const rows = () => Upd.u && ['new', 'failed'].includes(Upd.u.phase) ? [{ type: 'act', label: `${v()} is here`, button: 'Update now', run: now,
  help: () => ({ t: v(), p: [...(Upd.u.news || []), 'Playing online needs the newest Calypso.'], note: Upd.u.anew ? ANEW : '' }) }] : [];
const look = () => { if (Upd.u && Upd.u.phase === 'none') call('check', { wait: 0 }); };
Object.assign(Upd, { look, take, setup, draw, deed, gate, rows, bind() { Bridge.on('update', m => take(camelize(m.update))); Bridge.on('files', m => { if (S.state) S.state.files = m.files ? camelize(m.files) : null; if (!m.files) Upd.noChange = false; if (S.route === 'home') renderHome(); }); } });
}

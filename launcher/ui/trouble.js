// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A start that did not come to a game says so here, and what can be done (Services/StartTrouble.cs finds the reason). The second face of the page: the game runs, but it has not opened its window yet. */
const Trouble = { is: null, slow: false, waits: false, then: '', idx: 0 };
{
const T = Trouble, el = () => $('#s-trouble'), items = () => $$('[data-i]', el());
const btn = (act, text, cls = 'ghost') => `<button class="btn ${cls}" data-i="${act}">${text}</button>`;
const DO = { folder: ['folder', 'Open the folder'], anew: ['anew', 'Make it anew'], code: ['code', 'Build it again'] };
function page() {
  if (T.waits) return { eb: 'It takes longer than usual', h: 'No window yet', lead: 'Twisted Metal is running, but it has not opened its window. You can wait a little longer. Or end it and try the careful way: a small window, and nothing that a graphics card or a desktop may stumble over.',
    btns: [['wait', 'Wait'], ['end', 'End it, try the careful way'], ['report', 'Copy report']], small: 'This page goes away by itself when the window comes. Look behind this one, too.' };
  const t = T.is; if (!t) return null;
  const b = []; if (t.deed && DO[t.deed]) b.push(DO[t.deed]); if (t.mods) b.push(['nomods', 'Start without mods']); if (t.can) b.push(['careful', 'Try the careful way']); b.push(['again', 'Play again'], ['report', 'Copy report'], ['logs', 'Open the logs']);
  return { eb: t.late ? 'The game has ended' : t.careful ? 'The careful way did not help either' : 'The game did not start', h: t.head, lead: t.text, btns: b,
    small: (t.mods ? 'A mod was on: it can be the reason. Without mods, yours stay installed and are only turned off. ' : '') + (t.can ? 'The careful way is for one start: a window of 1280 \u00d7 800, without Evil HD, HDR and mods. Your settings stay as they are. It may run slowly. ' : '') + 'The report has no names and no folders of yours in it. Nothing is sent by itself.' };
}
function draw() {
  const p = page(); if (!p) { if (S.route === 'trouble') go('home'); return; }
  const box = $('.ins', el()), key = JSON.stringify(p);
  if (box.dataset.key !== key) {
    box.dataset.key = key; T.idx = 0;
    box.innerHTML = `<div class="eb">${esc(p.eb)}</div><h1>${esc(p.h)}</h1><p class="lead">${esc(p.lead)}</p><div class="btns">${p.btns.map(([a, t], i) => btn(a, t, i ? 'ghost' : 'plate')).join('')}</div><p class="small">${esc(p.small)}</p>`;
    items().forEach((b, i) => { b.addEventListener('click', () => press(b.dataset.i)); b.addEventListener('mouseenter', () => { T.idx = i; focus(); }); });
  }
  focus(); renderLegend();
}
function focus() { items().forEach((b, i) => b.classList.toggle('focus', i === T.idx)); }
async function press(a) {
  if (T.busy) return;                              // (Wine's folder or the game's code is being taken away)
  if (a === 'wait') { T.waits = false; go('home'); }
  else if (a === 'end') { T.then = 'careful'; T.waits = false; go('home'); try { const r = await Bridge.call('play.end'); if (!r.ended) { T.then = ''; toast('It has ended already.'); } } catch (e) { T.then = ''; toast(e.message, true); } }
  else if (a === 'nomods') { try { Mods.follow(await Bridge.call('shop.alloff')); start(false); } catch (e) { toast(e.message, true); } }
  else if (a === 'careful') start(true);
  else if (a === 'again') start(false);
  else if (a === 'anew') { if (T.busy) return; T.busy = true; toast('One moment\u2026'); try { await Bridge.call('play.anew'); start(false); } catch (e) { toast(e.message, true); } finally { T.busy = false; } }
  else if (a === 'code') {                         // the setup runs, and its page shows how far it is (PlayerSetup.Rebuild)
    T.busy = true; let no = ''; try { await Bridge.call('install.rebuild'); Install.top = 0; Install.disc = null; } catch (e) { no = e.message; }
    await refreshState(); T.busy = false; if (needsSetup()) { T.is = null; go('setup'); } if (no) ask('The game\u2019s code is not being built.', no, [['Close']]);
  }
  else if (a === 'folder') openFolder('root');
  else if (a === 'logs') openFolder('playlogs');
  else if (a === 'report') { try { await navigator.clipboard.writeText((await Bridge.call('play.report')).text); toast('Copied. Your name and folders are not in it.'); } catch (e) { toast(e.message, true); } }
}
function start(careful) { T.is = null; go('home'); play(careful); }

/* the game has ended: true when this page has taken it */
T.ended = t => {
  T.waits = T.slow = false; T.is = t || null; const next = T.then; T.then = '';
  if (next === 'careful') { T.is = null; setTimeout(() => play(true), 300); return true; }
  if (!T.is) { if (S.route === 'trouble') go('home'); return false; }
  go('trouble'); return true;
};
Bridge.on('gameWaits', m => { if (m.on && !S.running) return; T.waits = T.slow = !!m.on; if (T.waits) { padStart(); go('trouble'); } else { padStop(); if (S.route === 'trouble') go('home'); } });      // (a Steam Deck has nothing but its buttons)

addPage('trouble', {
  html: '<div class="ins"></div>',
  draw,
  input(a) {
    const n = items().length;
    if (['up', 'left', 'down', 'right', 'tab'].includes(a)) { if (n) T.idx = (T.idx + (a === 'up' || a === 'left' ? -1 : 1) + n) % n; focus(); return true; }
    if (a === 'ok') { const b = items()[T.idx]; if (b) press(b.dataset.i); return true; }
    if (a === 'back') { T.waits = false; T.is = null; go('home'); return true; }
    return false;
  },
  legend: () => [['a', 'Select', 'ok'], ['b', 'Back', 'back']],
});
}

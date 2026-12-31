// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What WebView2 gives the page on Windows, over a connection to the launcher on this PC (WinHost.cs). Runs before every other script of the page.
(() => {
  'use strict';
  const heard = { message: [], sharedbufferreceived: [] }, mem = new Map(), wait = [];
  let ws = null, chain = Promise.resolve(), over = false;
  const tell = (kind, e) => { for (const f of heard[kind].slice()) try { f(e); } catch (x) { console.error(x); } };
  const raw = t => { if (ws && ws.readyState === 1) ws.send(t); else wait.push(t); };
  function open() {
    const s = new WebSocket('ws://' + location.host + '/ws');
    s.onopen = () => { ws = s; for (const t of wait.splice(0)) s.send(t); };
    s.onmessage = e => {
      const m = JSON.parse(e.data);
      if (m.calypso === 'shared') { const b = new ArrayBuffer(m.bytes); mem.set(b, m.buffer); tell('sharedbufferreceived', { additionalData: { buffer: m.buffer }, getBuffer: () => b }); return; }
      if (m.calypso === 'close') { over = true; if (CALYPSO_WINDOW === 'browser' || CALYPSO_WINDOW === 'flatpak') document.body.textContent = 'Calypso is closed. You can close this tab.'; window.close(); return; }
      tell('message', { data: m });
    };
    s.onclose = () => { if (ws === s) ws = null; if (!over) setTimeout(open, 500); };
  }
  open();
  const webview = {
    addEventListener(k, f) { if (heard[k]) heard[k].push(f); },
    removeEventListener(k, f) { if (heard[k]) heard[k] = heard[k].filter(x => x !== f); },
    // in the order they are sent; a command that names a buffer goes after the buffer's content
    postMessage(m) {
      const t = JSON.stringify(m), n = m && m.args && m.args.buffer, b = n && [...mem].find(x => x[1] === n);
      chain = chain.then(() => b && fetch('/mem/' + n, { method: 'POST', body: b[0] })).catch(e => console.error(e)).then(() => raw(t));
    },
    releaseBuffer(b) { mem.delete(b); },
  };
  window.chrome = window.chrome || {};
  Object.defineProperty(window.chrome, 'webview', { value: webview, configurable: true });
  window.queryLocalFonts = async () => (await (await fetch('/fonts.json')).json()).map(family => ({ family }));

  // the frame: ours in our own window, the browser's in a browser's
  const css = CALYPSO_WINDOW === 'electron'
    ? '#top{-webkit-app-region:drag} #top nav a,#top .right>*,#top button,#top input{-webkit-app-region:no-drag} #edges{display:none}'
    : '.winbtn,#edges{display:none!important}';
  const st = document.createElement('style');
  st.textContent = css + (CALYPSO_FONT ? "@font-face{font-family:'Bahnschrift';src:url(/page.ttf);font-weight:100 900}" : '');
  document.head.append(st);
})();

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The launcher's own window: Electron from the AppImage, started by the launcher (WinHost.cs), told what to do by lines on its input. It shows the launcher's page on this PC and nothing else.
const { app, BrowserWindow, dialog, clipboard, nativeImage, screen, shell, session } = require('electron');
const say = o => process.stdout.write(JSON.stringify(o) + '\n');
let win = null, home = '', leaving = false;
app.commandLine.appendSwitch('autoplay-policy', 'no-user-gesture-required');
app.setName('Calypso');

function place(p) {
  const a = screen.getPrimaryDisplay().workArea, w = (p || '').split(',').map(Number);
  if (w.length >= 4 && w.slice(0, 4).every(Number.isFinite)) {
    const d = screen.getDisplayMatching({ x: w[0], y: w[1], width: w[2], height: w[3] }).workArea, W = Math.min(w[2], d.width), H = Math.min(w[3], d.height);
    return { x: Math.max(d.x, Math.min(w[0], d.x + d.width - W)), y: Math.max(d.y, Math.min(w[1], d.y + d.height - H)), width: W, height: H };
  }
  const k = Math.min(a.width / 1600, a.height / 1000), s = Math.min(k, Math.max(1, k * .75));      // as on Windows: 1600 x 1000, on a big screen three quarters of what fits
  return { x: Math.round(a.x + (a.width - 1600 * s) / 2), y: Math.round(a.y + (a.height - 1000 * s) / 2), width: Math.round(1600 * s), height: Math.round(1000 * s) };
}

function open(m) {
  home = new URL(m.url).origin;
  const at = place(m.place), small = at.width < 1300;                                                // (a Steam Deck: the whole screen)
  win = new BrowserWindow({ ...at, minWidth: 800, minHeight: 500, frame: false, backgroundColor: '#0b0908', icon: m.icon, title: 'Calypso', show: false,
    webPreferences: { contextIsolation: true, nodeIntegration: false, sandbox: true, devTools: !!m.tools, spellcheck: false } });
  if (small || /,max$/.test(m.place || '')) win.maximize();
  win.removeMenu();
  const ours = u => { try { return new URL(u).origin === home; } catch { return false; } }, out = u => { if (/^https?:/.test(u)) shell.openExternal(u); };
  win.webContents.setWindowOpenHandler(({ url }) => { if (!ours(url)) out(url); return { action: 'deny' }; });
  win.webContents.on('will-navigate', (e, u) => { if (!ours(u)) { e.preventDefault(); out(u); } });
  session.defaultSession.setPermissionRequestHandler((w, what, cb) => cb(['clipboard-sanitized-write', 'fullscreen'].includes(what)));
  win.webContents.on('render-process-gone', (e, d) => { say({ calypso: 'log', text: 'page gone: ' + d.reason }); if (d.reason !== 'clean-exit') win.reload(); });
  const told = () => { if (win.isMinimized() || win.isFullScreen()) return; const b = win.getNormalBounds(); say({ calypso: 'place', place: [b.x, b.y, b.width, b.height].join(',') + (win.isMaximized() ? ',max' : '') }); };
  let t; for (const e of ['move', 'resize']) win.on(e, () => { clearTimeout(t); t = setTimeout(told, 400); });
  win.on('maximize', () => { say({ calypso: 'maximized', on: true }); told(); });
  win.on('unmaximize', () => { say({ calypso: 'maximized', on: false }); told(); });
  win.on('close', e => { if (!leaving) { e.preventDefault(); say({ calypso: 'close' }); } });
  let up = false; const showIt = why => { if (up || win.isDestroyed()) return; up = true; win.show(); say({ calypso: 'log', text: 'shown, ' + why }); say({ calypso: 'maximized', on: win.isMaximized() }); };
  win.once('ready-to-show', () => showIt('ready')); setTimeout(() => showIt('without waiting for the page any longer'), 10000);      // (an engine that never says so would stay a program without a window)
  let tries = 0; win.webContents.on('did-fail-load', (e, code, what, u, main) => { if (!main || code === -3) return; say({ calypso: 'log', text: 'page not loaded: ' + what }); if (tries++ < 3) setTimeout(() => win.loadURL(home + '/index.html'), 1000); });
  win.loadURL(m.url);
}

async function hear(m) {
  switch (m.do) {
    case 'open': open(m); break;
    case 'minimize': win && win.minimize(); break;
    case 'maximize': win && (win.isMaximized() ? win.unmaximize() : win.maximize()); break;
    case 'front': if (win) { if (win.isMinimized()) win.restore(); win.show(); win.focus(); } break;
    case 'restore': if (win && win.isMinimized()) { win.restore(); win.focus(); } break;
    case 'copy': { const p = nativeImage.createFromPath(m.path); if (!p.isEmpty()) clipboard.writeImage(p); break; }
    case 'ask': {
      const o = { title: m.title, filters: m.filters, defaultPath: m.save ? m.name : undefined, properties: m.save ? ['showOverwriteConfirmation'] : [m.folder ? 'openDirectory' : 'openFile'] };
      const r = m.save ? await dialog.showSaveDialog(win, o) : await dialog.showOpenDialog(win, o);
      let path = r.canceled ? '' : m.save ? r.filePath : r.filePaths[0];
      const e = m.save && path && m.filters[0] && m.filters[0].extensions[0]; if (e && e !== '*' && !path.toLowerCase().endsWith('.' + e)) path += '.' + e;
      say({ calypso: 'answer', id: m.id, path }); break;
    }
    case 'quit': leaving = true; app.quit(); break;
  }
}

app.on('window-all-closed', () => app.quit());
app.whenReady().then(() => {
  let rest = '';
  process.stdin.on('data', d => { rest += d; for (let i; (i = rest.indexOf('\n')) >= 0;) { const l = rest.slice(0, i); rest = rest.slice(i + 1); if (l.trim()) hear(JSON.parse(l)).catch(e => say({ calypso: 'log', text: String(e) })); } });
  process.stdin.on('end', () => { leaving = true; app.quit(); });                                    // the launcher is gone
});

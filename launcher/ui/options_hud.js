/* The page HUD: how large the HUD of a match is, how far it stands from the edges, and the performance display, named as in
   the game's own PC SETTINGS. The box at the right has a drawing of the screen the way the rows are set. Loaded before app.js;
   what it uses of app.js is looked up when the page is drawn. */
'use strict';

const HudPages = (() => {
  /* ---- where everything stands: the rule of twistedmetal\src\tm_hud_layout.cpp for one player. Units: 720 = the height of the screen, x from the
     left edge of its middle 16:9. The parts as the game has them, each with the corner it goes with (BC, LM: between two corners). */
  const PARTS = {
    radar: ['TL', [19.5, 25.6, 170, 176]], timer: ['BL', [27, 595, 115, 628]], abilities: ['BL', [24, 630, 108, 709]], gun: ['BL', [122, 668, 207, 700]],
    bars: ['BR', [1053, 650, 1246, 692]], weapons: ['BC', [313, 621, 923, 717]], list: ['LM', [19.2, 354, 204, 480]] };
  const GAP = 4, EDGE = 8, W = 1280, H = 720;
  const names = c => Object.keys(PARTS).filter(n => PARTS[n][0] === c);
  const hits = (a, b, gap) => a[0] < b[2] + gap && a[2] > b[0] - gap && a[1] < b[3] + gap && a[3] > b[1] - gap;
  /* how far a side goes in, or out (below 0; -100: to the edge). free: what the game leaves there, beyond: the screen beside the middle 16:9 */
  const shift = (v, span, free, beyond) => v >= 0 ? v / 100 * span : -Math.min(v <= -100 ? 1e9 : -v / 100 * span, beyond + Math.max(0, free - EDGE));

  function places(set, beyond) {
    const box = {}, at = {}, s0 = set.size / 100, own = { TR: [1254, 60, 1254, 60] };
    for (const [c, b] of Object.values(PARTS)) own[c] = own[c] ? [0, 1, 2, 3].map(i => (i < 2 ? Math.min : Math.max)(own[c][i], b[i])) : b;
    const left = u => shift(set.sides, W, u[0], beyond), right = u => -shift(set.sides, W, W - u[2], beyond), top = u => shift(set.tb, H, u[1], 0), bottom = u => -shift(set.tb, H, H - u[3], 0);
    const put = (c, s, ax, ay, dx, dy) => {
      const t = at[c] = { s, x: ax * (1 - s) + dx, y: ay * (1 - s) + dy };
      for (const n of names(c)) box[n] = PARTS[n][1].map((v, i) => s * v + (i % 2 ? t.y : t.x));
    };
    /* the two corners of a side never meet */
    for (const [a, b, side, x] of [['TL', 'BL', left, 0], ['TR', 'BR', right, 2]]) {
      const ua = own[a], ub = own[b], da = top(ua), db = bottom(ub), s = Math.min(s0, (ub[3] + db - ua[1] - da - GAP) / (ua[3] - ua[1] + ub[3] - ub[1]));
      put(a, s, ua[x], ua[1], side(ua), da); put(b, s, ub[x], ub[3], side(ub), db);
    }
    { /* the weapons fit beside every part of the two corners, or under it, whichever leaves more */
      const u = own.BC, d = bottom(u), m = W / 2, under = b => (u[3] + d - b[3] - GAP) / (u[3] - u[1]);
      let s = Math.min(s0, (m - GAP + beyond) / (m - u[0]), (W - GAP + beyond - m) / (u[2] - m));
      for (const n of names('BL')) s = Math.min(s, Math.max(under(box[n]), (m - box[n][2] - Math.min(GAP, u[0] - PARTS[n][1][2])) / (m - u[0])));
      for (const n of names('BR')) s = Math.min(s, Math.max(under(box[n]), (box[n][0] - Math.min(GAP, PARTS[n][1][0] - u[2]) - m) / (u[2] - m)));
      put('BC', s, m, u[3], 0, d);
    }
    { /* the list is as high as there is room */
      const u = own.LM, d = left(u), h = u[3] - u[1], x0 = u[0] + d, x1 = x0 + (u[2] - u[0]) * s0, near = c => names(c).filter(n => box[n][0] < x1 && box[n][2] > x0);
      const a = Math.max(GAP, ...near('TL').map(n => box[n][3] + Math.min(GAP, u[1] - PARTS[n][1][3])));
      const b = Math.min(H - GAP, ...[...near('BL'), ...near('BC')].map(n => box[n][1] - Math.min(GAP, PARTS[n][1][1] - u[3])));
      const s = Math.min(s0, (b - a) / h), mid = Math.min(Math.max((u[1] + u[3]) / 2, a + h * s / 2), b - h * s / 2);
      put('LM', s, u[0], (u[1] + u[3]) / 2, d, mid - (u[1] + u[3]) / 2);
    }
    return { box, at };
  }

  /* the performance display: its size and distance from the HUD; how far from the edges it stands, in line with the game's own parts */
  const SHOWN = { fps: [66, 17, 2.6], lows: [156, 17, 2.6], full: [216, 156, 6] }, LESS = { full: 'lows', lows: 'fps' };
  const AWAY = { 'top left': [19.5, 25.6], 'top right': [34, 25.6], 'bottom left': [27, 28], 'bottom right': [34, 28] };
  /* the free place nearest to its corner; where there is no room for one, the next smaller one */
  function display(mode, corner, set, boxes, wide) {
    const R = corner.endsWith('right'), B = corner.startsWith('bottom'), away = (v, own, span) => v <= -100 ? Math.min(own, 8) : own + Math.max(0, v) / 100 * span;
    for (let m = mode; SHOWN[m]; m = LESS[m]) {
      const [w, h, gap] = SHOWN[m], line = m !== 'full', mx = away(set.sides, AWAY[corner][0], W), my = Math.max(away(set.tb, AWAY[corner][1], H), B && line ? 26 : 0);
      const X = R ? wide - mx - w : mx, Y = B ? H - my - h : my, xs = [X], ys = [Y];
      const free = (x, y) => x >= 2 && y >= 2 && x + w <= wide - 2 && y + h <= H - (line ? 26 : 2) && (B ? y + h / 2 >= H / 2 : y + h / 2 <= H / 2) && (R ? x >= wide * .6 : x + w <= wide * .4)
        && !boxes.some(b => hits([x, y, x + w, y + h], b, gap - .01));
      for (const b of boxes) { if (!line) xs.push(R ? b[0] - gap - w : b[2] + gap); ys.push(b[1] - gap - h, b[3] + gap); }
      let best = null;
      for (const x of xs) for (const y of ys) {
        if (!free(x, y)) continue;
        const cost = Math.abs(x - X) + .3 * Math.abs(y - Y) + (y !== Y ? 4 : 0);
        if (!best || cost < best.cost - .01) best = { x, y, cost };
      }
      if (!best) continue;
      /* a part right over or under it: in line with that part's outer edge */
      let x0 = best.x, close = 30;
      for (const b of boxes) {
        if (b[0] >= best.x + w || b[2] <= best.x || (b[1] > best.y ? b[1] - best.y - h : best.y - b[3]) > 30) continue;
        const x = R ? b[2] - w : b[0], d = Math.abs(x - best.x);
        if (d < close && free(x, best.y)) { close = d; x0 = x; }
      }
      return { mode: m, x: x0, y: best.y, w, h };
    }
    return null;
  }

  /* ---- the drawing: an evening in the first arena, the parts as plain shapes in the HUD's own colours */
  const BONE = '#c9bba0', LIT = '#f4ede4';
  function sketch(cv, width, set, mode, corner, wide) {
    const f = width / wide, k = 2 * Math.max(1, devicePixelRatio || 1), m = wide / 2, c = cv.getContext('2d');
    cv.width = Math.round(width * k); cv.height = Math.round(H * f * k); cv.style.width = width + 'px'; cv.style.height = H * f + 'px';
    c.setTransform(f * k, 0, 0, f * k, 0, 0);
    const poly = (col, ...p) => { c.fillStyle = col; c.beginPath(); for (let i = 0; i < p.length; i += 2) c.lineTo(p[i], p[i + 1]); c.closePath(); c.fill(); };
    const land = (col, ...p) => poly(col, ...p.map((v, i) => i % 2 ? v : m + v)), box = (col, x, y, w, h) => { c.fillStyle = col; c.fillRect(x, y, w, h); }, rim = (col, x, y, w, h, t) => { c.strokeStyle = col; c.lineWidth = t; c.strokeRect(x, y, w, h); };
    const fade = (y0, y1, ...stops) => { const g = c.createLinearGradient(0, y0, 0, y1); for (const [at, col] of stops) g.addColorStop(at, col); box(g, 0, y0, wide, y1 - y0); };
    const text = (s, x, y, size, col, align = 'left', weight = 600) => { c.font = `${weight} ${size}px Bahnschrift, "Segoe UI", sans-serif`; c.fontStretch = 'condensed'; c.textAlign = align; c.textBaseline = 'middle'; c.fillStyle = col; c.fillText(s, x, y); };

    fade(0, 412, [0, '#170807'], [.5, '#4a150c'], [.86, '#9c3a15'], [1, '#c8611f']); fade(405, 720, [0, '#2a150d'], [.3, '#1a0e0a'], [1, '#0b0605']);
    land('#5c2010', -m, 392, -520, 348, -330, 372, -150, 338, 40, 374, 260, 346, 470, 366, m, 332, m, 412, -m, 412);
    for (const [x, h] of [[-455, 190], [-372, 150], [365, 170], [452, 214]]) {
      const y = 392 - h; land('#34120a', x - 1.6, y, x + 1.6, y, x + 3.4, 392, x - 3.4, 392);
      for (let i = 0; i < 3; i++) { const a = x * .013 + i * 2.0944, p = (u, v) => [x + u * Math.cos(a) - v * Math.sin(a), y + u * Math.sin(a) + v * Math.cos(a)]; land('#34120a', ...p(-2.4, 0), ...p(3.6, -14), ...p(.6, -h * .4)); }
    }
    for (const [x, w, h, roof] of [[-m, m - 505, 70], [-560, 128, 62, 1], [-405, 96, 44], [-292, 118, 56, 1], [180, 104, 52, 1], [300, 150, 40], [470, 122, 66, 1], [610, m - 600, 52]]) {
      box('#120806', m + x, 412 - h, w, h + 4); if (roof) land('#120806', x - 9, 413 - h, x + w / 2, 382 - h, x + w + 9, 413 - h);
    }
    land('#231610', -26, 410, 26, 410, 520, 720, -520, 720);
    for (const [y, h, w] of [[424, 7, 2.6], [444, 11, 4], [474, 18, 6.4], [520, 30, 10]]) land('#7a5a34', -w / 2, y, w / 2, y, w * .66, y + h, -w * .66, y + h);
    /* the truck from behind */
    land('#070404', -150, 700, -146, 640, -122, 622, -118, 356, -104, 336, 104, 336, 118, 356, 122, 622, 146, 640, 150, 700); box('#070404', m - 128, 672, 58, 48); box('#070404', m + 70, 672, 58, 48);
    land('#070404', -58, 338, -66, 296, -44, 306, -52, 262, -22, 288, -14, 240, 8, 282, 30, 250, 28, 290, 56, 268, 44, 306, 66, 298, 58, 338); box('#1c0f0b', m - 92, 392, 86, 94); box('#1c0f0b', m + 6, 392, 86, 94);
    for (const x of [-110, 94]) { box('#d8301c', m + x, 566, 16, 22); box('#d8301c', m + x, 594, 16, 16); }

    const X = m - W / 2, pl = places(set, X), of = n => { const b = pl.box[n]; return [b[0] + X, b[1], b[2] - b[0], b[3] - b[1]]; }, size = q => pl.at[q].s;
    { const [x, y, w, h] = of('radar'), s = size('TL'); box('#0c0f11', x, y, w, h); poly('#51565a', x + w * .69, y, x + w * .76, y, x + w * .7, y + h * .5, x + w * .69, y + h, x + w * .62, y + h, x + w * .63, y + h * .5); rim(BONE, x, y, w, h, 4 * s);
      poly('#fff', x + w / 2, y + h / 2 - 15 * s, x + w / 2 + 9 * s, y + h / 2 + 13 * s, x + w / 2 - 9 * s, y + h / 2 + 13 * s); }
    const s = size('BL');
    { const [x, y, w, h] = of('timer'); box('#0a0a0a', x, y, w, h); rim('#8f8371', x, y, w, h, 3 * s); text('03:00', x + w / 2, y + h / 2 + s, 30 * s, '#f2a116', 'center', 700); }
    { const [x, y] = of('abilities');
      for (const [a, b] of [[41, 14], [16, 43], [66, 43]]) for (const g of [1, .78]) { const u = x + a * s, v = y + b * s, q = g * s; poly(g === 1 ? '#a9b9c4' : '#1667b3', u - 15 * q, v - 13 * q, u + 15 * q, v - 13 * q, u + 15 * q, v + 7 * q, u, v + 18 * q, u - 15 * q, v + 7 * q); }
      box('#10181f', x + 2 * s, y + 68 * s, 80 * s, 9 * s); box('#2e9bf0', x + 2 * s, y + 68 * s, 57 * s, 9 * s); }
    { const [x, y, w, h] = of('gun'), a = w / 93, b = h / 38; for (const [u, v, q, r] of [[2, 9, 5, 14], [7, 11, 46, 10], [53, 13, 36, 5], [72, 10, 4, 11], [24, 6, 16, 5]]) box('#d8d4cc', x + u * a, y + v * b, q * a, r * b);
      poly('#d8d4cc', x + 18 * a, y + 21 * b, x + 29 * a, y + 21 * b, x + 25 * a, y + 35 * b, x + 15 * a, y + 35 * b); }
    { const t = pl.at.BC, weapon = (u, v, q, r, col, a) => { const x = X + t.s * u + t.x, y = t.s * v + t.y, w = q * t.s, h = r * t.s; c.globalAlpha = a; poly(col, x + w / 2, y, x + w, y + w * .75, x + w, y + h, x, y + h, x, y + w * .75); c.globalAlpha = 1; };
      for (const u of [404, 451, 498, 545, 592, 793, 840, 887]) weapon(u, 664, 13, 32, '#bebebe', .42);
      weapon(746, 664, 13, 32, '#d68c52', .8); weapon(694, 634, 22, 66, '#8c62d8', 1); weapon(698, 641, 14, 55, '#d9d2ea', 1); }
    { const [x, y, w] = of('bars'), q = size('BR'); box('#0b0b0b', x, y, w, 21 * q); box('#0b0b0b', x, y + 29 * q, w, 13 * q); box('#22c531', x + 4 * q, y + 4 * q, w - 26 * q, 13 * q); box('#d9c417', x + 4 * q, y + 32 * q, w - 26 * q, 7 * q);
      rim('#8f8371', x, y, w, 21 * q, 2 * q); rim('#8f8371', x, y + 29 * q, w, 13 * q, 2 * q); }
    { const t = pl.at.LM; text('Opponents: 6', X + t.s * 20 + t.x, t.s * 377 + t.y, 25 * t.s, BONE); }

    const p = display(mode, corner, set, Object.values(pl.box).map(b => [b[0] + X, b[1], b[2] + X, b[3]]), wide);
    if (!p) return;
    const r = p.x + p.w;
    if (p.mode !== 'full') {
      text('FPS', p.x, p.y + 10, 15, BONE); text('120', p.mode === 'fps' ? r : p.x + 66, p.y + 9.5, 23, LIT, 'right', 700);
      if (p.mode === 'lows') { text('1% LOW', r - 42, p.y + 10, 15, BONE, 'right'); text('98', r, p.y + 9.5, 23, LIT, 'right', 700); }
      return;
    }
    box('rgba(0, 0, 0, .92)', p.x, p.y, p.w, p.h); rim('#8a0d16', p.x, p.y + 27, p.w, p.h - 28, 1.9);
    text('FPS', p.x + 11, p.y + 15, 15, BONE); text('120', p.x + 66, p.y + 14, 22, LIT, 'right', 700); text('1% LOW', r - 46, p.y + 15, 15, BONE, 'right'); text('98', r - 11, p.y + 14, 22, LIT, 'right', 700);
    c.strokeStyle = LIT; c.lineWidth = 1.6; c.beginPath();
    for (let i = 0, q = 7; i <= 34; i++) { q = (Math.imul(q, 1664525) + 1013904223) >>> 0; c.lineTo(p.x + 11 + 5 * i, p.y + 58 - (q >>> 8 & 255) / 128 - (i === 10 ? 15 : i === 26 ? 8 : 0)); }
    c.stroke();
    [['Processor', '34%'], ['Graphics card', '72%'], ['Game memory', '2.8 GB'], ['Card memory', '3.1 GB'], ['Resolution', res(S.settings.scale)]].forEach(([n, v], i) => {
      text(n.toUpperCase(), p.x + 11, p.y + 80.5 + 16 * i, 15.5, BONE); text(v, r - 11, p.y + 80.5 + 16 * i, 15.5, LIT, 'right'); });
  }

  /* ---- the page */
  /* the shape of the screen, or of the window, or the one chosen on the Display page; the HUD of a narrower one is that of 16:9 */
  function wideNow() {
    const v = S.settings.wide, s = S.settings.fullscreen ? screenNow() : null, own = s ? [s.w, s.h] : String(S.settings.windowSize).split('x').map(Number);
    const [a, b] = v === 'auto' ? own : v === 'off' ? [] : String(v).split(':').map(Number);
    return H * clamp(a / (b || 1) || 0, 16 / 9, 3.6);
  }
  function draw(pic) {
    let cv = pic.querySelector('canvas');
    if (!cv) { cv = document.createElement('canvas'); pic.append(cv); }
    const s = S.settings; sketch(cv, 440, { size: +s.hudSize, sides: +s.hudSides, tb: +s.hudTopBottom }, s.perfDisplay, s.perfPlace, wideNow());
  }
  const about = (t, p, note) => () => ({ t, p: [typeof p === 'function' ? p() : p], note, draw });

  /* the game offers n% out too, where its screen has room for it */
  const distances = key => () => {
    const v = +S.settings[key], l = [[-100, 'To the edge'], [0, 'Standard'], ...Array.from({ length: 15 }, (_, i) => [i + 1, `${i + 1}% in`])];
    if (v < 0 && v > -100) l.splice(1, 0, [v, `${-v}% out`]);
    return l;
  };
  const DISPLAY_HELP = {
    off: () => `Frames a second in a corner of the screen.${S.settings.perfKey === 'off' ? '' : ` ${S.settings.perfKey} switches it at any time.`}`,
    fps: () => 'FPS: how many frames a second are shown.',
    lows: () => '1% low: the frame rate in the slowest hundredth of the last minute.',
    full: () => 'Also the last 4 seconds, load and memory. A line marked red is what holds the frame rate back.',
  };
  /* only keys that do nothing else (page Controls); one that was given away later stays, with a word about it */
  const keyTaken = k => inputCfg().keys.some(x => x.key === k);
  const keyOptions = () => ['off', ...Array.from({ length: 10 }, (_, i) => 'F' + (i + 1))].filter(k => k === S.settings.perfKey || !keyTaken(k)).map(k => [k, k === 'off' ? 'Off' : k]);

  return { hud: { title: 'Settings', rows: () => [
    { type: 'head', label: 'HUD' },
    { type: 'choice', key: 'hudSize', label: 'HUD size', options: Array.from({ length: 13 }, (_, i) => [70 + 5 * i, `${70 + 5 * i}%`]),
      help: about('HUD size', 'How large the parts of the HUD are. 100% is the size the game gives them.', 'With three or four players it is at most 100%.') },
    { type: 'choice', key: 'hudSides', label: 'Left and right', options: distances('hudSides'),
      help: about('Left and right', 'Moves the left and right parts of the HUD in from the edges of the screen, or out to them.', 'On a wide screen: Standard is the middle of the screen, To the edge its real edge.') },
    { type: 'choice', key: 'hudTopBottom', label: 'Top and bottom', options: distances('hudTopBottom'),
      help: about('Top and bottom', 'Moves the upper and lower parts of the HUD in from the edges of the screen, or out to them.') },
    { type: 'head', label: 'Performance' },
    { type: 'choice', key: 'perfDisplay', label: 'Performance display', options: [['off', 'Off'], ['fps', 'FPS'], ['lows', 'FPS + lows'], ['full', 'Full']],
      help: about('Performance display', () => DISPLAY_HELP[S.settings.perfDisplay]()) },
    { type: 'choice', key: 'perfPlace', label: 'Performance corner', options: ['top right', 'top left', 'bottom left', 'bottom right'].map(x => [x, x[0].toUpperCase() + x.slice(1)]), dim: () => S.settings.perfDisplay === 'off',
      help: about('Performance corner', 'The corner the performance display stands in. It keeps clear of the HUD.') },
    { type: 'choice', key: 'perfKey', label: 'Performance key', options: keyOptions, note: () => keyTaken(S.settings.perfKey) ? 'in use' : '',
      help: about('Performance key', 'The key that switches the performance display: off, FPS, FPS + lows, full.', 'Only keys that do nothing else (page Controls).') },
  ] }, places, display };
})();

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* How the picture is made: the four cards of the Display page and the pages HDR, Graphics and Effects, named and divided as
   in the game's own PC SETTINGS. Loaded before app.js, which puts PicturePages into its PAGES; what this file uses of app.js
   (S, res, onOff ...) is looked up when a page is drawn. */
'use strict';

/* ---- the presets. calypso_pc.exe knows them and which of them suits this PC (S.state.pc; the table: twistedmetal\src\tm_presets.h).
   Without its answer there are no cards and no Preset row. A preset is kept nowhere: it is the set whose values are in place. */
const PRESET_TEXT = {
  low: ['Low', 'no graphics card', 'The game\u2019s own size and less work: for a PC without a graphics card of its own.'],
  medium: ['Medium', 'for 1080p screens', 'The full picture of a screen with 1080 lines, an ultrawide one too, with every effect the game was made with.'],
  high: ['High', 'for 1440p screens', 'The full picture of a screen with 1440 lines, an ultrawide one too, with every effect the game was made with.'],
  ultra: ['Ultra', 'for 4K, fastest cards', 'The full picture of a 3840 \u00d7 2160 screen, for the fastest graphics cards.'],
};
const presets = () => (S.state && S.state.pc && S.state.pc.sets) || [];
const bestPreset = () => S.state.pc.best;
const presetKeys = set => Object.keys(set).filter(k => k !== 'id');
const presetNow = () => { const p = presets().find(p => presetKeys(p).every(k => String(S.settings[k]) === String(p[k]))); return p ? p.id : 'custom'; };
/* Custom stands beside the best one: one step back is right */
function presetOptions() {
  const o = presets().map(p => [p.id, PRESET_TEXT[p.id][0]]);
  if (presetNow() === 'custom') o.splice(o.findIndex(x => x[0] === bestPreset()) + 1, 0, ['custom', 'Custom']);
  return o;
}
function setPreset(id) { const p = presets().find(x => x.id === id); if (p) for (const k of presetKeys(p)) setSetting(k, p[k]); }
/* 6x is 8K: only for a card with 8 GB or more of its own */
const bigCard = () => { const c = (S.state.pc || {}).card; return !!c && !c.shared && c.memory >= 7500 * picAcross() / 1280; };
const filterText = n => +n ? `${+n}x` : 'Original';

/* the card and the screen this is about: 'GeForce RTX 4070 SUPER, 2560 x 1440 at 165 Hz' */
function thisPc() {
  const name = String((S.state.pc.card || {}).name || '').replace(/\((R|TM)\)/g, '').replace(/^(NVIDIA|AMD) /, '');
  const s = screenNow();      // options_display.js
  return [name, s ? `${s.w} \u00d7 ${s.h}${s.hz > 1 ? ` at ${s.hz} Hz` : ''}` : ''].filter(Boolean).join(', ');
}
function presetHelp() {
  const id = presetNow(), s = S.settings, best = bestPreset(), t = PRESET_TEXT[id];
  const table = [['Resolution', `${+s.scale}x \u00b7 ${res(s.scale)}`], ['Texture filtering', filterText(s.aniso)], ['Ambient occlusion', s.ao ? 'On' : 'Off'], ['Motion blur', s.mblur ? 'On' : 'Off']];
  return { t: t ? t[0] : 'Custom', p: [t ? t[2] : 'Your own choice of these four.'],
    html: `<table>${table.map(([n, v]) => `<tr><td>${n}</td><td>${esc(v)}</td></tr>`).join('')}</table><p>${id === best ? '<span class="tick">\u2713</span>' : ''}Best for this PC: ${id === best ? '' : PRESET_TEXT[best][0]}<br>${esc(thisPc())}</p>`,
    note: id === 'custom' ? '' : 'Change one of these yourself and it says Custom.' };
}
const presetRow = extra => ({ type: 'choice', label: 'Preset', options: presetOptions, get: presetNow, set: setPreset, hidden: () => !presets().length,
  note: () => presetNow() === bestPreset() ? 'best for this PC' : '', help: presetHelp, ...extra });

/* the same row as four cards. A card is an arrow with as many steps as it is away (.ar with data-step, app.js) */
function presetCards(i, sel) {
  const o = presetOptions(), at = o.findIndex(x => x[0] === presetNow());
  return `<div class="row presets${sel ? ' sel' : ''}" data-i="${i}">` + presets().map(p => {
    const [name, fits] = PRESET_TEXT[p.id], best = p.id === bestPreset(), n = o.findIndex(x => x[0] === p.id);
    return `<div class="pc ar${n === at ? ' on' : ''}" data-step="${n - at}"><b>${name}</b><span>${+p.scale}x \u00b7 ${res(p.scale)}</span><small>${best ? 'best for this PC' : fits}</small>${best ? '<i>\u2713</i>' : ''}</div>`;
  }).join('') + '</div>';
}
/* the first rows of the Display page */
const pictureCards = () => [{ type: 'head', label: 'Picture quality', hidden: () => !presets().length }, presetRow({ draw: presetCards })];

/* HDR. The switch in Windows is the player's: the page says how it stands on the game's screen (calypso_pc.exe) and what it would take.
   The rows can be set all the same: what counts is how it stands when the game runs. */
const hdrScreen = () => (screenNow() || {}).hdr;      // options_display.js; without an answer: undefined
const hdrWhy = () => {
  const h = hdrScreen();
  return h && !h.can ? 'This screen cannot show HDR.' : h && !h.on ? 'HDR is switched off in Windows.' : S.settings.hdr === 'off' ? 'Needs HDR output.' : '';
};
const hdrDim = () => !!hdrWhy();
function hdrHelp() {
  const h = hdrScreen(), s = screenNow(), scrgb = S.settings.hdr === 'scrgb';
  const rows = h ? [[s.name, h.on ? 'HDR is on' : h.can ? 'HDR is off in Windows' : 'cannot show HDR'], ...(h.can && h.peak >= 200 && h.peak <= 2000 ? [['Brightest', `${Math.round(h.peak)} nits`]] : [])] : [];
  return { t: 'HDR output', p: ['Brighter fire, lamps and explosions on a screen that can show them.', scrgb ? 'scRGB: the same picture, sent another way. For a screen or a recording program that HDR10 does not suit.' : 'HDR10 is right for nearly every screen.',
      h && h.can && !h.on ? 'Switch it on in Windows: Settings, System, Display, HDR. Or press Windows + Alt + B.' : ''].filter(Boolean),
    html: rows.length ? `<table>${rows.map(([n, v]) => `<tr><td>${esc(n)}</td><td>${esc(v)}</td></tr>`).join('')}</table>` : '',
    note: h && !h.can ? 'Without HDR the game looks the way it always did.' : 'In the game, PC SETTINGS, HDR has CALIBRATE: four short steps to the right values for your screen.' };
}
/* 0 = what the screen says it can do, and so is 600, which older files all have (a chosen 600 is kept as 601). The same steps as in the game. */
const ownPeak = () => { const p = Math.round((hdrScreen() || {}).peak || 0); return p > 0 ? clamp(p, 200, 2000) : 600; };
const peakAt = () => { const n = +S.settings.hdrPeak; return n === 601 ? 600 : n < 200 || n > 2000 || n === 600 ? ownPeak() : n; };
function peakSteps() {
  const l = new Set([ownPeak(), peakAt()]);
  for (let p = 200; p <= 2000; p += p < 600 ? 20 : p < 1000 ? 50 : 100) l.add(p);
  return [...l].sort((a, b) => a - b);
}
function setPeak(x, delay) {
  const p = peakSteps().reduce((a, b) => Math.abs(b - x) < Math.abs(a - x) ? b : a);
  setSetting('hdrPeak', p === ownPeak() ? 0 : p === 600 ? 601 : p, delay);
}
const signed = n => (n > 0 ? '+' : '') + n;
const hdrRowHelp = (t, p, note) => () => ({ t, p: [p, hdrWhy()].filter(Boolean), note });

/* Upscaling: the same choices and texts as in the game (tm_rows_picture.cpp). What a library answered on this PC stands in cache\\upscaler\\status.txt
   (Bridge: state.upscalers); before the first answer only the card's name is known. */
const UPSCALERS = [['off', 'Off', 'The scene is drawn at your Resolution. Anti-aliasing smooths the edges.'],
  ['fsr', 'AMD FSR', 'AMD FSR: calm edges on every graphics card. More frames only for a slow card at Resolution 3x, not at 2x.'],
  ['xess', 'Intel XeSS', 'Intel XeSS: calm edges, not more frames at Resolution 2x. Best on Intel cards.'],
  ['fsr1', 'AMD FSR 1 (fast)', 'Costs almost nothing. For weak graphics cards: set Resolution below your screen\u2019s.']];
const UPSCALE_STEPS = true;       // rsx_upscale_step (rsx_upscale.c) offers more than native
const upscales = () => ['fsr', 'xess'].includes(S.settings.upscaler);
const upscalersHere = () => UPSCALERS.filter(u => !['fsr', 'xess'].includes(u[0]) || !S.state.ships || S.state.ships.includes(u[0]));      // a maker's file may not have come along (Bridge.cs, Ships)
const upscalerSaid = () => S.state.upscalers || {};
function upscalerWhy(v) {
  if (v === 'off' || v === 'fsr1') return '';
  const said = upscalerSaid()[v];
  if (said) return said === 'yes' ? '' : said.replace(/^no\s+/, '').replace(/\.$/, '').toLowerCase().replace(/fsr/g, 'FSR').replace(/xess/g, 'XeSS').replace(/windows/g, 'Windows');
  return '';
}
/* The switch DLSS on the page Evil HD, under Evil HD (in the game: PC SETTINGS, GRAPHICS, under EVIL HD). While it is on, Upscaling, its quality and Anti-aliasing rest;
   where it cannot run it says why, and they count. */
function dlssWhy() {      // '' = it runs, or nobody knows better yet
  const said = upscalerSaid().dlss, card = ((S.state.pc || {}).card || {}).name;
  if (S.state.ships && !S.state.ships.includes('dlss')) return 'The DLSS file is missing.';
  if (card && !/RTX/.test(card)) return 'DLSS needs an NVIDIA GeForce RTX card.';
  return said && said !== 'yes' ? said.replace(/^no\s+/, '').replace(/^Needs /, 'DLSS needs ') : '';
}
const dlssHere = () => !!(S.state || {}).dlss;      // (the page is drawn once before the launcher has said anything)
const dlssDoes = () => !!S.settings.dlss && dlssHere() && !dlssWhy();
const dlssRows = () => !dlssHere() ? [] : [
  { type: 'choice', key: 'dlss', label: 'DLSS', own: true, options: onOff, dim: () => !!dlssWhy(), note: () => dlssWhy() ? 'not on this PC' : '',
    help: () => ({ t: 'NVIDIA DLSS', p: ['Calm edges and fine detail while you drive, with Evil HD and without it. Needs a GeForce RTX card.', dlssWhy() || 'Upscaling and Anti-aliasing rest while it is on.', 'In the game: PC Settings, Graphics. There it changes at once.'],
      note: 'NVIDIA\u2019s part may report to NVIDIA by itself: name of the program, graphics card, driver and Windows version.' }) },
  { type: 'text', warn: true, hidden: () => !S.settings.dlss || !dlssWhy(), html: () => dlssWhy() + ' The picture is the one without DLSS.' },
  ...dlss5Rows(),
];
/* DLSS 5, under DLSS: works from Calypso's folder wrapper with a file that every player brings himself (Services\Wrapper.cs). Without the file it cannot be switched on. */
const dlss5 = () => (S.state || {}).dlss5 || {};
const DLSS5_FILE = 'nvngx_dlssnr.dll';
function dlss5Why() {      // '' = it can be on
  const d = dlss5(), from = d.at ? `Calypso\u2019s folder ${d.at}` : 'Calypso\u2019s main folder';
  const gone = d.gone || [], lost = gone.length === 1 ? `${gone[0]} is gone or damaged. A virus scanner may have taken it away.` : `${gone.length} files of DLSS 5 are gone or damaged. A virus scanner may have taken them away.`;
  return dlssWhy() || (gone.length ? lost + ' Start Calypso-Setup.exe once more, or unzip Calypso again over this folder.' : d.file === 'missing' ? `${DLSS5_FILE} is missing. Put it into Calypso\u2019s folder wrapper.` : d.file === 'elsewhere' ? `${DLSS5_FILE} is in the wrong folder (${from}). Move it into the folder wrapper.` :
    d.other ? 'The ReShade64.dll in the folder wrapper is not Calypso\u2019s. Delete it, then Calypso puts its own there.' : '');
}
const dlss5Rows = () => !dlss5().here ? [] : [
  { type: 'choice', key: 'dlss5', label: 'DLSS 5', own: true, options: onOff, dim: () => !!dlss5Why(), note: () => dlssWhy() ? 'not on this PC' : '',
    set: v => { if (v && dlss5Why()) { toast(dlss5Why(), true); refreshState(); } else setSetting('dlss5', v); },
    help: () => ({ t: 'DLSS 5', p: ['More lifelike light and materials. DLSS goes on with it.', `You need the file ${DLSS5_FILE}. It does not come with Calypso.`, 'It counts from the next start of the game. There, Alt + F11 opens its own menu.'],
      note: 'The online server sees it as a changed file.' }) },
  { type: 'act', label: 'DLSS 5 file', button: 'Open folder', own: true, note: () => ({ found: 'found', elsewhere: 'in the wrong folder' })[dlss5().file] || 'missing', run: () => openFolder('wrapper'),
    help: () => ({ t: 'DLSS 5 file', p: [dlss5().file === 'found' ? `${DLSS5_FILE} is where it belongs.` : `Put ${DLSS5_FILE} into the folder that opens. Then come back here: Calypso looks again by itself.`], note: 'Updates and repairs leave your file and your settings there alone.' }) },
  { type: 'text', warn: true, hidden: () => !!dlssWhy() || !dlss5Why(), html: () => dlss5Why() + (S.settings.dlss5 ? ' Until then the game starts without it.' : '') },
];
function upscaleSteps() {      // rsx_upscale_step (rsx_upscale.c); q: quarters of 1280 x 720
  const q = Math.round(+S.settings.scale * 4), a = Math.floor((q * 2 + 2) / 3), c = Math.floor((q + 1) / 2), b = Math.floor((q * 20 + 17) / 34);
  const l = [['native', 'Native', q]];
  if (a >= 2 && a < q) l.push(['quality', 'Quality', a]);
  if (b > c && b < a) l.push(['balanced', 'Balanced', b]);
  if (c >= 2 && c < a) l.push(['performance', 'Performance', c]);
  return l;
}

const upscaleStep = () => upscaleSteps().some(([v]) => v === S.settings.upscaleQuality) ? S.settings.upscaleQuality : 'native';      // no such step at this Resolution: the game draws native too

const PicturePages = {
  hdr: { title: 'Settings', rows: () => [
    { type: 'head', label: 'HDR' },
    { type: 'choice', key: 'hdr', label: 'HDR output', options: [['off', 'Off'], ['hdr10', 'HDR10'], ['scrgb', 'scRGB']], note: () => { const h = hdrScreen(); return h && !h.can ? 'not with this screen' : h && !h.on ? 'off in Windows' : ''; }, help: hdrHelp },
    { type: 'range', key: 'hdrPaper', label: 'HDR white', min: 80, max: 500, step: 10, fmt: v => v + ' nits', dim: hdrDim,
      help: hdrRowHelp('HDR white', 'How bright white letters are, in the menus and in the HUD.', 'Default 200 nits. In a dark room about 120, by daylight about 250.') },
    { type: 'range', label: 'HDR peak', min: 200, max: 2000, step: 1, next: d => { const l = peakSteps(); return l[clamp(l.indexOf(peakAt()) + d, 0, l.length - 1)]; }, get: peakAt, set: setPeak, fmt: v => v + ' nits', dim: hdrDim,
      help: () => hdrRowHelp('HDR peak', 'The brightest your screen can show.', (hdrScreen() || {}).peak > 0 ? `Your screen says ${Math.round(hdrScreen().peak)} nits.` : 'Default 600 nits: your screen does not say how bright it gets.')() },
    { type: 'range', key: 'hdrDark', label: 'Dark parts', min: -5, max: 5, step: 1, fmt: signed, dim: hdrDim,
      help: hdrRowHelp('Dark parts', 'Lifts or lowers the darkest parts.', 'Default 0. Higher: more to see in the dark corners of an arena. Lower: deeper black.') },
    { type: 'choice', key: 'hdrMiddle', label: 'Middle tones', options: [['auto', 'Automatic'], ...[-5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5].map(n => [String(n), signed(n)])], dim: hdrDim,
      help: hdrRowHelp('Middle tones', 'How bright the game is between dark and white.', 'Automatic: it follows HDR white, half as much.') },
    { type: 'range', key: 'hdrHighlights', label: 'Highlights', min: 0, max: 150, step: 10, fmt: v => v + '%', dim: hdrDim,
      help: hdrRowHelp('Highlights', 'How far fire, lamps and the sun rise above white.', 'Default 100%.') },
    { type: 'range', key: 'hdrColor', label: 'Color', min: 80, max: 120, step: 5, fmt: v => v + '%', dim: hdrDim,
      help: hdrRowHelp('Color', 'Paler or stronger colors.', 'Default 100%.') },
  ] },
  graphics: { title: 'Settings', rows: () => [
    { type: 'head', label: 'Picture' },
    presetRow(),
    { type: 'choice', key: 'scale', label: 'Resolution', options: () => [0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4, ...(bigCard() || +S.settings.scale === 6 ? [6] : [])].map(k => [k, `${k}x \u00b7 ${res(k)}`]),
      help: () => ({ t: 'Resolution', p: ['The 3D scene is drawn at this multiple of the game\u2019s own 720 lines, as wide as the picture\u2019s shape needs. 1.5x is the full picture of a screen with 1080 lines, 2x with 1440, 3x with 2160 (4K). Ultrawide screens are the same.', +S.settings.scale === 6 ? '8K: for pictures and the fastest cards.' : 'Below 1x is for weak graphics cards.'], note: 'Each step up costs frame rate.' }) },
    { type: 'choice', key: 'upscaler', label: 'Upscaling', options: () => upscalersHere().filter(([v]) => v !== 'xess' || upscalerSaid().xess || S.settings.upscaler === 'xess').map(([v, n]) => [v, n]), note: () => dlssDoes() ? 'DLSS does this' : upscalerWhy(S.settings.upscaler), dim: dlssDoes,
      help: () => ({ t: 'Upscaling', p: [dlssDoes() ? 'DLSS does this while it is on (page Evil HD).' : UPSCALERS.find(([v]) => v === S.settings.upscaler)?.[2]].filter(Boolean),
        note: 'Also in the game: PC SETTINGS, GRAPHICS. There it changes at once.' }) },
    ...(!UPSCALE_STEPS ? [] : [{ type: 'choice', key: 'upscaleQuality', label: 'Upscaling quality', get: upscaleStep, set: v => setSetting('upscaleQuality', v), options: () => upscaleSteps().map(([v, n, q]) => [v, `${n} \u00b7 ${picAcross() / 4 * q} \u00d7 ${180 * q}`]), dim: () => dlssDoes() || !upscales(), note: () => dlssDoes() ? 'DLSS does this' : '',
      help: () => ({ t: 'Upscaling quality', p: dlssDoes() ? ['DLSS picks the best quality by itself.'] : [upscales() ? 'How large the scene is drawn before the upscaling brings it to your Resolution.' : 'Needs Upscaling: ' + upscalersHere().filter(([v]) => v !== 'off' && v !== 'fsr1').map(u => u[1]).join(' or ') + '.', 'Native looks best. The others are softer in driving. They help a slow card at Resolution 3x (AMD FSR most), not at 2x.'] }) }]),
    { type: 'choice', key: 'aa', label: 'Anti-aliasing', options: [['auto', 'Automatic'], ['off', 'Off'], ['fxaa', 'FXAA']], note: aaInfo, dim: () => dlssDoes() || upscales(),
      help: () => ({ t: 'Anti-aliasing', p: [dlssDoes() ? 'DLSS smooths the edges.' : 'Smooths jagged edges. Automatic: whenever the picture is not much finer than your screen. The lettering stays sharp.'] }) },
    { type: 'range', key: 'sharpen', label: 'Sharpening', min: 0, max: 1, step: 0.05, fmt: v => v <= 0 ? 'Off' : pct(v),
      help: () => ({ t: 'Sharpening', p: ['Brings out the grain of roads, walls and cars. Strong edges are left alone, so no bright outlines.'], note: '50% is a good start.' }) },
    { type: 'choice', key: 'aniso', label: 'Texture filtering', options: [0, 2, 4, 8, 16].map(n => [n, filterText(n)]),
      help: () => ({ t: 'Texture filtering', p: ['Keeps roads and walls sharp when you look along them. Original: as the console drew them.'], note: 'Also in the game: PC SETTINGS, GRAPHICS. There it changes at once.' }) },
    { type: 'choice', key: 'evilHd', label: 'Evil HD', options: onOff, note: () => evil().textures ? `${num(evil().textures)} made` : '',
      help: () => ({ t: 'Evil HD', p: ['The game\u2019s own textures, redrawn at two to four times the detail on this PC, from your disc. More on the Evil HD page.'] }) },
  ] },
  effects: { title: 'Settings', rows: () => [
    { type: 'head', label: 'Effects' },
    { type: 'choice', key: 'ao', label: 'Ambient occlusion', options: onOff,
      help: () => ({ t: 'Ambient occlusion', p: ['Soft shadows where things meet: under cars, in corners.'] }) },
    { type: 'choice', key: 'mblur', label: 'Motion blur', options: onOff,
      help: () => ({ t: 'Motion blur', p: ['Blurs what moves fast, as on the PS3.'] }) },
    { type: 'choice', key: 'dblur', label: 'Distance blur', options: onOff,
      help: () => ({ t: 'Distance blur', p: ['What is far away is a little soft, as on the PS3. Off: sharp to the horizon.'] }) },
    { type: 'choice', key: 'farDetail', label: 'Far detail', options: [[false, 'Original'], [true, 'Full']],
      help: () => ({ t: 'Far detail', p: ['Full: cars, houses and trees keep their good models far away, small things and effects are seen from much further.'], note: 'More work for the PC.' }) },
    { type: 'range', key: 'fov', label: 'Field of view', min: 80, max: 130, step: 5, fmt: v => v + '%',
      help: () => ({ t: 'Field of view', p: ['How much of the arena the camera shows in a match. More makes the cars smaller.'], note: '100% is what the game was made with.' }) },
    { type: 'range', key: 'glow', label: 'Glow', min: 0, max: 200, step: 10, fmt: v => v + '%',
      help: () => ({ t: 'Glow', p: ['How strongly fire, lamps and explosions glow.'], note: '100% is what the game was made with.' }) },
    { type: 'choice', key: 'shadows', label: 'Shadows', options: [[1, 'Original'], [2, 'Sharp'], [4, 'Sharpest']],
      help: () => ({ t: 'Shadows', p: ['The size of the shadow picture: finer edges, a little more work for the graphics card.'] }) },
  ] },
};

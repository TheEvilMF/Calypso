// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Which button of the controller does what while driving, and what a change makes of it. The same as the game's own page CHANGE BUTTONS (twistedmetal/src/tm_keys_page.cpp: with_job, way, press), so that both
   write the same lines into input.cfg: a job by its own word (pad.LB=DASH, pad.X=GAS), which means the same in all three control layouts of the game. PS3 buttons (pad.X=L1, from an older Calypso) mean Classic TM.
   tests/pad_jobs.py puts every change of both pages side by side. */
const PAD_NAMES = ['UP', 'DOWN', 'LEFT', 'RIGHT', 'START', 'BACK', 'LS', 'RS', 'LB', 'RB', 'LT', 'RT', 'A', 'B', 'X', 'Y'];
const PAD_DEFAULT = { UP: 'UP', DOWN: 'DOWN', LEFT: 'LEFT', RIGHT: 'RIGHT', START: 'START', BACK: 'SELECT', LS: 'L3', RS: 'R3', LB: 'L1', RB: 'R1', LT: 'L2', RT: 'R2', A: 'CROSS', B: 'CIRCLE', X: 'SQUARE', Y: 'TRIANGLE' };
const PAD_LAYOUTS = [['classic', 'Classic TM'], ['dual', 'Dual Stick'], ['race', 'Race Controls']];
/* what each job is in the three layouts (tm_mouse.cpp, k_act); '' = a stick */
/* An input is more than a button pressed once: the four directions of both sticks (LS_DOWN), anything twice quickly (B*2), one while another is held (LB+B); keys the same (F*2, SHIFT+F). So they stand in input.cfg in
   front of the =, and the game does them (cellPad.c, pad_more_do; pad_more.c has the times). */
const PAD_WAYS = ['LS_UP', 'LS_DOWN', 'LS_LEFT', 'LS_RIGHT', 'RS_UP', 'RS_DOWN', 'RS_LEFT', 'RS_RIGHT'], TWICE_MS = 400;
const inputParts = s => s.endsWith('*2') ? [s.slice(0, -2)] : s.split('+'), isTwice = s => s.endsWith('*2'), isPair = s => s.includes('+'), sameInput = (a, b) => a === b || (isPair(a) && inputParts(a).reverse().join('+') === b);
const inputLabel = (s, one) => isPair(s) ? inputParts(s).map(one).join(' + ') : isTwice(s) ? one(inputParts(s)[0]) + ' twice' : one(s);
/* What somebody presses while the page waits. press, release and tick give the input once it is clear which one it is, else ''. `first`: what there is so far; `held`: it is still down. */
function inputCatcher() {
  const c = { first: '', held: false, at: 0, left: 0,
    press(k, t) {
      const was = c.first; if (c.held && was === k) return '';
      const stick = s => s.slice(0, 3);
      if (was && was !== k && PAD_WAYS.includes(k) && PAD_WAYS.includes(was) && stick(k) === stick(was) && (c.held || t - c.left < 150)) return '';      // one stick: a slanting push, or it swings back
      if (was && was !== k && c.held) return was + '+' + k;
      if (was === k && t - c.at <= TWICE_MS) return k + '*2';
      c.first = k; c.held = true; c.at = t; return '';
    },
    release(k, t) { if (k !== c.first || !c.held) return ''; c.held = false; c.left = t; return t - c.at > TWICE_MS ? k : ''; },
    tick(t) { return c.first && !c.held && t - c.at > TWICE_MS ? c.first : ''; } };
  return c;
}
/* The 24 inputs of a controller of the browser's, down or not. was: the answer before (a stick or trigger comes back a good way before it counts again); from: the triggers' point and the dead zones, 0..1 */
function padInputs(gp, was, from) {
  const n = {}, A = i => gp.axes[i] || 0, on = z => Math.min(.95, Math.max(.55, z + .1));
  ['A', 'B', 'X', 'Y', 'LB', 'RB', 'LT', 'RT', 'BACK', 'START', 'LS', 'RS', 'UP', 'DOWN', 'LEFT', 'RIGHT'].forEach((b, i) => { const q = gp.buttons[i]; n[b] = !!q && (b === 'LT' || b === 'RT' ? Math.max(q.value || 0, q.pressed && !q.value ? 1 : 0) > from.trigger * (was[b] ? .5 : 1) : q.pressed); });
  for (const [s, x, y, z] of [['LS', A(0), A(1), on(from.left)], ['RS', A(2), A(3), on(from.right)]])
    for (const [w, v, other] of [['UP', -y, x], ['DOWN', y, x], ['LEFT', -x, y], ['RIGHT', x, y]]) { const k = s + '_' + w; n[k] = was[k] ? v > z - .17 : v > z && v >= Math.abs(other); }
  return n;
}
const PadJobs = (() => {
  const JOB = { GAS: ['SQUARE', '', 'R2'], REVERSE: ['', '', 'L2'], BRAKE: ['CIRCLE', 'CIRCLE', 'R1'], TURN: ['CROSS', 'L3', 'L1'], FIRE: ['R2', 'R2', 'CROSS'], SIDEARM: ['L2', 'L2', 'SQUARE'], PREV: ['L1', 'L1', 'TRIANGLE'],
                NEXT: ['R1', 'R1', 'CIRCLE'], SPECIAL: ['TRIANGLE', 'TRIANGLE', 'R3'], TARGET: ['R3', 'R3', 'L3'] };
  const DRIVES = new Set(['REVERSE', 'REVTURBO', 'BRAKE']);      /* on the gas pressed twice: the gas stops for them (cellPad.c, pad_goes_on) */
  const NO_AIR = new Set(['GAS', 'BRAKE', 'TURN', 'DASH', 'REVERSE', 'REVTURBO', 'JUMP', 'DETONATE', 'REARVIEW', 'LIGHTS', 'DOORS', ...PAD_WAYS]);      /* on a stick's direction these give way in the air (pad_ground_job) */
  const OWN = new Set(Object.values(PAD_DEFAULT)), SAME = new Set(['UP', 'DOWN', 'LEFT', 'RIGHT', 'START', 'SELECT']);
  /* the PS3 button that a word is in layout l, '' = none */
  const bitOf = (l, w) => OWN.has(w) ? w : (JOB[w] || [])[l] || '';
  /* the job of a PS3 button in that layout */
  const job = (l, w) => { const b = bitOf(l, w); return b ? Object.keys(JOB).find(j => j !== w && JOB[j][l] === b) || '' : ''; };
  const isJob = (l, w, to) => w === to || (!!w && job(l, w) === to);
  const does = (l, w, to) => isJob(l, w, to) || (to === 'L3' && w === 'TURBO');
  /* c: { l: layout, pad: {A: 'CROSS', ...}, rear: the rear view is on L3 by itself, talk: 'BACK' } */
  const more = c => c.more || {}, moreWith = (c, to) => Object.keys(more(c)).filter(k => isJob(c.l, more(c)[k], to) || does(c.l, more(c)[k], to));
  const withJob = (c, to, pad = c.pad) => buttons(c, to, pad).concat(moreWith(c, to));
  function buttons(c, to, pad = c.pad) {
    if (to === 'TALK') return PAD_NAMES.filter(b => b === c.talk);
    const v = PAD_NAMES.filter(b => does(c.l, pad[b], to));
    return !v.length && !moreWith(c, to).length && c.rear && c.l !== 1 && to === 'REARVIEW' ? PAD_NAMES.filter(b => pad[b] === 'L3') : v;
  }
  /* without a button of its own: a stick, or two buttons together. {b: buttons, w: words}; nothing in both = no way */
  function way(c, to, pad = c.pad) {
    const { l } = c, m = more(c), one = t => buttons(c, t, pad)[0], at = ps3 => PAD_NAMES.find(b => bitOf(l, pad[b]) === ps3), both = (x, y) => x && y ? { b: [x, y], w: '' } : { b: [], w: '' }, say = w => ({ b: [], w });
    switch (to) {
      case 'GAS': return say(l === 1 && !m.RS_UP ? 'Right stick \u2191' : '');
      case 'REVERSE': return say(l !== 2 && !m.RS_DOWN ? 'Right stick \u2193' : '');
      case 'DASH': return say(c.still && Object.keys(m).some(k => inputParts(k).includes('LS_UP')) ? '' : c.still ? 'Left stick \u2191 twice' : 'Flick the controller');
      case 'TURBO': { const g = l === 1 ? at('R3') : one('GAS'); return g && !DRIVES.has(m[g + '*2']) ? { b: [g], w: l === 1 ? '+ stick \u2191' : 'twice' } : say(''); }
      case 'JUMP': return both(at('L1'), at('R1'));
      case 'DETONATE': return both(at('L3'), at('R3'));
      case 'DROP': return both(one('SPECIAL'), one('DOWN'));
      case 'LIGHTS': return both(one('SPECIAL'), one('PREV'));
      case 'DOORS': return both(one('SPECIAL'), one('NEXT'));
      case 'LS_LEFT': case 'LS_RIGHT': return say(m[to] ? '' : 'Left stick');
      case 'FLYUP': return say(NO_AIR.has(m.RS_UP || 'GAS') ? 'Right stick \u2191' : '');
      case 'FLYDOWN': return say(NO_AIR.has(m.RS_DOWN || 'GAS') ? 'Right stick \u2193' : '');
    }
    return say(to.startsWith('RS_') && l !== 1 && !m[to] ? 'Right stick' : '');
  }
  /* what a push of a stick, or two, does by itself */
  const byItself = (c, k) => { const { l } = c, m = more(c); if (m[k]) return []; return k === 'LS_UP*2' ? [way(c, 'DASH').w.startsWith('Left') ? 'DASH' : ''] : k === 'RS_UP' ? [l === 1 ? 'GAS' : k, 'FLYUP'] : k === 'RS_DOWN' ? [l !== 2 ? 'REVERSE' : '', l !== 1 ? k : '', 'FLYDOWN'] : PAD_WAYS.includes(k) ? [k] : []; };
  const reached = (c, to, pad = c.pad) => { if (withJob(c, to, pad).length) return true; const w = way(c, to, pad); return !!(w.b.length || w.w); };
  /* before the press: does the new button's old job go to another button (true), or away? */
  const changesPlaces = (c, to) => buttons(c, to).some(b => isJob(c.l, c.pad[b], to)) || moreWith(c, to).length > 0;
  /* An input that cannot do this job, and why, in words for the player; '' = it can. */
  function whyNot(c, to, k, label) {
    const [a] = inputParts(k), pauses = b => isJob(c.l, more(c)[b] || c.pad[b], 'START');
    return (isTwice(k) || isPair(k)) && pauses(a) && to !== 'START' ? `${label(a)} pauses the game at the first press. Pick another one.` : '';
  }
  /* button btn does `to` from now on, instead of the button that did it; that one takes btn's old job. jobs: all rows of the page.
     {what: 'same' | 'stays' (nobody drives without a way to pause) | 'swapped' | 'given', pad: all buttons afterwards, lost: jobs without a button now, other: the button that has the old job, has: that job} */
  function press(c, to, btn, jobs) {
    const { l, pad } = c, m0 = more(c), had = withJob(c, to), plain = PAD_NAMES.includes(btn), at = plain ? btn : Object.keys(m0).find(k => sameInput(k, btn)); if (had.includes(btn) || (!had.length && byItself(c, btn).includes(to))) return { what: 'same', pad, more: m0, lost: [] };
    const n = Object.assign({}, pad), m = Object.assign({}, m0), before = plain ? pad[btn] : m0[at] || 'NONE', j = job(l, before); let swapped = false; if (!plain && at) delete m[at];
    const put = (b, w) => { if (!PAD_NAMES.includes(b)) { if (w === 'NONE') delete m[b]; else m[b] = w; } else n[b] = isJob(l, PAD_DEFAULT[b], w) ? PAD_DEFAULT[b] : w; };
    const handed = j || (!before || before === 'CROSS' || before === 'SQUARE' ? 'NONE' : before);
    let other = ''; for (const b of had) if (b !== at && isJob(l, PAD_NAMES.includes(b) ? pad[b] : m0[b], to)) { const w = handed === 'TALK' && PAD_NAMES.includes(b) ? 'NONE' : handed; put(b, w); swapped = true; if (w !== 'NONE') other = other || b; }
    put(btn, to); const dropped = [];
    const now = Object.assign({}, c, { pad: n, more: m }); for (const k of Object.keys(m)) if (whyNot(now, m[k], k, b => b)) { delete m[k]; dropped.push(k); }      /* its first press pauses the game now */
    const lost = jobs.filter(t => t !== to && reached(c, t) && (!reached(now, t) || (t === 'DASH' && withJob(c, t).length && !withJob(now, t).length)));
    if (lost.includes('START')) return { what: 'stays', pad, more: m0, lost: [] };
    return { what: swapped ? 'swapped' : 'given', pad: n, more: m, lost, dropped, other, has: handed };
  }
  /* has he a way for it on the console? (then "no button" stands there in red) */
  const usual = (c, to) => to !== 'L3' && reached(Object.assign({}, c, { more: {} }), to, PAD_DEFAULT);
  /* lines with PS3 buttons that were moved: Classic TM counts then, whatever is picked in the game (cellPad.c, cellPad_pad_classic) */
  const classic = pad => PAD_NAMES.some(b => OWN.has(pad[b]) && pad[b] !== PAD_DEFAULT[b] && !SAME.has(pad[b]));
  return { job, whyNot, withJob, way, reached, changesPlaces, press, usual, classic };
})();
/* One who only watches a match: 15 buttons and 15 jobs, each has exactly one (START is the menu); a change is always a swap (the game's page: watch_press). Lines watchpad.<button>=<job> */
const WATCH_PAD = { UP: 'BOARD', DOWN: 'KILLS', LEFT: 'PLATE', RIGHT: 'NAMES', BACK: 'MAP', LS: 'FAST', RS: 'CLEAN', LB: 'PREV', RB: 'NEXT', LT: 'DOWN', RT: 'UP', A: 'DIRECTOR', B: 'KEYS', X: 'FREE', Y: 'CAMERA' };
const WatchJobs = {
  button: (pad, to) => PAD_NAMES.find(b => pad[b] === to) || '',
  inputs: (pad, more, to) => PAD_NAMES.filter(b => pad[b] === to).concat(Object.keys(more).filter(k => more[k] === to)),
  press(pad, to, btn, more = {}) {
    if (inputParts(btn).includes('START')) return { what: 'stays', pad, more, other: '' };
    if (!PAD_NAMES.includes(btn) || Object.values(more).includes(to)) {      /* a new input takes no button's job away: both do it then */
      const m = Object.assign({}, more), n = Object.assign({}, pad), at = PAD_NAMES.includes(btn) ? '' : Object.keys(m).find(k => sameInput(k, btn)) || '', before = at ? m[at] : pad[btn] || ''; if (before === to && (!at || at === btn)) return { what: 'same', pad, more, other: '' };
      const had = Object.keys(m).filter(k => m[k] === to && k !== at).concat(before && before !== to ? PAD_NAMES.filter(b => pad[b] === to) : []); if (at) delete m[at];
      for (const k of had) if (PAD_NAMES.includes(k)) n[k] = before; else if (before) m[k] = before; else delete m[k];
      if (PAD_NAMES.includes(btn)) n[btn] = to; else m[btn] = to; return { what: had.length && before ? 'swapped' : 'given', pad: n, more: m, other: before && had[0] || '' }; }
    if (pad[btn] === to) return { what: 'same', pad, more, other: '' };
    const n = Object.assign({}, pad), had = PAD_NAMES.filter(b => pad[b] === to); for (const b of had) n[b] = pad[btn]; n[btn] = to;
    return { what: had.length ? 'swapped' : 'given', pad: n, more, other: had[0] || '' };
  },
  holds: to => to === 'FAST' || to === 'UP' || to === 'DOWN',      /* no use on the button that talks when it is held */
};

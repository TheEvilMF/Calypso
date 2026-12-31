// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Which button of the controller does what while driving, and what a change makes of it. The same as the game's own page CHANGE BUTTONS (twistedmetal/src/tm_keys_page.cpp: with_job, way, press), so that both
   write the same lines into input.cfg: a job by its own word (pad.LB=DASH, pad.X=GAS), which means the same in all three control layouts of the game. PS3 buttons (pad.X=L1, from an older Calypso) mean Classic TM.
   tests/pad_jobs.py puts every change of both pages side by side. */
const PAD_NAMES = ['UP', 'DOWN', 'LEFT', 'RIGHT', 'START', 'BACK', 'LS', 'RS', 'LB', 'RB', 'LT', 'RT', 'A', 'B', 'X', 'Y'];
const PAD_DEFAULT = { UP: 'UP', DOWN: 'DOWN', LEFT: 'LEFT', RIGHT: 'RIGHT', START: 'START', BACK: 'SELECT', LS: 'L3', RS: 'R3', LB: 'L1', RB: 'R1', LT: 'L2', RT: 'R2', A: 'CROSS', B: 'CIRCLE', X: 'SQUARE', Y: 'TRIANGLE' };
const PAD_LAYOUTS = [['classic', 'Classic TM'], ['dual', 'Dual Stick'], ['race', 'Race Controls']];
/* what each job is in the three layouts (tm_mouse.cpp, k_act); '' = a stick */
const PadJobs = (() => {
  const JOB = { GAS: ['SQUARE', '', 'R2'], REVERSE: ['', '', 'L2'], BRAKE: ['CIRCLE', 'CIRCLE', 'R1'], TURN: ['CROSS', 'L3', 'L1'], FIRE: ['R2', 'R2', 'CROSS'], SIDEARM: ['L2', 'L2', 'SQUARE'], PREV: ['L1', 'L1', 'TRIANGLE'],
                NEXT: ['R1', 'R1', 'CIRCLE'], SPECIAL: ['TRIANGLE', 'TRIANGLE', 'R3'], TARGET: ['R3', 'R3', 'L3'] };
  const OWN = new Set(Object.values(PAD_DEFAULT)), SAME = new Set(['UP', 'DOWN', 'LEFT', 'RIGHT', 'START', 'SELECT']);
  /* the PS3 button that a word is in layout l, '' = none */
  const bitOf = (l, w) => OWN.has(w) ? w : (JOB[w] || [])[l] || '';
  /* the job of a PS3 button in that layout */
  const job = (l, w) => { const b = bitOf(l, w); return b ? Object.keys(JOB).find(j => j !== w && JOB[j][l] === b) || '' : ''; };
  const isJob = (l, w, to) => w === to || (!!w && job(l, w) === to);
  const does = (l, w, to) => isJob(l, w, to) || (to === 'L3' && w === 'TURBO');
  /* c: { l: layout, pad: {A: 'CROSS', ...}, rear: the rear view is on L3 by itself, talk: 'BACK' } */
  function withJob(c, to, pad = c.pad) {
    if (to === 'TALK') return PAD_NAMES.filter(b => b === c.talk);
    const v = PAD_NAMES.filter(b => does(c.l, pad[b], to));
    return !v.length && c.rear && c.l !== 1 && to === 'REARVIEW' ? PAD_NAMES.filter(b => pad[b] === 'L3') : v;
  }
  /* without a button of its own: a stick, or two buttons together. {b: buttons, w: words}; nothing in both = no way */
  function way(c, to, pad = c.pad) {
    const { l } = c, one = t => withJob(c, t, pad)[0], at = ps3 => PAD_NAMES.find(b => bitOf(l, pad[b]) === ps3), both = (x, y) => x && y ? { b: [x, y], w: '' } : { b: [], w: '' }, say = w => ({ b: [], w });
    switch (to) {
      case 'GAS': return say(l === 1 ? 'Right stick \u2191' : '');
      case 'REVERSE': return say(l !== 2 ? 'Right stick \u2193' : '');
      case 'DASH': return say(c.still ? 'Left stick \u2191 twice' : 'Flick the controller');
      case 'TURBO': { const g = l === 1 ? at('R3') : one('GAS'); return g ? { b: [g], w: l === 1 ? '+ stick \u2191' : 'twice' } : say(''); }
      case 'JUMP': return both(at('L1'), at('R1'));
      case 'DETONATE': return both(at('L3'), at('R3'));
      case 'DROP': return both(one('SPECIAL'), one('DOWN'));
      case 'LIGHTS': return both(one('SPECIAL'), one('PREV'));
      case 'DOORS': return both(one('SPECIAL'), one('NEXT'));
      case 'LS_LEFT': case 'LS_RIGHT': return say('Left stick');
      case 'FLYUP': return say('Right stick \u2191');
      case 'FLYDOWN': return say('Right stick \u2193');
    }
    return say(to.startsWith('RS_') && l !== 1 ? 'Right stick' : '');
  }
  const reached = (c, to, pad = c.pad) => { if (withJob(c, to, pad).length) return true; const w = way(c, to, pad); return !!(w.b.length || w.w); };
  /* before the press: does the new button's old job go to another button (true), or away? */
  const changesPlaces = (c, to) => withJob(c, to).some(b => isJob(c.l, c.pad[b], to));
  /* button btn does `to` from now on, instead of the button that did it; that one takes btn's old job. jobs: all rows of the page.
     {what: 'same' | 'stays' (nobody drives without a way to pause) | 'swapped' | 'given', pad: all buttons afterwards, lost: jobs without a button now, other: the button that has the old job, has: that job} */
  function press(c, to, btn, jobs) {
    const { l, pad } = c, had = withJob(c, to); if (had.includes(btn)) return { what: 'same', pad, lost: [] };
    const n = Object.assign({}, pad), before = pad[btn], j = job(l, before); let swapped = false;
    const put = (b, w) => { n[b] = isJob(l, PAD_DEFAULT[b], w) ? PAD_DEFAULT[b] : w; };
    const handed = j || (!before || before === 'CROSS' || before === 'SQUARE' ? 'NONE' : before);
    for (const b of had) if (isJob(l, pad[b], to)) { put(b, handed); swapped = true; }
    put(btn, to);
    const lost = jobs.filter(t => t !== to && reached(c, t) && (!reached(c, t, n) || (t === 'DASH' && withJob(c, t).length && !withJob(c, t, n).length)));
    if (lost.includes('START')) return { what: 'stays', pad, lost: [] };
    return { what: swapped ? 'swapped' : 'given', pad: n, lost, other: swapped && handed !== 'NONE' ? had[0] : '', has: handed };
  }
  /* has he a way for it on the console? (then "no button" stands there in red) */
  const usual = (c, to) => to !== 'L3' && reached(c, to, PAD_DEFAULT);
  /* lines with PS3 buttons that were moved: Classic TM counts then, whatever is picked in the game (cellPad.c, cellPad_pad_classic) */
  const classic = pad => PAD_NAMES.some(b => OWN.has(pad[b]) && pad[b] !== PAD_DEFAULT[b] && !SAME.has(pad[b]));
  return { job, withJob, way, reached, changesPlaces, press, usual, classic };
})();
/* One who only watches a match: 15 buttons and 15 jobs, each has exactly one (START is the menu); a change is always a swap (the game's page: watch_press). Lines watchpad.<button>=<job> */
const WATCH_PAD = { UP: 'BOARD', DOWN: 'KILLS', LEFT: 'PLATE', RIGHT: 'NAMES', BACK: 'MAP', LS: 'FAST', RS: 'CLEAN', LB: 'PREV', RB: 'NEXT', LT: 'DOWN', RT: 'UP', A: 'DIRECTOR', B: 'KEYS', X: 'FREE', Y: 'CAMERA' };
const WatchJobs = {
  button: (pad, to) => PAD_NAMES.find(b => pad[b] === to) || '',
  press(pad, to, btn) {
    if (btn === 'START') return { what: 'stays', pad, other: '' }; if (pad[btn] === to) return { what: 'same', pad, other: '' };
    const n = Object.assign({}, pad), had = PAD_NAMES.filter(b => pad[b] === to); for (const b of had) n[b] = pad[btn]; n[btn] = to;
    return { what: had.length ? 'swapped' : 'given', pad: n, other: had[0] || '' };
  },
  holds: to => to === 'FAST' || to === 'UP' || to === 'DOWN',      /* no use on the button that talks when it is held */
};

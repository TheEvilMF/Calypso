# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The launcher's page of the controller's buttons does what the game's page CHANGE BUTTONS does: every job on every button, in the three layouts, from eight settings files; names, ways, swaps, what is lost.
  python -X utf8 launcher/tests/pad_jobs.py <page_test.exe>      (twistedmetal/tests/buttons/run.py builds it into its folder; pad_jobs.js runs in Edge without a window)"""
import json, os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); exe = os.path.abspath(sys.argv[1]); d = tempfile.mkdtemp(prefix='pad_jobs_')
rows = [l.split('\t') for l in subprocess.run([exe, 'all'], cwd=os.path.dirname(exe), stdout=subprocess.PIPE).stdout.decode('utf-8', 'replace').splitlines() if l.startswith(('HAS\t', 'PRESS\t', 'WKEY\t', 'WPAD\t'))]
js = open(H + '/../ui/pad_jobs.js', encoding='utf-8').read(); app = open(H + '/../ui/app.js', encoding='utf-8').read(); table = re.search(r'^const PAD_ROWS = \{.*?^\};', app, re.S | re.M).group(0)
pick = lambda rx: re.search(rx, app, re.S | re.M).group(0)      # the page's own functions for a key
line = lambda start: next(l for l in app.splitlines() if l.startswith(start))
table += '\nconst S = {}; let MAP = []; const inputCfg = () => ({ keys: MAP });\n' + '\n'.join([pick(r'^const WATCH_ROWS = \[.*?\]\];'), pick(r'^const KEY_ROWS = \{.*?^\};'), line('const whenOf = '), line('const keysOf = '), line('const fixedKey = '), line('const noWatchKey = '), pick(r'^function assignKey\(.*?^\}')])
wrows = [r for r in rows if r[0] in ('WKEY', 'WPAD')]; rows = [r for r in rows if r[0] in ('HAS', 'PRESS')]
test = r'''
const usualKeys = 'NEXT=E PREV=Q CAMERA=C FREE=V DIRECTOR=SPACE MAP=M BOARD=1 NAMES=2 KILLS=3 PLATE=4 CLEAN=H KEYS=I FAST=SHIFT UP=R DOWN=F FORWARD=W BACK=S LEFT=A RIGHT=D SLOW=CTRL'.split(' ').map(s => s.split('=')), inOrder = s => s.trim().split(' ').filter(Boolean).sort().join(' ');
const watchTest = (out, W) => { for (const r of W) { const own = { watch: [], drive: [], watchpad: [] }; for (const p of r[1].trim().split(/\s+/)) { const m = /^(\w+)\.(\w+)=(\w+)$/.exec(p); if (m) own[m[1]].push([m[2], m[3]]); }
  let got, want; const to = r[2], by = r[3];
  if (r[0] === 'WKEY') { MAP = (own.watch.length ? own.watch : usualKeys.map(([t, k]) => [k, t])).map(([key, t]) => ({ when: 'watch', key, to: t })).concat(own.drive.map(([key, t]) => ({ when: 'drive', key, to: t }))); if (!own.drive.length) MAP.push({ when: 'key', key: 'T', to: 'TALK' });
    if (!KEY_ROWS.watch.some(q => q[0] === to)) { out.push('no row: ' + to); continue; }
    const m = assignKey('watch', to, by); got = (m ? 'yes' : 'no') + '\t' + inOrder((m || MAP).filter(l => l.when === 'watch').map(l => l.key + '=' + l.to).join(' ')); want = r[4] + '\t' + inOrder(r[5]); }
  else { if (!WATCH_ROWS.some(q => q[0] === to)) { out.push('no row: ' + to); continue; } const pad = Object.assign({}, WATCH_PAD, Object.fromEntries(own.watchpad)), p = WatchJobs.press(pad, to, by); got = [p.what, PAD_NAMES.filter(b => p.pad[b] !== pad[b]).map(b => b + '=' + p.pad[b] + ' ').join(''), p.other].join('\t'); want = [r[4], r[5], r[6] || ''].join('\t'); }
  if (got !== want) out.push(r.slice(0, 4).join(' ') + '\n   launcher: ' + got + '\n   game:     ' + want); } return W.length; };
const out = [], T = (s, n) => { const c = { l: +n, pad: Object.assign({}, PAD_DEFAULT), rear: true, talk: 'BACK', still: true }; for (const p of s.trim().split(/\s+/)) { const [k, v] = p.split('='); if (!v) continue; if (k === 'rear_view') c.rear = v !== '0'; else if (k === 'talk_button') c.talk = v; else c.pad[k.slice(4)] = v; }
  if (PAD_NAMES.some(b => c.pad[b] === 'REARVIEW')) c.rear = false; if (PadJobs.classic(c.pad)) c.l = 0; return c; };
const mine = Object.values(PAD_ROWS).flat().map(r => r[0]), low = w => w.toLowerCase().replace(/\u2191/g, '^').replace(/\u2193/g, 'v'); let n = 0;
for (const r of ROWS) { const c = T(r[1], r[2]), to = r[3]; n++; let got, want;
  if (!mine.includes(to)) { out.push('no row in the launcher: ' + to); continue; }
  if (r[0] === 'HAS') { const w = PadJobs.way(c, to); got = PadJobs.withJob(c, to).map(b => ' ' + b).join('') + ' |' + w.b.map(b => ' ' + b).join('') + low(w.w) + ' ' + (PadJobs.changesPlaces(c, to) ? 1 : 0); want = r[4].replace(/\|(.*)$/, (m, q) => '|' + q.replace(/(LEFT STICK|RIGHT STICK|FLICK|\+ STICK|TWICE).*$/, low)) + ' ' + r[5]; }
  else { const p = PadJobs.press(c, to, r[4], mine); got = [p.what, PAD_NAMES.filter(b => p.pad[b] !== c.pad[b]).map(b => b + '=' + p.pad[b] + ' ').join(''), p.lost.slice().sort().join(' '), p.other || ''].join('\t'); want = [r[5], r[6], r[7].trim().split(' ').filter(Boolean).sort().join(' '), r[8] || ''].join('\t'); }
  if (got !== want) out.push(r.slice(0, 5).join(' ') + '\n   launcher: ' + got + '\n   game:     ' + want); }
/* the owner's case: Race, only the turbo dash moves, twice: his layout stays */
for (const l of [0, 1, 2]) for (const a of PAD_NAMES) for (const b of PAD_NAMES) { if (a === 'START' || b === 'START') continue; let c = T('', l); const seen = []; for (const q of [a, b]) { const p = PadJobs.press(c, 'DASH', q, mine); c = Object.assign({}, c, { pad: p.pad }); if (PadJobs.classic(p.pad)) seen.push(q); } n++; if (l && seen.length) out.push(`layout ${l}: DASH on ${a}, then ${b}: Classic`); }
n += watchTest(out, WROWS);
document.title = 'done'; document.body.textContent = JSON.stringify({ n, out });'''
open(d + '/t.html', 'w', encoding='utf-8').write('<meta charset="utf-8"><body></body><script>' + js + '\n' + table + '\nconst ROWS = ' + json.dumps(rows).replace('</', '<\\/') + ', WROWS = ' + json.dumps(wrows) + ';' + test + '</script>')
edge = next(p for p in (r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Microsoft\Edge\Application\msedge.exe') if os.path.isfile(p))
t = subprocess.run([edge, '--headless', '--disable-gpu', '--no-first-run', '--user-data-dir=' + d + '/edge', '--dump-dom', 'file:///' + (d + '/t.html').replace('\\', '/')], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=120).stdout.decode('utf-8', 'replace')
m = re.search(r"<body>(.*?)</body>", t, re.S)
if not m: print('NO ANSWER', t[-600:]); sys.exit(2)
import html; r = json.loads(html.unescape(m.group(1)))
print('\n'.join(r['out'][:25])); print('%d of %d the same' % (r['n'] - len(r['out']), r['n'])); sys.exit(bool(r['out']) or not rows)

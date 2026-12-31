# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Judges a trace of the cameras (TM_WATCH_TRACE=file, a line a frame): trace.py <trace.csv> [all]
How often the picture cut, how long pictures stood, how low he stood in the picture (the plate begins at 0.75 of the half height), how long a wall pressed the camera against him, and every jerk without a cut:
of the CAMERA (its own way or turn changes from one picture to the next) or of the CAR alone (the title has moved it, the camera stays calm). dt is the step the cars have made (tm_watch_cam.cpp, s_dt); traces of before 12-29 20:00 have the step of
the picture instead, which is one too new: old=1 takes the one before."""
import csv, math, sys
args = sys.argv[2:]; r = [{k: float(v) for k, v in x.items()} for x in csv.DictReader(open(sys.argv[1]))]
if 'old=1' in args:
    for i in range(len(r) - 1, 0, -1): r[i]['dt'] = r[i - 1]['dt']
r = [x for x in r if x['dt'] > 0 and x['place'] >= 0]
if len(r) < 3: sys.exit('no frames')
HIGH = 0.42      # half the picture's height a foot away, field of view 100 %
t = 0.0; T = []; cuts = []; stood = []; since = 0.0; was = None; low = lost = seen = 0; near = 0.0; jerks = []; turns = []; ways = []
for x in r:
    t += x['dt']; T.append(t)
    if was is not None and x['place'] != was: stood.append(t - since); since = t
    was = x['place']; cuts += [t] if x['cut'] else []
    if not x['there'] or x['way'] > 3: continue
    near += x['dt'] * (x['out'] < 0.45); f = (x['fx'], x['fy'], x['fz']); l = math.hypot(f[0], f[1]) or 1; right = (f[1] / l, -f[0] / l, 0)
    up = (right[1] * f[2], -right[0] * f[2], right[0] * f[1] - right[1] * f[0]); d = (x['cx'] - x['ex'], x['cy'] - x['ey'], x['cz'] - x['ez']); deep = sum(p * q for p, q in zip(d, f)); high = x.get('lens') or HIGH
    if x['glide'] >= 1: seen += 1; lost += deep <= 0 or abs(sum(p * q for p, q in zip(d, right))) / deep > high * 16 / 9; low += deep > 0 and -sum(p * q for p, q in zip(d, up)) / deep / high > 0.6
def go(a, b, k): return [(b[i] - a[i]) / b['dt'] for i in k]
E, C, F = ('ex', 'ey', 'ez'), ('cx', 'cy', 'cz'), ('fx', 'fy', 'fz')
for i in range(2, len(r)):
    a, b, c = r[i - 2:i + 1]
    if a['cut'] or b['cut'] or c['cut'] or c['way'] > 3 or not (a['there'] and b['there'] and c['there']) or a['place'] != c['place'] or c['frame'] - a['frame'] > 4: continue
    v, m, w = (math.dist(go(a, b, k), go(b, c, k)) for k in (E, C, F)); w *= 57.3; ways.append(v); turns.append(w)
    against = math.dist([p - q for p, q in zip(go(a, b, E), go(a, b, C))], [p - q for p, q in zip(go(b, c, E), go(b, c, C))])
    if v > 120 or w > 60 or against > 120: jerks.append((i, v, m, w))
def q(v, p): v = sorted(v); return v[int(p * (len(v) - 1))] if v else 0
print(f'{len(r)} frames, {t:.0f} s ({len(r) / t:.0f} a second), {len(cuts)} cuts, a player stands {sum(stood) / len(stood) if stood else t:.1f} s on average, least {min(stood) if stood else 0:.1f}')
print(f'he stands beside the picture in {100 * lost / max(seen, 1):.2f} % of the frames, low in it in {100 * low / max(seen, 1):.2f} %; a wall presses the camera against him for {near:.1f} s')
print(f'from picture to picture the turning changes by {q(turns, .5):.2f} degrees/s (half of the pictures), {q(turns, .99):.1f} (99 %), the way by {q(ways, .5):.2f} ft/s, {q(ways, .99):.1f}')
own = [j for j in jerks if (j[1] > 120 and j[2] < 0.7 * j[1]) or j[3] > 60]; follow = [j for j in jerks if j not in own and j[1] > 120]; title = [j for j in jerks if j not in own and j not in follow]
print(f'jerks without a cut (over 120 ft/s or 60 degrees/s): {len(own)} of the camera itself, {len(follow)} where it goes along with a jump of the car, {len(title)} of the car alone'); last = -9
for i, v, m, w in jerks:
    b, c = r[i - 1], r[i]; whose = 'camera' if (i, v, m, w) in own else 'with him' if (i, v, m, w) in follow else 'car'
    if i - last > (0 if 'all' in args else 40): print(f"  {whose:8} at {T[i]:.2f} s, frame {c['frame']:.0f}, place {c['place']:.0f}, way {c['way']:.0f}{', with ' + str(int(c['foe'])) if c['foe'] >= 0 else ''}: camera {v:.0f} ft/s, car {m:.0f}, turn {w:.0f} deg/s, glide {c['glide']:.2f}, room {b['room']:.2f} > {c['room']:.2f}, out {b['out']:.2f} > {c['out']:.2f}, up {b['up']:.1f} > {c['up']:.1f}, {1000 * b['dt']:.0f} and {1000 * c['dt']:.0f} ms")
    last = i

# The wheels of the added cars in the menus: does what one sees round them seem to turn the right way?   python tests/five_repairs/turning.py      reads the numbers out of src/tm_newcars_show.cpp and works like turns() there
# step = how much of the gap between two lugs (teeth, spokes) goes by from one picture to the next. Below .5 the eye sees it go forward, above .5 backwards, near 1, 2, 3 it stands. Counted in the finished ui/<car>.psarc: how often the shape repeats round the axle.
import re, os, math
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/tm_newcars_show.cpp'), encoding='utf8').read(); t = s[s.index('constexpr Wheels WHEELS[]'):]; t = re.sub(r'/\*.*?\*/', '', t[:t.index('};')], flags=re.S)
turn = s[s.index('float turns('):]; turn = turn[:turn.index('\n}')]; way = re.search(r'return (-?)\(?wheel & 1u \? front \* w\.other : front\)?;', turn); assert way, turn; WAY = -1 if way[1] else 1      # plus is forward, on the pages as in the match
set_at = [s[:m.start()].rsplit(';', 1)[0].rsplit(';', 1)[-1] + s[:m.start()].rsplit(';', 1)[-1] for m in re.finditer(r'0x00678A98u', s)]; assert len(set_at) == 3 and sum('fpr[1] = turns(' in x for x in set_at) == 2 and sum('fpr[1] = want / one' in x for x in set_at) == 1 and 'want = std::min(std::fabs(' in s, set_at      # nobody else says how fast, or which way, a wheel of a page turns
BIG = float(re.search(r'\bMINION_BIG = ([\d.]+)f', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/tm_newcars_hatch.h'), encoding='utf8').read())[1]); num = lambda x: float(x.partition('/')[0].strip().rstrip('f')) / (BIG if x.partition('/')[2].strip() == 'MINION_BIG' else 1)      # how many times as big Minion is as he was drawn
T = [[num(x) for x in m.split(',')] for m in re.findall(r'\{\s*([-\d.,f /A-Z_]+)\s*\}', t)]; assert len(T) == 11, T
CARS = [('Crazy 8', 1.30, 1.44), ('Yellow Jacket', 1.25, 1.25), ('Twister', 1.00, 1.19), ('Dragula', 1.30, 1.84), ('Mr. Slam', 2.80, 2.80), ('Minion', 5.11, 5.11), ('Dark Tooth', 3.41, 3.41), ('Pizza Boy', 1.23, 1.23), ('Spectre', 1.33, 1.38), ('Thumper', 1.11, 1.11), ('White Widow', 1.07, 2.66)]      # radius of the front and rear wheels, ft
SEEN = {'Yellow Jacket': [('bright slots, front', 0, 30), ('rear', 1, 30)], 'Dark Tooth': [('lug ends, front', 0, 26), ('rear', 1, 26), ('studs', 0, 20)], 'Thumper': [('wire spokes, front', 0, 42), ('rear', 1, 42)],      # counted in the archives, not taken from the source: a wrong number there is found
    'Pizza Boy': [('spokes', 0, 5), ('teeth of the cutters', 0, 25), ('holes', 1, 14), ('blocks, front', 0, 44), ('rear', 1, 44)], 'Spectre': [('spokes', 0, 5), ('blocks, front', 0, 44), ('rear', 1, 44)], 'White Widow': [('bolts', 0, 8), ('lugs', 1, 19)]}; RATES = (60, 120, 144, 165, 240); bad = [0, 0]
def look(s): x = s % 1; return 'STANDS' if s > .5 and (x < .06 or x > .94) else 'BACK' if x > .5 else 'ok'
print('%-14s %-22s' % ('', '') + ''.join('   %3d pictures: before        now      ' % r for r in RATES))
for (name, rf, rr), (nf, nr, other, most) in zip(CARS, T):
    for what, axle, n in SEEN.get(name, [('front', 0, nf), ('rear', 1, nr)]):
        line = '%-14s %-22s' % (name, '%d %s' % (n, what))
        for rate in RATES:
            front = min(most, .4 * rate / nf, .4 * rate / (nr * other)); now = front * (other if axle else 1); was = 4 if name == 'Crazy 8' else 2.4 if name == 'Minion' else 5
            a, b = was * n / rate, now * n / rate; bad[0] += look(a) != 'ok'; bad[1] += b > .41 or WAY < 0; line += '  %.2f %-6s | %.1f turns %.2f %-3s' % (a, look(a), now, b, 'BACK' if WAY < 0 else look(b) if b <= .41 else 'BAD')
        print(line + ('  %3.0f mph' % (min(most, .4 * 120 / nf, .4 * 120 / (nr * other)) * 2 * math.pi * rf * .682) if not axle else ''))
    print() if abs(other * rr / rf - 1) < .1 or name == 'Crazy 8' else print('   rear against front %.2f: NOT the same road' % (other * rr / rf))
print('stands or runs backwards: before %d, now %d' % tuple(bad)); raise SystemExit(bad[1] != 0)

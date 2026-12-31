# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# The title's list "address -> level" (01729308) with 18 cars in it: do all cars find their level, whatever order they come and go in?
#   python -I tests/eighteen_net/level_list_test.py            0 wrong = as it should be (exit code 0)
# enter, leave and ask are the title's own steps (003B500C, 003B537C + 003B54E8, 003B559C, read in 1.06); of_level (the block of all vehicles, src/tm_eighteen_cars.cpp) and
# places_listed (the slots 16 and 17, src/tm_fullcars.cpp) are ours. Addresses as seen in a match. What lies in a vehicle's record (weapons, sounds, rider, turret) is asked for from the first to the last byte of it.
import random
MAIN, CARS = 'main', 0x49D96000
M0, M1 = 0x4129AF40, 0x4739AF37                       # the match's own memory
SLOTS, ONE, OWN = 0x49662000, 0x39A000, 0x119998      # the slots 16 and 17: one behind the other, OWN: the part a level stands in the list with
ALL = 18 * 0xF180
class Titles:
    def __init__(s): s.r = []; s.parent = {}; s.own = {}
    def enter(s, l, a, b):                              # 003B500C
        s.own[l] = (a, b); s.parent[l] = None; r = s.r; n = len(r)
        if not n: r.append([l, a, b]); return
        for i in range(n):
            if r[i][1] <= a and b <= r[i][2]:
                s.parent[l] = r[i][0]; old = r[i][2]; r[i + 1:i + 1] = [[l, a, b], [r[i][0], b, old]]; r[i][2] = a; return
            if b < r[i][1] and i == 0: r.insert(0, [l, a, b]); return
            if r[i][2] < a and i == n - 1: r.insert(i, [l, a, b]); return      # yes: BEFORE the last one, so the list is out of order. The title never comes here: all its slots lie in the match's own memory
    def out(s, k):                                      # 003B537C
        r = s.r
        if k in (0, len(r) - 1): del r[k]; return
        del r[k]
        if r[k - 1][0] == r[k][0]: r[k - 1][2] = r[k][2]; del r[k]
        elif r[k - 1][2] < s.own[r[k - 1][0]][1]: r[k - 1][2] = r[k][1]
        else: r[k][1] = r[k - 1][2]
    def leave(s, l):                                    # 003B54E8
        k = 0
        while k < len(s.r):
            if s.r[k][0] == l: s.out(k)
            else: k += 1
    def ask(s, a):                                      # 003B559C
        lo, hi = 0, len(s.r)
        while lo <= hi:
            m = (lo + hi) // 2; row = s.r[m] if m < len(s.r) else [None, 0, 0]
            if row[2] < a: lo = m + 1
            elif row[1] <= a: return row[0]
            else: hi = m - 1
        return None
def of_level(t, a, b, level):                         # ours; b: behind the last byte
    r = [x for x in t.r if not a <= x[1] < b]; i = len(r)
    while i and r[i - 1][1] > a: i -= 1
    if i and r[i - 1][2] >= a: r[i - 1][2] = a - 1
    r.insert(i, [level, a, b - 1]); t.r = r
def places_listed(t, level):                          # ours: a row for each slot outside of the match's memory
    for a in (SLOTS, SLOTS + ONE):
        if any(x[1] <= a < x[2] for x in t.r): continue
        i = len(t.r)
        while i and t.r[i - 1][1] > a: i -= 1
        t.r.insert(i, [level, a, a + OWN + 1])
def match(seed, slots_row, cars_row):
    rnd = random.Random(seed); t = Titles(); wrong = set(); most = 0; t.enter(MAIN, M0, M1)
    if cars_row: of_level(t, CARS, CARS + ALL, MAIN)
    if slots_row: places_listed(t, MAIN)
    where = {i: (0x43000000 + 0x200000 * i, 0x43000000 + 0x200000 * i + OWN) for i in range(16)}; where.update({16 + i: (SLOTS + ONE * i, SLOTS + ONE * i + OWN) for i in range(2)}); there = set()
    for step in range(25):
        i = rnd.randrange(18)
        if i in there and rnd.random() < .45: t.leave(i); there.discard(i)
        elif i not in there: t.enter(i, *where[i]); there.add(i)
        most = max(most, len(t.r))
        if any(a[1] > a[2] for a in t.r) or any(a[1] > b[1] for a, b in zip(t.r, t.r[1:])): wrong.add('the list is out of order')
        for k in there:
            a, b = where[k]
            for x in (a + 16, (a + b) // 2, b - 16):
                if t.ask(x) != k: wrong.add('the memory of slot %d leads to %s' % (k, 'nothing' if t.ask(x) is None else 'another level'))
            if t.parent[k] != MAIN: wrong.add('slot %d has %s parent' % (k, 'no' if t.parent[k] is None else 'a wrong'))
        for c in range(18):
            for x in (*range(0, 0xF180, 0x1000 if step % 20 else 0x40), 0xF17F):
                q = t.ask(CARS + 0xF180 * c + x)
                if q != MAIN: wrong.add('the vehicle of place %d leads to %s' % (c, 'nothing' if q is None else 'another level'))
        if t.ask(M0 + 0x1000) != MAIN: wrong.add('the match\'s own memory leads elsewhere')
    for i in list(there): t.leave(i)
    t.leave(MAIN)
    if t.r: wrong.add('rows are left when the match is over: %d' % len(t.r))
    return wrong, most
def many(*how):
    w = set(); m = 0
    for seed in range(25): a, b = match(seed, *how); w |= a; m = max(m, b)
    return w, m
w, m = many(True, True)      # as it is
for x in sorted(w): print('WRONG:', x)
before = many(False, True)[0]; first = many(True, False)[0]
print('25 matches, at most %d rows of 64, %d wrong. Must be found: without the slots\' rows %d wrong, without the vehicles\' row %d wrong' % (m, len(w), len(before), len(first)))
raise SystemExit(0 if not w and before and first and m <= 60 else 1)

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The clock of ELECTRIC CAGE online: which area stands, and how long yet. Nothing of the title and nothing of Windows in here: tests/cage runs it alone, with several PCs, lost packets and a host who leaves.
 *
 * How long the wall stays in each area comes out of the room's number (every PC has it before the level loads) by whole numbers only: the same on every PC. So all that has to agree is how long the ring has run. The host says that,
 * every two seconds and at each move (letter 'C', np_vlan.h); between two words everybody counts on with his own PC's clock, and goes on alone when nothing comes.
 * A word may set a clock back a little right behind a move: the ring does not go back then, it moves again only when its time is up. Only a clock that is wrong by more than 5 s puts it back. */
#include <cstdint>
struct CageClock {
    enum : int64_t { WRONG = 5000, WORD = 2000, LONELY = 6500 }; enum What { NOTHING, MOVED /* the ring has gone on */, SET /* another area because the clock was wrong: nobody is told anything */ };
    uint32_t number = 0; int map = 0; int32_t whole = 0 /* a test's: all stays so long, ms */;
    int step = 0; int64_t from = 0 /* when this step began, ms of the ring */; int32_t stays = 0;
    bool first = false /* he begins with the match: area 0 stands before it runs */, knows = false, runs = false; int64_t zero = 0 /* the PC's clock when the ring began */, heard = 0 /* the host's last word */, said = 0;

    static uint32_t mix(uint64_t x) { x += 0x9E3779B97F4A7C15ull; x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull; return (uint32_t)((x ^ (x >> 31)) >> 16); }
    int32_t length(int k) const { if (whole) return whole; const int32_t lo = map == 4 ? 30000 : 40000, hi = map == 4 ? 45000 : 60000; return lo + (int32_t)(mix((uint64_t)number << 32 | (uint32_t)(map << 20) | (uint32_t)k) % (uint32_t)(hi - lo + 1)); }      /* 00F40F50: 30 to 45 s, 40 to 60 s */
    static int areas(int map) { return map == 4 ? 10 : 8; }
    int area_of(int k) const { return k % 20 % areas(map); }      /* 00F41B10: a round of 20, 0 1 2 .. and again */
    void load(uint32_t n, int m, bool begins) { const int32_t w = whole; *this = CageClock(); whole = w; number = n; map = m; first = begins; stays = length(0); }
    int area() const { return knows || first ? area_of(step) : -1; }
    int next() const { return knows || first ? area_of(step + 1) : -1; }
    int64_t time(int64_t now) const { return knows ? now - zero : 0; }
    double left(int64_t now) const { const int64_t t = from + stays - time(now); return (t < 0 ? 0 : t > stays ? stays : t) / 1000.0; }
    void word(int64_t ms, int64_t at) { heard = at; if (!knows || at - ms - zero > 60 || at - ms - zero < -60) zero = at - ms; knows = true; }      /* the ring had run ms when the PC's clock said at */
    void begin(int64_t now) { if (runs) return; runs = true; if (!knows && first) { zero = now; knows = true; } }      /* the match runs */
    What tick(int64_t now)
    {
        if (!knows) return NOTHING; int64_t t = now - zero; if (t < 0) t = 0; const int was = step; const int64_t late = t - (from + stays);
        if (t < from - WRONG) { step = 0; from = 0; stays = length(0); }
        while (t >= from + stays) { from += stays; stays = length(++step); }
        return step == was ? NOTHING : runs && step == was + 1 && late < 3000 ? MOVED : SET;
    }
    bool due(int64_t now, bool host, bool moved) { if (!knows || !runs || !(moved || now - said >= WORD) || !(host || now - heard >= LONELY)) return false; said = now; return true; }      /* does he say it now: the host, and to the host whoever has not heard him for long (he may be the new one and know nothing) */
};

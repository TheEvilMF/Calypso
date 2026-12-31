// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* ELECTRIC CAGE online: which of the 18 places of an area a car comes back at. No game in here: tests/cage/places_bench.cpp plays it with several PCs and their delays.
 *
 * The title's own choice (00545C60) gives two who die at the same moment the same place, and counts nothing but the cars that drive. Here
 *   - a place another driver has just been given is out (his number and its time come with message 18h),
 *   - a place with a car near it is out,
 *   - of the good ones, the farthest first, each takes the one of his turn among those who wait (by their places in the match, which all PCs know): so two choose two places without a word between them.
 * What is still chosen twice (the other's death is not known here yet) the title sees itself at the end of the countdown (0046D920): the later one begins his last half second again and chooses anew. */
#include <cstdint>
#include <cmath>
namespace tm_cage_pick {
constexpr int SPOTS = 18; constexpr uint32_t FRESH = 3000 /* ms: so long the number of one who has come back counts as taken */, WAITS = 15000 /* ... of one who still waits: the computer drivers get theirs when they die */; constexpr float NEAR = 60 /* ft */, TOUCHES = 26;
struct Spot { float x, y, z; };
struct Car { bool drives = false /* on the map and alive */, waits = false /* dead, comes back */; float x = 0, y = 0, z = 0; int number = -1; uint32_t stamp = 0; };
inline float from(const Spot& s, const Car& c) { const float x = s.x - c.x, y = s.y - c.y, z = (s.z - c.z) * 2 /* a storey lower is another place */; return std::sqrt(x * x + y * y + z * z); }
/* How far the nearest car is from a place, without `me`. */
inline float room(const Spot& s, const Car* car, int cars, int me) { float d = 9999; for (int i = 0; i < cars; i++) if (i != me && car[i].drives) d = std::fmin(d, from(s, car[i])); return d; }
inline bool fresh(const Car& c, uint32_t now) { const int32_t age = (int32_t)(now - c.stamp); const int32_t most = (int32_t)(c.waits ? WAITS : FRESH); return c.number >= 0 && c.stamp && age < most && age > -most; }
/* `now`: the match's clock, the same on all PCs; old: the place of his last life. Always a number of 0 to 17. */
inline int pick(const Spot* spot, const Car* car, int cars, int me, uint32_t now, int old)
{
    float d[SPOTS]; bool out[SPOTS] = {}; int order[SPOTS], n = 0, turn = 0;
    for (int i = 0; i < cars; i++) { if (i == me) continue; if (fresh(car[i], now) && car[i].number < SPOTS) out[car[i].number] = true; if (i < me && car[i].waits) turn++; }      /* the turn is that of the driver's place, also when the other has a number: two who begin again together must not go on together for ever */
    for (int k = 0; k < SPOTS; k++) { d[k] = room(spot[k], car, cars, me); if (out[k]) continue; int at = n++; while (at > 0 && d[order[at - 1]] < d[k]) { order[at] = order[at - 1]; at--; } order[at] = k; }
    if (!n) { int best = 0; for (int k = 1; k < SPOTS; k++) if (d[k] > d[best]) best = k; return best; }      /* cannot be with 17 others, but never without an answer */
    int good = 0; while (good < n && d[order[good]] >= NEAR) good++;
    if (good > 1) for (int k = 0; k < good; k++) if (order[k] == old) { for (int j = k; j + 1 < good; j++) order[j] = order[j + 1]; order[good - 1] = old; good--; break; }      /* not twice at the same place, if there is another */
    if (!good) { int clear = 0; while (clear < n && d[order[clear]] >= TOUCHES) clear++; good = clear ? clear : 1; }
    return order[turn % good];
}
}   // namespace

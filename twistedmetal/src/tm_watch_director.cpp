// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The director: for somebody who watches a match and has his hands free (tm_watch.cpp). It looks at every car all the time (who is near an enemy, who loses health and to whom, who is about to go, who leads) and shows
 * the one most is happening to. It is slow on purpose: a picture stays for five seconds at least and is given up only for something clearly better, a wreck is looked at before the one who made it, nobody is shown who has just come
 * back. The last two of a match are in the picture together. As soon as the player chooses somebody or a camera himself it is off; its button brings it back.
 * TM_WATCH_LOG=1 says why it cuts.
 */
#include <cstdlib>
#include "tm_watch.h"
#include "tm_watch_in.h"
#include "tm_test_env.h"
using namespace tm_watch_in;

namespace {
constexpr double SHORTEST = 6, LONGEST = 14, BETTER = 1.4, BETTER_BY = 0.5, WRECK = 1.6, KILLER = 4.5, SHOWN = 15, BACK = 2, NEAR = 250, FORGETS = 2;      /* seconds; feet */
struct Mark { float had = -1; double lost = 0, gave = 0, near = 0, last = 0, lead = 0, sum = 0, unseen = 99 /* seconds since he was shown */, here = 0 /* since he is there */; int foe = -1, close = 0; } s_mark[PLACES];
bool s_on = true; double s_dead, s_least, s_one;      /* how long the one in the picture is a wreck; how long this picture stays at least; how long he is in the picture, whatever the camera */

double away(int i, int j) { return len(car(i).at - car(j).at); }
int side(int i) { return (int)(vm_read32(player((uint32_t)i) + P_SIDE) & 1u); }
bool person(int i) { return vm_read32(driver_of((uint32_t)i) + C_WHO) & 1u; }
int left()      /* LAST MAN STANDING: how many are not out yet; else more than anybody asks for */
{
    if (!lives(vm_read8(MODE))) return 99; int n = 0; for (uint32_t i = 0; i < PLACES; i++) n += seat((int)i) && (vm_read32(driver_of(i) + C_WHO) & 3u) && !lost_all(i) && !tm_watches(i) && vm_read32(player(i) + P_STATE) == 12u; return n;
}
void look(double dt)
{
    const bool two = sides(vm_read8(MODE)); const double fades = std::exp(-dt / FORGETS); const int32_t first = (int32_t)vm_read32(ORDER);
    for (int i = 0; i < (int)PLACES; i++) {
        Mark& m = s_mark[i]; m.unseen += dt; m.lost *= fades; m.gave *= fades; if (!car(i).there) { m.had = -1; m.here = 0; m.foe = -1; m.sum = 0; continue; } m.here += dt;
        m.near = 0; m.foe = -1; m.close = 0; double nearest = 1e9; for (int j = 0; j < (int)PLACES; j++) { if (j == i || !car(j).there || (two && side(i) == side(j))) continue; const double l = away(i, j); m.near += std::max(0.0, 1 - l / NEAR); m.close += l < 200; if (l < nearest) { nearest = l; m.foe = j; } }
        m.near = std::min(m.near, 2.0); if (nearest > 400) m.foe = -1; }
    for (int i = 0; i < (int)PLACES; i++) {
        Mark& m = s_mark[i]; if (!car(i).there) continue; const uint32_t v = vehicle((uint32_t)i); const float h = v ? health(v) : 0; if (m.had >= 0 && h < m.had) { m.lost += (m.had - h) / 0.3; if (m.foe >= 0) s_mark[m.foe].gave += (m.had - h) / 0.3; } m.had = h; }
    for (int i = 0; i < (int)PLACES; i++) {
        Mark& m = s_mark[i]; if (!car(i).there) continue; m.last = m.had < 0.25f && m.lost > 0.05; m.lead = (first == i ? 0.5 : 0) + (person(i) ? 0.5 : 0);
        const double s = m.near + 2 * std::min(m.lost, 1.0) + 2 * std::min(m.gave, 1.0) + 1.5 * m.last + m.lead - (i != followed() && m.unseen < SHOWN ? 1.5 : 0); m.sum += (s - m.sum) * (1 - std::exp(-dt / 0.4)); }
}
int best(int but)
{
    int k = -1; for (int i = 0; i < (int)PLACES; i++) if (i != but && car(i).there && s_mark[i].here > BACK && (k < 0 || s_mark[i].sum > s_mark[k].sum)) k = i;
    if (k < 0) for (int i = 0; i < (int)PLACES; i++) if (i != but && car(i).there) return i; return k;
}
/* How he is shown: two or more round him from above, one he fights over his shoulder or from behind him, one who is about to go from near by, one who stands still from all sides. Not the same twice. */
int kind(ppu_context* ctx, int i, int& foe)
{
    const Mark& m = s_mark[i]; const double l = m.foe >= 0 ? away(i, m.foe) : 1e9; const P3 to = m.foe >= 0 ? car(m.foe).at - car(i).at : P3{}; const bool ahead = m.foe >= 0 && dot(to, car(i).nose) > 0.75 * l, now = i == followed();
    struct Way2 { int way, foe; } k[6]; int n = 0; const auto may = [&](int w, int f) { k[n++] = { w, f }; };
    if (left() == 2 && m.foe >= 0 && l < 320) may(WIDE, m.foe); if (m.last) may(CLOSE, -1); if (m.foe >= 0 && l > 30 && l < 240 && !ahead) may(WIDE, m.foe); if (m.close >= 2) may(WIDE, -1); if (car(i).speed < 8 && l > 200) may(ORBIT, -1); if (n < 5) may(CHASE, -1); if (n < 6) may(now && way() == CHASE ? (int)WIDE : (int)CLOSE, -1);
    for (int a = 0; a < n; a++) { if (now && k[a].way == way()) continue; if (k[a].way != CHASE && k[a].way != CLOSE && room_for(ctx, i, k[a].way, k[a].foe) < 0.55) continue; foe = k[a].foe; return k[a].way; }
    foe = -1; return CHASE;
}
void take(ppu_context* ctx, int i, double least, const char* why)
{
    static const bool log = tm_test_env("TM_WATCH_LOG") && atoi(tm_test_env("TM_WATCH_LOG")); int foe = -1; const int was = followed(), k = kind(ctx, i, foe); if (log) { const Mark &m = s_mark[i]; fprintf(stderr, "[watch] director %d -> %d, %s%s, %s after %.1f s: near %.1f lost %.1f gave %.1f last %.0f = %.1f (was %.1f), %d there\n", was, i, way_name(k), foe >= 0 ? " with his enemy" : "", why, since_cut(), m.near, m.lost, m.gave, m.last, m.sum, was >= 0 ? s_mark[was].sum : 0, m.close); fflush(stderr); }
    show(ctx, i, k, foe); s_least = least; s_dead = 0;
}
}   // namespace

bool tm_watch_in::director_on() { return s_on; }
void tm_watch_in::director_set(bool on) { if (on != s_on) { fprintf(stderr, "[watch] director %s\n", on ? "on" : "off"); fflush(stderr); } s_on = on; if (on) { s_least = 0; s_dead = 0; } }
void tm_watch_in::director_reset() { s_on = true; s_dead = s_least = s_one = 0; for (Mark& m : s_mark) m = {}; }
void tm_watch_in::director_frame(ppu_context* ctx, double dt)
{
    static double held; look(dt); const int now = followed(); held += dt; { static int one = -1; if (now != one) { one = now; s_one = 0; } s_one += dt; } const auto next = [&](int i, double least, const char* why) { take(ctx, i, least, why); held = 0; };
    if (now < 0) { if (const int i = best(-1); i >= 0) next(i, SHORTEST, "the first"); return; }
    if (car(now).there) s_mark[now].unseen = 0;
    else {      /* the wreck, then who made it */
        s_dead += dt; if (s_dead < WRECK) return; const int k = killer(now); if (car(k).there) next(k, KILLER, "who did it"); else if (const int i = best(now); i >= 0) next(i, SHORTEST, "he is gone"); return; }
    s_dead = 0; if (pressed() > 0.35 && held > 1.2) { next(now, SHORTEST, "a wall"); return; }      /* another camera of the same one */
    if (held < s_least) return;
    const int i = best(now); const bool better = i >= 0 && s_mark[i].sum > BETTER * std::max(s_mark[now].sum, 0.0) + BETTER_BY;
    /* Nobody for long: the time counts that he is in the picture, a wall gives him another camera and no new time. Twice as long while he fights; of the last two always. */
    const bool stays = left() <= 2 || (s_mark[now].lost + s_mark[now].gave > 0.1 && s_one < 2 * LONGEST && s_mark[i < 0 ? now : i].sum <= 0.6 * s_mark[now].sum);
    if (better) next(i, SHORTEST, "more happens"); else if (held >= LONGEST || (!stays && s_one >= LONGEST)) next(i >= 0 && !stays ? i : now, SHORTEST, "long enough");
}

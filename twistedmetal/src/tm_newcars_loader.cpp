// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Mr. Slam's boom and bucket: how they move in the match. BCUS98106 1.06.
 *
 * His seven joints (boom, bucket, five pieces of the cylinders) are turned by clips of his own file, like a wheel. The animator of EVERY car (vehicle+0x5064) has a player for the clips 24, 227 and 228, which no car of the game has
 * and nobody plays (1D48C8 looks for them): a tool of ours puts his movements there. A clip says where every joint is, so nothing can come apart. What a clip has set stays when it is not
 * played any more (a car that has just come stands in the driving pose): whoever moves the bucket ends with the first place of clip 24, which is the driving pose.
 * All his movements stand in clip 24, one behind the other. The animator only adds players to its tree (676ED4), and the last one added covers the others: with the Road Breaker in 227 the arms stayed down in every
 * Grand Slam after the first Road Breaker, and the car hung in the air (2026-12-25).
 * Which clip and which place in it: the special (tm_newcars_slam.inc, slam_clip) says it, out of the same table the clips are made from.
 * The steps are those of the program for a turret (1D6C10): weight, place in the clip, on, and once into the pose. Each frame, on every PC, for his body only: a PC without his files has the lender's, whose file has no such clips.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_test_env.h"
#include "tm_eighteen.h"
#include "tm_newcars.h"

namespace {
constexpr uint32_t SLAM = 4, V_ANIMATOR = 0x5064u, V_STATE = 0x8Cu;
struct Player { int clip; uint32_t at; };
constexpr Player PLAYERS[] = { { 24, 0x458u }, { 227, 0x50Cu }, { 228, 0x520u }, { 74, 0x1ECu }, { 51, 0x20u }, { 52, 0x34u }, { 53, 0x48u }, { 54, 0x5Cu } };      /* Mr. Slam: only the first, ever, see above. Minion: all three at once, each moves joints of its own (turret, barrels, recoil). 74 is the title's own place for the shotgun's clip (seat and lid), used for the remote bomb, too (tm_newcars_crew.cpp). 51 to 54: the title's own places for fire, homing, power, napalm: Thumper's trunk opens by them for his towers */

bool play(ppu_context* ctx, uint32_t v, int clip, float phase)
{
    const uint32_t a = vm_read32(v + V_ANIMATOR); if (!a || vm_read32(v + V_STATE) != 4u) return false;
    for (const Player& p : PLAYERS) if (p.clip == clip) {
        const uint32_t q = a + p.at; if (!vm_read32(q + 4u)) return false;      /* the file has no such clip */
        FloatFrame f(ctx); f.callf(1.0, 0x00678A98u, q); f.callf(phase, 0x00678790u, q); f.call(0x00678928u, q, 1);
        if (!(vm_read8(q) & 0xFu)) f.call(0x00676ED4u, vm_read32(a + 8u), q, 0);
        return true; }
    return false;
}

/* TM_SLAM_TEST=<clip>[ <place 0..1>]: every Mr. Slam plays this clip for ever, or stands at this place of it. TM_SLAM_TEST=@<file>: the same words out of a file that may change while the game runs; "0" = as the special wants it. */
struct Test { bool on; int clip; float place; };
const Test& test(float d)
{
    static Test t{}; static const char* const env = tm_test_env("TM_SLAM_TEST"); static float wait; static bool read;
    if (!env || !*env || (read && *env != '@') || (wait -= d) > 0) return t;
    char s[64] = {}; read = true; wait = 1.f;
    if (*env == '@') { if (FILE* f = fopen(env + 1, "rb")) { fread(s, 1, sizeof s - 1, f); fclose(f); } } else snprintf(s, sizeof s, "%s", env);
    Test n{ false, 0, -1 }; n.on = sscanf(s, "%d %f", &n.clip, &n.place) >= 1 && n.clip; if (n.clip == 1) n.clip = 24;
    if (n.on != t.on || n.clip != t.clip || n.place != t.place) { t = n; fprintf(stderr, "[newcars] Mr. Slam's test: clip %d, %s\n", t.clip, !t.on ? "off" : t.place < 0 ? "for ever" : "held"); fflush(stderr); }
    return t;
}
}   // namespace

bool tm_newcar_clip(ppu_context* ctx, uint32_t v, int clip, float at) { return tm_newcar_body(v) && play(ctx, v, clip, at); }

/* A pair of wheels in the middle that the physics do not know: they spring between the first and the last wheel of their side, half way or `rear` of the way to the last one (0..1). The animator has two free places for it (+0x7B8, only car 904 loads clips 41.. there: 67DC0);
 * so ours are loaded here, the same steps: the clip by its number, the place, once into the pose. */
void tm_newcar_middle(ppu_context* ctx, uint32_t v, float rear)
{
    const uint32_t a = vm_read32(v + V_ANIMATOR), skel = a ? vm_read32(a + 8u) : 0; if (!skel || vm_read32(v + V_STATE) != 4u || !tm_newcar_body(v)) return;
    for (uint32_t side = 0; side < 2; side++) {
        const uint32_t q = a + 0x7B8u + 0x10u * side; if (!vm_read32(q + 4u)) {
            Frame f(ctx); const int32_t i = (int32_t)f.call(0x0067CB30u, skel, 41u + side); const uint32_t clip = i < 0 ? 0 : f.call(0x0067CC68u, skel, (uint32_t)i); if (!clip) return;
            f.call(0x006790B4u, q, clip); f.call(0x00676ED4u, skel, q, 0); fprintf(stderr, "[newcars] middle wheel %u of %08X springs\n", side, v); }
        const uint32_t w = v + 0x59F0u + 0x330u + 2u * side * 0x160u; const float a_ = tm_float(w), b_ = tm_float(w + 0x160u), p = rear == .5f ? .5f * (a_ + b_) : (1 - rear) * a_ + rear * b_; tm_float(q + 8u, p < 0 ? 0 : p > 1 ? 1 : p); }
}

void tm_newcar_loader(ppu_context* ctx, uint32_t v, float d, int clip, float phase)      /* vehicle +0x54 (tm_newcars_special.cpp), every Mr. Slam, each frame */
{
    const TmNewCar* c = tm_newcar_body(v); if (!c || c->entry->special != TM_SPECIAL_SLAM) return;
    /* One place for each vehicle. Vehicles go and new ones come at other addresses, match after match: a new one takes the place that has not been asked for the longest. */
    struct Slot { uint32_t v, animator, asked; float t; bool said, moved; }; static Slot s_all[TM_DRIVERS]; static uint32_t s_asked; Slot* s = &s_all[0]; for (auto& q : s_all) if (q.v == v) { s = &q; break; } else if (q.asked < s->asked) s = &q;
    if (s->v != v || s->animator != vm_read32(v + V_ANIMATOR)) *s = Slot{ v, vm_read32(v + V_ANIMATOR) }; s->asked = ++s_asked;
    const Test& t = test(d); s->t += d; bool ok = true;
    if (t.on) { const float whole = 14; clip = t.clip; phase = t.place >= 0 ? t.place : s->t / whole - (float)(int)(s->t / whole); }
    if (clip) { ok = play(ctx, v, clip, phase); s->moved = ok; }
    else if (s->moved) { play(ctx, v, 24, 0.f); s->moved = false; }
    if (!s->said && clip) { s->said = true; fprintf(stderr, "[newcars] Mr. Slam at %08X: animator %08X, clip %d %s\n", v, s->animator, clip, ok ? "plays" : "is not there"); fflush(stderr); }
}

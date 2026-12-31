// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The frame rate (tm_rate.h): how much of 1/30 s each picture is, and the rules that remember something.
 *
 * TM_RATE  1 or not set: on. 0: off, the game counts its pictures as it does on the console. key: on, and F9 switches while
 *          the game runs. ab: on in setting 1 of TM_AB, off in setting 0 (to measure what the rules cost).
 * With a limit of 30 or fewer pictures a second (LD_FPS_LIMIT, PC OPTIONS) the rules are off too: that is the console's game. */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_moves.h"
#include "tm_rate.h"
#include "tm_test_env.h"

extern "C" {
int      tm_ab_phase(void);                     /* hle_extra.cpp */
double   rsx_live_draw_fps_limit(void);         /* 0 none, below 0 not known yet */
int      cellPad_key_down(int key);
uint32_t cellGcm_flips_queued(void);            /* pictures the game has given to the graphics chip's queue */
uint32_t cellGcm_flips_reached(void);           /* and those the chip is through with */
tm_rate_state tm_rate_now = { 1.0, 1.0, 0.5, 0.0, 1u, 0u, 0u };
}

/* The game's own: the number of the picture; its clock in seconds (double), and that clock's scale (1 in every match).
 * The slow motion after a big kill and at the end is another number, f32[0x00F558D4] (0x573750 counts it down; 42 places ask 0x573930 and multiply their step with it, as 0x664424). It slows what moves, NOT the clock: the
 * match's timer f32[0x016519E8] takes the plain seconds of the last picture (0x2C4138 f64[0x017DFE70], added at 0x2C4930; the HUD shows it, 0x29169C), and so does the clock here (0x4EF1B4). Read in 1.06 and measured
 * in the original program without any rule of ours: 3.000 s of the clock in 3 s (our notes, 904, 905, 910), the same with our rules at 30, 60 and 165 (910_rules). */
static constexpr uint32_t PICTURE = 0x017DFE60u, CLOCK = 0x017DFD70u, SCALE = 0x017DFD94u;
/* One long picture (a file, another program) moves the game on by no more than this. With the 8/60 s of the original the cars,
 * pressed through their springs, would jump and lose half their speed. */
static constexpr double LONGEST = 1.0 / 20;
/* From here on a picture is a whole 1/30 s: a limit of 30 gives 33.2 to 33.5 ms, never just 1/30 s. */
static constexpr double WHOLE = 0.97;

static double passed;                           /* 1/30 s so far, in the game's numbers of pictures */
static float as_float(uint32_t w) { float f; memcpy(&f, &w, 4); return f; }
static double game_now() { const uint64_t w = vm_read64(CLOCK); double d; memcpy(&d, &w, 8); return d; }
template<class T> static void put(T& to, T v) { __atomic_store(&to, &v, __ATOMIC_RELAXED); }
static bool rules() { return tm_rate_now.since != 0; }      /* on at all; tm_rate_on: and this picture is shorter than 1/30 s. What goes on over several pictures asks here, for a rate that comes by 30 now and then */

static void near_store(void);
static void springs(double k);
static void pickups(double k);
static void crane(double k);
static void flames(double k);

static bool wanted()
{
    static int mode = -1; static bool on = true, held;
    if (mode < 0) { const char* e = getenv("TM_RATE"); mode = !e || !*e ? 1 : *e == 'a' ? 2 : *e == 'k' ? 3 : atoi(e) != 0; }
    if (mode == 3) {
        const bool down = cellPad_key_down(0x78 /* F9 */) != 0;
        if (down && !held) { on = !on; fprintf(stderr, "[rate] F9: %s\n", on ? "on" : "off, the game counts pictures"); }
        held = down;
    }
    double limit = rsx_live_draw_fps_limit();
    if (limit < 0) { const char* e = getenv("LD_FPS_LIMIT"); limit = e ? atof(e) : 0; }
    return (mode == 2 ? tm_ab_phase() != 0 : mode == 3 ? on : mode == 1) && !(limit >= 10 && limit <= 30.5);
}

/* Where the game has the seconds since the last picture (4EF048, once a picture, on the main thread): they go on as this
 * returns them. places: how many the list has. */
extern "C" double tm_rate_clock(double seconds, uint32_t places)
{
    static double sum;
    near_store();
    const bool on = wanted(); const double before = tm_rate_now.k; const uint32_t raw = vm_read32(PICTURE) + 1u;     /* (it is counted right after this) */
    static bool said; if (!said) { said = true; fprintf(stderr, "[rate] %u places of the game go by time instead of pictures, now %s (TM_RATE)\n", places, on ? "on" : "off"); }
    if (!on) {
        passed = raw - tm_rate_now.behind; sum = 0;
        put(tm_rate_now.k, 1.0); put(tm_rate_now.ratio, 1.0); put(tm_rate_now.half, 0.5); put(tm_rate_now.since, 0.0);
        put(tm_rate_now.tick, 1u); put(tm_rate_now.uneven, 0u); springs(1); pickups(1); crane(1); flames(1);
        return seconds;
    }
    seconds = std::min(seconds, LONGEST);
    double k = seconds * 30; k = k >= WHOLE ? 1 : std::max(k, 0.001);
    const uint32_t was = (uint32_t)passed; passed += k; const uint32_t is = (uint32_t)passed;
    sum += seconds; if (is != was || tm_rate_now.since == 0) put(tm_rate_now.since, sum);
    if (is != was) sum = 0;
    put(tm_rate_now.k, k); put(tm_rate_now.ratio, k / before); put(tm_rate_now.half, 1 - pow(0.5, k));
    put(tm_rate_now.tick, (uint32_t)(is != was)); put(tm_rate_now.behind, raw - is); put(tm_rate_now.uneven, (uint32_t)(k != 1 || before != 1)); springs(before); pickups(k); crane(k); flames(k);
    return seconds;
}

/* The sum of the ticks of 1/60 s since the start is a single number, and after some hours small steps no longer fit into it: the
 * blinks that go by it would run up to a half too fast or too slow. The sum is kept here and the game gets it rounded. */
extern "C" double tm_rate_sum(double old, double step)
{
    static double sum; static float given;
    sum = (tm_rate_on() && (float)old == given ? sum : old) + step; return given = (float)sum;
}

/* The game counts whole milliseconds and loses the rest of each picture: 33 of 33.3 at 30, 6 of 6.06 at 165, 3 of 3.3 at 300.
 * Here a picture brings its part of what a whole one would have brought, and the rest is kept. which: the game's clock, the menus'. */
extern "C" uint32_t tm_rate_ms(double ms, uint32_t cut, uint32_t which)
{
    static double rest[2]; double& r = rest[which & 1]; const double k = tm_rate_now.k;
    if (!rules()) { r = 0; return cut; }
    r += floor(ms / k) * k; const double n = floor(r); r -= n; return (uint32_t)(int32_t)n;
}

/* A time that ran out at the end of a picture: how long that was at 30 pictures a second (29.97 on the console, so 0.2 s are 6 of
 * them), in the game's clock. left: what the time before this one had left, 0 or less: by so much it ran
 * over its end (at most a picture), and that is taken off, or every shot of a row would come half a picture late. */
static double whole_pictures(double seconds, double left)
{
    double scale = as_float(vm_read32(SCALE)); if (!(scale > 0.01)) scale = 1;
    const double picture = scale / 30, n = ceil(seconds * 29.97 / scale - 0.001) * picture;
    return left <= 0 && left > -tm_rate_now.k * picture - 1e-6 && n > 1.2 * picture ? n + left : n;
}
/* A moment in the future is stored (now + a time): a weapon may shoot again then. old: the moment that stood there. */
extern "C" double tm_rate_moment(double at, uint32_t old)
{
    const double now = game_now(), time = at - now;
    return rules() && time > 0.002 && time < 60 ? (double)(float)(now + whole_pictures(time - 0.0005, as_float(old) - now)) : at;
}
/* A time that runs down is wound up again: shots one after the other. old: what was left of it. */
extern "C" double tm_rate_again(double seconds, uint32_t old)
{
    return rules() ? (double)(float)whole_pictures(seconds, as_float(old)) : seconds;
}

/* Tasks of the game that wait for a number of pictures (4EEA..). due: the number of the picture they wait for. One or two mean the
 * next pictures, at any rate. More are a time: the task gets the number of the 1/30 s then, in sixteenths, with the highest bit set,
 * which no picture's number has. It is compared for some 700 tasks a picture (4EED84). */
extern "C" uint64_t tm_rate_later(uint64_t due, uint32_t now)
{
    const int32_t wait = (int32_t)((uint32_t)due - now);
    return wait <= 2 || !rules() ? due : 0x80000000u | (uint32_t)((passed + wait) * 16);
}
extern "C" uint32_t tm_rate_is_due(uint32_t due) { return passed + tm_rate_now.k / 2 >= (due & 0x7FFFFFFFu) / 16.0 ? 0u : 0xFFFFFFFFu; }

/* The store of near textures reads files into room that copies of the picture before made free, and waits one picture for them. On
 * the console that was always enough; here until the chip is through with that picture, or what the copies move is already the new
 * file (textures in pink and noise, strips of other pictures). At 30 as well: the game goes on as soon as the chip begins that
 * picture. State 5 = read now, 7 = nothing this time, it asks again with the next. 60 pictures: never for good.
 * TM_NEAR_TEX_WAIT=0: only while the rules are on. */
static uint32_t files_after, files_waited; static int files_always = -1;
extern "C" void tm_rate_files(void) { files_after = cellGcm_flips_queued() + 1; files_waited = 0; }
extern "C" uint32_t tm_rate_files_wait(uint32_t state)
{
    if (files_always < 0) { const char* e = getenv("TM_NEAR_TEX_WAIT"); files_always = !e || atoi(e) != 0; }
    return state == 5 && (files_always || rules()) && (int32_t)(cellGcm_flips_reached() - files_after) < 0 && files_waited++ < 60 ? 7 : state;
}

/* The same store has moved its textures together. Its new number was the old one less those it took away; one that was taken away and
 * did not stand on the list (a wrong age, `least` at 3CB2E4) made it too small. list: how many stand there now. */
extern "C" uint64_t tm_rate_listed(uint64_t count, uint32_t list)
{
    static int said;
    if ((uint16_t)count != (uint16_t)list && said++ < 8)
        fprintf(stderr, "[near-tex] PROBLEM: the store counts %d textures and has %u on its list\n", (int16_t)count, list);
    return list;
}

/* The same store, making room. It looks for textures that are far away (3CB170) and sorts them by how long ago they were drawn, in
 * whole ticks of 1/60 s. One that was drawn in this very tick has the age 0 and gets no place in the list, but is counted: what is
 * thrown out for it is whatever stands in that place from an earlier time. Then the store counts more room free than there is, and
 * a texture less than it has: the next files go over others, and behind the end of the store over the level's own textures, which
 * stay wrong until the match ends (roads, walls and signs in violet, stripes, noise). On the console a picture is two ticks and no
 * age is 0; above 60 pictures a second it is a matter of chance. So here, between the two steps, the count becomes that of the list,
 * and the store wants only what fits into that room; the others get their turn some pictures later. (Since `least` at 3CB2E4 no age is
 * 0 above 60 either: this is the net below it.)
 * TM_NEAR_TEX_AGE=0: as the console's code does it, only said. */
static void near_store(void)
{
    constexpr uint32_t S = 0x01768FA0u, STATE = S + 0x6A58, OUT = S + 0x58C4, WANT = S + 0x5804, SIZE = 0x1C00000u;
    static int fix = -1, broken, times; static bool wrong;
    const uint32_t state = vm_read32(STATE), base = vm_read32(S + 0x5A48), left = vm_read32(S + 0x6A5C);
    if (!base || (state != 2 && state != 3)) return;
    if (fix < 0) { const char* e = getenv("TM_NEAR_TEX_AGE"); fix = !e || atoi(e) != 0; }
    if (state == 2) {                           /* at rest: what is counted free is what lies behind the last texture */
        const uint32_t behind = SIZE - (vm_read32(S + 0x6A54) - base); const bool now = left != behind;
        if (now && !wrong && broken++ < 20) fprintf(stderr, "[near] BROKEN: the store of near textures counts %d KB free and has %d, picture %u\n", (int32_t)left / 1024, (int32_t)behind / 1024, vm_read32(PICTURE));
        wrong = now; return;
    }
    const auto size = [](uint32_t entry) { const uint32_t t = vm_read32(entry + 4); return vm_read32(t + 0x10) + vm_read32(t + 0x14); };
    const uint32_t count = vm_read16(S + 0x6A6A); uint32_t n = 0, room = left, want = vm_read16(S + 0x6A64), need = vm_read32(S + 0x6A60);
    for (; n < count && vm_read32(OUT + 12 * n); n++) room += size(OUT + 12 * n);
    if (n == count) return;
    if (fix) {
        while (want && (int32_t)need > (int32_t)room) need -= size(WANT + 12 * --want);
        vm_write16(S + 0x6A6A, (uint16_t)n); vm_write16(S + 0x6A64, (uint16_t)want); vm_write32(S + 0x6A60, need);
        if (!want) vm_write32(STATE, 2u);
    }
    if (++times < 6 || (!fix && times < 60) || times % 500 == 0) fprintf(stderr, "[near] %u of %u textures to be thrown out are not in the list (drawn in this tick), picture %u, time %d%s\n", count - n, count, vm_read32(PICTURE), times, fix ? ": left out" : "");
}

/* The clown's head on Sweet Tooth's car, and loose parts of any car: how far they lean comes from a weight on a spring that the car
 * drags along (87A90; two a car, at +8550 and +8690). The spring takes the same step in every picture, however long that was, and
 * then the weight goes on by its whole speed, which is therefore a way per PICTURE. At 150 pictures a second the head hardly leaned
 * any more (.02 in a turn where the console has .47), and as no two pictures are of one length, it jumped to and fro in every one.
 * Here, before the cars move: the forces are the part k of their own, so the speed stays a way per 1/30 s, and the weight begins
 * where it would have been 1/30 s before the place it is about to reach, so that the game's whole step ends at the right one, and
 * the spring is as long as the console's when the force is worked out. With k = 1 nothing is touched.
 * k is that of the picture BEFORE: the spring hangs on the place the car reached then (with this picture's k the weight was ahead or
 * behind by the difference of the two, and the head still trembled along the way).
 * x: the place, u: the speed, +124: the step, +128 to +134: stiffness, damping, weight, air (their own values: table F3C190).
 * TM_SPRINGS=0: as the console's code does it; 2: four seconds so, four seconds so. TM_SPRING_LOG=1: how the first car's leans,
 * picture by picture. */
static void springs(double k)
{
    struct Spring { uint32_t at; float base[3], put[3], u[3]; }; static Spring all[2 * TM_DRIVERS];
    static const int mode = []{ const char* e = getenv("TM_SPRINGS"); return e ? atoi(e) : 1; }(); static const bool say = getenv("TM_SPRING_LOG") != nullptr;
    const bool fix = mode == 2 ? fmod(passed, 240) >= 120 : mode != 0; const double picture = k; if (!fix) k = 1;
    const auto write = [](uint32_t to, float f) { uint32_t w; memcpy(&w, &f, 4); vm_write32(to, w); };
    for (uint32_t i = 0; i < 2 * TM_DRIVERS; i++) {
        const uint32_t car = vm_read32(0x012BB0F0u + 4 * (i / 2)), at = car + 0x8550u + 0x140u * (i % 2); Spring& s = all[i];
        if (car < 0x10000u || vm_read32(at) != car + 0x59F0u) { s.at = 0; continue; }           /* no car, or it was not made yet */
        float x[3], u[3]; for (uint32_t j = 0; j < 3; j++) x[j] = as_float(vm_read32(at + 0x50 + 4 * j)), u[j] = as_float(vm_read32(at + 0x60 + 4 * j));
        if (say && i == 0) {
            const uint32_t now = at + 0x80 + 0x10 * std::min(vm_read32(at + 0x120), 9u);
            fprintf(stderr, "[spring] %d k %.4f lean %.5f %.5f %.5f speed %.3f %.3f %.3f\n", fix, picture, as_float(vm_read32(now)), as_float(vm_read32(now + 4)), as_float(vm_read32(now + 8)), u[0], u[1], u[2]);
        }
        if (k == 1 && !s.at) continue;
        /* a car that did not move since the last picture (it waits, or the game does) still has what was put there: begin from the same place */
        const bool same = s.at == at && !memcmp(x, s.put, sizeof x) && !memcmp(u, s.u, sizeof u);
        if (!same) memcpy(s.base, x, sizeof x);
        const double back = (1 - k) * (1 + (double)as_float(vm_read32(at + 0x124)));
        for (uint32_t j = 0; j < 3; j++) { s.u[j] = u[j]; s.put[j] = (float)(s.base[j] - back * u[j]); if (memcmp(&s.put[j], &x[j], 4)) write(at + 0x50 + 4 * j, s.put[j]); }
        for (uint32_t j = 0; j < 4; j++) write(at + 0x128 + 4 * j, (float)(as_float(vm_read32(0x00F3C190u + 24 * (i % 2) + 4 + 4 * j)) * k));
        s.at = k == 1 ? 0 : at;
    }
}

/* The things to pick up (weapons, health, turbo) all turn by one matrix (+2400 in their list 011FC3B0), and 15CFD0 turns that by the same step in
 * every picture, however long that was: once round in 4.2 s on the console, in .76 s at 165 pictures a second. The step (.05, about the axis that
 * points up) stands at 011FE770 since the start of the program: here it becomes the part k of itself. With k = 1 it is the game's own, to the bit. */
static void pickups(double k)
{
    constexpr uint32_t STEP = 0x011FE770u; static float base[2], own[2] /* cosine, sine */; static double turn;
    const float now[2] = { as_float(vm_read32(STEP)), as_float(vm_read32(STEP + 0x10)) };
    if (memcmp(now, own, sizeof own)) { memcpy(base, now, sizeof base); memcpy(own, now, sizeof own); turn = fabs((double)now[0] * now[0] + (double)now[1] * now[1] - 1) < 1e-3 ? atan2(now[1], now[0]) : 0; }
    if (turn == 0) return;
    own[0] = k == 1 ? base[0] : (float)cos(turn * k); own[1] = k == 1 ? base[1] : (float)sin(turn * k); if (!memcmp(now, own, sizeof own)) return;
    const auto write = [](uint32_t to, float f) { uint32_t w; memcpy(&w, &f, 4); vm_write32(to, w); };
    write(STEP, own[0]); write(STEP + 4, -own[1]); write(STEP + 0x10, own[1]); write(STEP + 0x14, own[0]);
}

/* The crane with the clown's head, last fight of the story (level 13, the boss at 00FAFED0). What turns it after the player and lifts the head (3F958, 3F5A0, 3F220, 3EF90,
 * 3EAC0) goes a fixed step in every picture: a 400th of a round, so 27 degrees a second on the console and 149 at 165 pictures a second; and its swaying (up to .005 of a round times a
 * sine, +6DEC and its goal +6DF4) was added in every picture too. A player told of it: with the helicopter the head could not be reached any more. The steps stand as numbers in front of
 * the code; here they become the part k of themselves, as the pickups' step above. Three of them also are the least step of the smoothing behind them (63F9C0), which has the time in it
 * already (2k of it): with half of the number that comes out as k of the whole. In all other levels, and with k = 1, the game's own numbers stand there. TM_CRANE=0: as the title has it. */
static void crane(double k)
{
    constexpr uint32_t SWAY = 0x00FB6CBCu, GOAL = 0x00FB6CC4u, FIRST = 0x00F37590u; struct Step { uint32_t at; bool half; float base; };
    static Step all[] = { { 0x3F940u, false, 0 }, { 0x3F580u, false, 0 }, { 0x3F200u, true, 0 }, { 0x3EF80u, true, 0 }, { 0x3EAA0u, true, 0 } };
    static const bool off = []{ const char* e = getenv("TM_CRANE"); return e && *e == '0'; }(); static double had = 1, sway, goal; static float gave[2];
    const auto f = [](uint32_t at) { return as_float(vm_read32(at)); }; const auto write = [](uint32_t to, float v) { uint32_t w; memcpy(&w, &v, 4); vm_write32(to, w); };
    const bool here = !off && (vm_read32(0x016519D4u) >> 8 & 0xFF) == 0x13; if (!here) k = 1; if (!here && had == 1 && !gave[0]) return;
    for (Step& s : all) { if (!s.base) s.base = f(s.at); write(s.at, k == 1 ? s.base : (float)(s.base * (s.half ? std::max(k, .5) : k))); }
    if (!here) { had = 1; gave[0] = gave[1] = 0; return; }      /* the boss is made anew with the next start of the level */
    /* what the game has put there since the last picture is a whole one, unless it only went on from the part that stood there */
    const float s = f(SWAY), g = f(GOAL); if (g != gave[1] || !gave[1]) goal = g; if (!gave[0] || s == f(FIRST)) sway = s; else if (s != gave[0]) sway = s / had;
    write(SWAY, gave[0] = (float)(sway * k)); write(GOAL, gave[1] = (float)(goal * k)); had = k;
}

/* The flame throwers (Crimson Fury, Kamikaze, the Limo; two bosses): 16 records at 018C5570, B0 bytes each. A flame is a row of balls of fire that fly from the muzzle to its end in 1.5 s; the picture is
 * made of them, and the ray that finds what burns goes from the newest to the oldest. 578458 puts ONE ball more into the row in every picture and has room for 96: on the console 45 fly at a time. From 65
 * pictures a second on the row was full before the first ball had reached the end, and until that one burnt out none came any more: a gap grew at the muzzle for up to 0.9 of every 1.5 s, and the flame came
 * in puffs. A car in the gap did not burn until the ray met something or the row had room again. So a ball stays only when about 1/30 s has gone since the one before it: of two times to
 * put it the nearer one, for a rate just above 30. The newest is always at the muzzle: where a ball is taken away, 578458 puts a new one in this same picture. TM_FLAMES=0, for our tests only: a ball in every picture. */
static void flames(double k)
{
    static const bool off = []{ const char* e = tm_test_env("TM_FLAMES"); return e && *e == '0'; }(); if (k == 1 || off) return;
    constexpr uint32_t FLAMES = 0x018C5570u, ROW = 0x84u, USED = 0x99u, COUNT = 0x1665u, BALL = 0x30u, AGE = 0xCu; constexpr double LIFE = 1.5;
    for (uint32_t f = FLAMES; f < FLAMES + 16 * 0xB0u; f += 0xB0u) {
        const uint32_t row = vm_read8(f + USED) ? vm_read32(f + ROW) : 0, n = row ? vm_read8(row + COUNT) : 0; if (n < 2 || n > 96) continue;
        const uint32_t last = row + BALL * (n - 1); const double gap = (as_float(vm_read32(last - BALL + AGE)) - as_float(vm_read32(last + AGE))) * LIFE * 30;      /* in 1/30 s */
        if (gap >= 0 && gap < .99 - k / 2) vm_write8(row + COUNT, (uint8_t)(n - 1));
    }
}

/* Wheels near the ground: a car loses a tenth of its speed along the ground's normal, once a picture. One that leaves the ground
 * fast (a jump: 70 units a second) was too high for that after one picture of the console, after nine at 200 a second: it loses
 * only what the console's pictures take until it has risen by 2.2 units. A quarter of a picture less, because at 30 it starts 2
 * units a second faster, by the whole step of gravity that the springs hold: so a jump is 15 units high at every rate.
 * kept: 0.9; up: the speed along the normal. */
extern "C" double tm_rate_ground(double kept, uint32_t car, double speed, const ppu_vr* normal)
{
    struct Leaving { uint32_t car; double left; bool parts; }; static Leaving all[32];
    const double k = tm_rate_now.k, up = tm_rate_lane(normal, 2) < 0 ? -speed : speed;
    Leaving* l = std::find_if(all, all + 32, [car](const Leaving& x) { return x.car == car; });
    if (!(up > 20)) { if (l != all + 32) l->car = 0; return k == 1 ? kept : (double)(float)pow(kept, k); }
    if (l == all + 32) {
        l = std::find_if(all, all + 32, [](const Leaving& x) { return !x.car; }); if (l == all + 32) l = all + car / 16 % 32;
        *l = { car, std::max(1.0, ceil(2.2 / (up / 30))) - 0.25, false };
    }
    /* (only whole pictures so far: the console's way, the game itself sees when the car is too high) */
    l->parts |= k != 1; if (!l->parts) { l->left = std::max(l->left - 1, 0.0); return kept; }
    const double part = std::min(k, l->left); l->left -= part; return (double)(float)pow(kept, part);
}

/* Two things push into each other: the physics tells of it in each of its steps, one a picture, and for each touch that is hard enough
 * a sound starts (a thrown car, 107D78: up to eight a picture, a hundred a second at 165). All touches of the first picture are heard,
 * then none until 1/30 s has gone. speed: how hard; enough: from where on it sounds; who: the thing. Gives the speed back, or 0. */
/* The large motors of the pads: 5C288C adds what the game asks for to 0191643D + F4*pad (up to 255), and at 10D970 the vibration takes that and
 * sets it to 0. On the console this is all that ONE picture asked for; that call goes by time (rate_places.txt), so here it would be the sum of all
 * pictures of a 1/30 s, and something that shakes in every picture (a boss close by, scraping along a wall) stood at full strength for good at 200
 * pictures a second. This is called right before it, in every picture, where the game asks which pads are there (5C2590, cellPadGetInfo2, its only
 * call): the picture that asked for the most counts. TM_SHAKE_LOG=1 tells what that changes. */
extern "C" void tm_rate_pads(void)
{
    static uint8_t most[7]; const bool tick = tm_rate_now.tick != 0;
    static const bool say = getenv("TM_SHAKE_LOG") != nullptr; static unsigned long long asks, sum, given;
    for (uint32_t pad = 0; pad < 7; pad++) {
        const uint32_t at = 0x0191643Du + 0xF4u * pad; const uint8_t asked = vm_read8(at), give = tick ? std::max(most[pad], asked) : 0;
        most[pad] = tick ? 0 : std::max(most[pad], asked);
        if (give != asked) vm_write8(at, give);
        if (say && (asked || give)) { asks += asked != 0; sum += asked; given += give; if (asked && !(asks & 63)) fprintf(stderr, "[shake] pad %u: %llu pictures asked, %llu in all, %llu given; now %u, motor %u\n", pad, asks, sum, given, asked, vm_read8(at - 8u)); }
    }
}

extern "C" double tm_rate_blow(double speed, double enough, uint32_t who)
{
    struct Heard { uint32_t who; double last, next; }; static Heard all[8]; static uint32_t place;
    if (!rules() || !(speed >= enough)) return speed;
    Heard* h = std::find_if(all, all + 8, [who](const Heard& x) { return x.who == who; });
    if (h == all + 8) h = all + place++ % 8, h->who = who, h->last = passed + 1;
    if (passed < h->last) h->last = -1, h->next = 0;          /* a new one, or the clock has begun again */
    if (passed == h->last) return speed;
    if (passed < h->next - 1e-6) return 0;
    h->last = passed; h->next = (passed < h->next + 1 ? h->next : passed) + 1; return speed;
}

/* Steering (89A78): while the angle of the wheels has another sign than the wish (none counts as right) they go the fast share, 0.25,
 * of the way per picture, then the slow one, 0.05. To the left from straight ahead the fast one is just one picture, and that makes
 * most of the way: here it lasts 1/30 s, and the picture in which that ends takes a part of each. */
extern "C" double tm_rate_turn(double share, double wish, uint32_t car)
{
    struct Turn { uint32_t car; int side; double until; }; static Turn all[32];
    const double k = tm_rate_now.k, begin = passed - k, fast = as_float(vm_read32(0x00F3AD84u)); const int side = (wish > 0) - (wish < 0);
    Turn* t = std::find_if(all, all + 32, [car](const Turn& x) { return x.car == car; });
    if (t == all + 32) t = std::min_element(all, all + 32, [](const Turn& a, const Turn& b) { return a.until < b.until; });
    if (t->car != car || t->side != side) *t = { car, side, 0 };
    if (!rules() || !side) return share;
    if (share == fast) { if (t->until < begin + 1e-6) t->until = begin + 1; return share; }
    const double part = std::min((t->until - begin) / k, 1.0);
    return part > 1e-6 ? (double)(float)(1 - pow(1 - fast, part) * pow(1 - share, 1 - part)) : share;
}

/* The hearse's coffin (shot, 100CE8) goes along a way that was worked out before (path: +70 places, 80 bytes each from +1D0, 1/30 s from
 * one to the next), and the game shows it at a place per picture. Here +74 has gone on with this 1/30 s, and the coffin is between
 * that place and the one before it, as far as the 1/30 s has got. Where it was in the last picture is what the game measures its way
 * by. Between two places that look another way (it hits a wall) it keeps the first one's look. The last place but one is where the
 * physics take it. */
extern "C" void tm_rate_path(uint32_t path, uint32_t shot)
{
    if (!rules()) return;
    const double last = (double)(int32_t)vm_read32(path + 0x70) - 2, now = std::min((double)vm_read32(path + 0x74) - 1 + passed - floor(passed), last);
    const auto part = [path](double t, uint32_t at) {
        t = std::max(t, 0.0); const uint32_t i = (uint32_t)t, from = path + 0x1D0 + i * 0x50 + at; const double f = t - i, a = as_float(vm_read32(from));
        return f > 0 ? a + (as_float(vm_read32(from + 0x50)) - a) * f : a; };
    const auto put = [](uint32_t to, double x) { const float f = (float)x; uint32_t w; memcpy(&w, &f, 4); vm_write32(to, w); };
    const uint32_t body = vm_read32(shot + 0x3D4); double look[3][3]; bool turns = true;
    for (uint32_t j = 0; j < 3; j++) { put(shot + 0x100 + 4 * j, part(now - tm_rate_now.k, 0x30 + 4 * j)); put(body + 0x40 + 4 * j, part(now, 0x30 + 4 * j)); }
    for (uint32_t i = 0; i < 3; i++) {
        double size = 0; for (uint32_t j = 0; j < 3; j++) { look[i][j] = part(now, 0x10 * i + 4 * j); size += look[i][j] * look[i][j]; }
        turns &= size > .95; for (double& x : look[i]) x /= sqrt(size);         /* (half way between two that are 25 degrees apart) */
    }
    if (turns) for (uint32_t i = 0; i < 3; i++) for (uint32_t j = 0; j < 3; j++) put(body + 0x10 + 0x10 * i + 4 * j, look[i][j]);
}

/* What the game moves by hand (roller coaster, trains, lifts, doors, the big wheel, the second hull of large vehicles, parts of the
 * bosses): it knows where the body has to be and takes the way there through this picture's time for its speed (BC4400, Havok's
 * applyHardKeyFrame). But most of these places are those of the end of the LAST picture, so the way is that one's. With pictures of
 * one length that is the same. Behind a long picture (1/20 s, then 1/165 s) a part got 8 times its speed, some 2,000 ft/s, and up to
 * twice its speed with every ordinary unevenness; what is moved once in 1/30 s got 5 times its speed in one picture, then none.
 * Here a body has the speed of its place over the last 1/30 s or so, and of what it is behind it makes up a share: a third of what
 * belongs to this picture when that is short, all of it with k = 1, which is the game's own rule.
 * A body that the game has PUT somewhere (it is not where its speed has taken it) starts anew there, without the speed of its old way.
 * The last boss's truck drives round the desert, and for the fight inside it the game puts it back to its start, drives it once more
 * (way 0, so speed 0) and never again. With the old speed left in that one time the 151 bodies of its obstacle course went off at
 * 30 ft/s while the picture stood still, and the player fell through a course that was a mile away. (After "try again" the truck had
 * not driven yet, so the course was there.)
 * pictures: how many of these a second, in the game's time. v: speed and spin that make the whole way, and what they become. at: its middle. */
static void drive(uint32_t body, double pictures, float v[6], const float at[3])
{
    struct Part { uint32_t body, last; double sum[6], time, left[6], at[3], goes[3]; }; static Part all[256]; /* the last boss's truck alone has 151 */
    static uint32_t of; static double now, before;
    const uint32_t picture = vm_read32(PICTURE); const double k = tm_rate_now.k, dt = 1 / pictures;
    if (of != picture) { before = picture - of == 1 ? now : dt; now = dt; of = picture; }
    Part* p = std::find_if(all, all + 256, [body](const Part& x) { return x.body == body; });
    if (p == all + 256) p = std::max_element(all, all + 256, [picture](const Part& a, const Part& b) { return picture - a.last < picture - b.last; });
    if (p->body == body && p->last == picture) return;      /* a second time in one picture: the game's way */
    bool goes_on = p->body == body && picture - p->last == 1;
    if (goes_on) {
        double off = 0, far = 0; const double t = std::max(before, dt);
        for (int j = 0; j < 3; j++) { const double d = at[j] - p->at[j] - p->goes[j] * t; off += d * d; far += p->goes[j] * p->goes[j]; }
        goes_on = sqrt(off) < 10 + 2 * sqrt(far) * t;       /* (the physics' step is not to the hair as long as the picture) */
    }
    if (!goes_on) { *p = { body, picture }; p->time = dt / k; }
    const double fade = exp(-k), share = k * (1 + 2 * k) / 3, time = p->time * fade + dt * goes_on;
    for (int i = 0; i < 6; i += 3) {
        double way[3], went[3], size = 0, was = 0;
        for (int j = 0; j < 3; j++) { way[j] = v[i + j] * dt; went[j] = goes_on ? way[j] - p->left[i + j] : 0; size += went[j] * went[j]; was += p->sum[i + j] * p->sum[i + j]; }
        /* a jump is no speed: that part of it is only made up for */
        const double most = (2 * sqrt(was) / p->time + (i ? 5 : 150)) * std::max(before, dt), much = sqrt(size) > most ? most / sqrt(size) : 1;
        for (int j = 0; j < 3; j++) {
            double& sum = p->sum[i + j]; sum = sum * fade + went[j] * much;
            if (k != 1) v[i + j] = (float)(v[i + j] * share + sum / time * (1 - share));
            p->left[i + j] = way[j] - v[i + j] * dt;
        }
    }
    p->time = time; p->last = picture; for (int j = 0; j < 3; j++) p->at[j] = at[j], p->goes[j] = v[j];
}
void func_00BC4400_lifted(ppu_context* ctx);
void func_00BC4400(ppu_context* ctx)            /* place r3, turn r4, body r6, pictures a second f1 */
{
    const uint32_t body = (uint32_t)ctx->gpr[6]; const double pictures = ctx->fpr[1]; func_00BC4400_lifted(ctx); drain(ctx);
    if (!rules() || !(pictures > 0 && pictures < 1e6)) return;
    uint32_t at[6]; float v[6]; for (int i = 0; i < 6; i++) v[i] = as_float(vm_read32(at[i] = body + 0x1B0 + 4 * i + (i > 2) * 4));
    const float middle[3] = { as_float(vm_read32(body + 0x140)), as_float(vm_read32(body + 0x144)), as_float(vm_read32(body + 0x148)) };
    drive(body, pictures, v, middle);
    if (tm_rate_on()) for (int i = 0; i < 6; i++) { uint32_t w; memcpy(&w, &v[i], 4); vm_write32(at[i], w); }
}

/* Tapped twice (turbo, reverse turbo, reverse gear, the helicopter's turbo). The game looks at a pad once a picture, keeps forty
 * looks and counts in them: a button that goes down now, was let go for at most 17 looks before that and held for at most 9 before
 * that. At 30 pictures these are 567 and 300 ms, at 165 they are 103 and 55, which no thumb does. Here the times count, and half a
 * look for what falls between two looks. */
struct Button { double down = -1e9, up = -1e9, held = 1e9, gone = 1e9; bool on = false, now = false; };
static Button buttons[4][25];
static Button* pad_buttons(uint32_t pad) { const uint32_t i = pad - 0x01913578u; return i % 0x5C4 || i / 0x5C4 > 3 ? nullptr : buttons[i / 0x5C4]; }
void func_005C09C0_lifted(ppu_context* ctx);
void func_005C0BF0_lifted(ppu_context* ctx);
void func_005C09C0(ppu_context* ctx)            /* one look at a pad (r3) */
{
    const uint32_t pad = (uint32_t)ctx->gpr[3]; func_005C09C0_lifted(ctx); drain(ctx);
    Button* b = pad_buttons(pad); if (!b) return;
    const uint32_t look = pad + 0x24 * vm_read32(pad + 0x5A4) + 1; tm_moves_look((pad - 0x01913578u) / 0x5C4, look - 1);
    for (uint32_t i = 0; i < 25; i++, b++) {
        const bool on = vm_read8(look + i) != 0; b->now = on && !b->on;
        if (b->now) { b->gone = passed - b->up; b->down = passed; } else if (b->on && !on) { b->held = passed - b->down; b->up = passed; }
        b->on = on;
    }
}
void func_005C0BF0(ppu_context* ctx)            /* pad r3, button r4: tapped twice, with at most r5 + 1 and r6 + 1 looks? */
{
    const Button* b = pad_buttons((uint32_t)ctx->gpr[3]); const uint32_t i = (uint32_t)ctx->gpr[4];
    if (b && tm_moves_twice(((uint32_t)ctx->gpr[3] - 0x01913578u) / 0x5C4, i)) { ctx->gpr[3] = 1; return; }      /* the button for turbo is held */
    if (!rules() || !b || i > 24 || (uint32_t)ctx->gpr[7] || ctx->fpr[1] != 0 || ctx->fpr[2] != 0) { func_005C0BF0_lifted(ctx); drain(ctx); return; }
    ctx->gpr[3] = b[i].now && b[i].gone < (int32_t)ctx->gpr[6] + 1.5 && b[i].held < (int32_t)ctx->gpr[5] + 1.5;
}

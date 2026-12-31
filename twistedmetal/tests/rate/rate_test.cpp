// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The frame rate without the game: the rules of tm_rate.h and tm_rate.cpp, their twins in Rust, and the game's own clock, smoothing
 * and task list with the rules in them (lifted.inc: cut out of src/recomp, once as they are, func_, and once without the rules,
 * old_). A picture is a call with its seconds here.
 *
 * The reference is always the same thing at 30 pictures a second, where the game counts as it was written. rate_test.py builds and
 * runs this, and again with every mistake it knows: each one has to be noticed. */
#include <chrono>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include "recomp/ppu_recomp.h"
#include "tm_rate.cpp"
extern "C" const tm_gameface* const g_tm_gameface = nullptr;      /* no player's program: the switches for tests work */

/* ---- what the program has around these files */
static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, ROOM = 0x01E00000u;
static double limit; static uint32_t queued, reached; static std::function<void(ppu_context*)> called;
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = MEMORY, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }
uint16_t (vm_read16)(uint64_t a) { stray("read", a); }
uint32_t (vm_read32)(uint64_t a) { stray("read", a); }
uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }
void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }
void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }
void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
int tm_ab_phase(void) { return 1; }
double rsx_live_draw_fps_limit(void) { return limit; }
int cellPad_key_down(int) { return 0; }
uint32_t cellGcm_flips_queued(void) { return queued; }
uint32_t cellGcm_flips_reached(void) { return reached; }
uint64_t ppu_timebase_now(void) { return 12345; }
void ps3_indirect_call(ppu_context* c) { called(c); }
}
void tm_moves_look(uint32_t, uint32_t) {} bool tm_moves_twice(uint32_t, uint32_t) { return false; }      /* tm_moves.cpp: nobody holds a button of his own for turbo here */
static uint32_t r32(uint32_t a) { return vm_read32(a); }
static int r16(uint32_t a) { return (int16_t)vm_read16(a); }
static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); }
static float rf(uint32_t a) { return as_float(r32(a)); }
static double rd(uint32_t a) { const uint64_t w = vm_read64(a); double d; memcpy(&d, &w, 8); return d; }
static uint32_t word(float f) { uint32_t w; memcpy(&w, &f, 4); return w; }
static void wf(uint32_t a, float f) { vm_write32(a, word(f)); }
static void wd(uint32_t a, double d) { uint64_t w; memcpy(&w, &d, 8); vm_write64(a, w); }
/* .. and around the store of near textures (3CB698): a chip that carries out copies some pictures later, and a disk that is quick. */
static constexpr uint32_t STORE = 0x01768FA0, PLACE = 0x01A80000, OPEN_FILE = 0x01E08000;
struct Copy { uint32_t picture, to, from, size; }; static std::vector<Copy> copies; static std::function<void(uint32_t to, uint32_t size, uint32_t from)> read_file;
static void func_0036EB6C(ppu_context* c) { c->gpr[3] = 0; }                                        /* no level is on its way out */
static void func_0036D5CC(ppu_context* c) { c->gpr[3] = 1; }                                        /* the archives are there */
static void func_00C8A074(ppu_context* c) { w32((uint32_t)c->gpr[4], (uint32_t)c->gpr[3]); c->gpr[3] = 0; }     /* the chip's address: the same */
static void func_00791EC4(ppu_context* c) { copies.push_back({ queued + 1, (uint32_t)c->gpr[5], (uint32_t)c->gpr[9], (uint32_t)vm_read64(c->gpr[1] + 0x88) * 128 }); }
static void func_0036DDD8(ppu_context* c) { read_file((uint32_t)c->gpr[4], (uint32_t)c->gpr[5], (uint32_t)c->gpr[6]); c->gpr[3] = OPEN_FILE; }
static void func_00993E24(ppu_context*) { stray("the store says 'Defag Error'", 0); }
/* .. and around what runs at an event (events()): the parts of the game that these pieces only call. */
static constexpr uint32_t CAR = 0x01E11000, WAY = 0x01E14000, SHOT = 0x01E18000, SHOWN = 0x01E19000, TRY = 0x01E1A000, FACE = 0x01E1A100;
static int hits, beams, given, steps; static double flown_off, put_down; static std::mt19937 chance(7);
static void func_001BADD8(ppu_context* c) { hits++; wf((uint32_t)c->gpr[3] + 0x28, (float)(rf((uint32_t)c->gpr[3] + 0x28) - c->fpr[1])); }        /* damage */
static void func_001CC1A8(ppu_context*) { beams++; }
static void func_00544BD0(ppu_context* c) { c->gpr[3] = CAR + 0x200; }                              /* a free start point */
static void func_000AEBA8(ppu_context* c) { put_down = c->fpr[2]; }                                 /* a mark is drawn */
static void func_005CB5D8(ppu_context* c) { vm_write64(c->gpr[3], c->gpr[5]); vm_write64(c->gpr[3] + 8, c->gpr[6]); }
static void func_0063F854(ppu_context* c) { c->gpr[3] = chance(); }
static void func_0063F0B8(ppu_context* c) { c->fpr[1] = 1; }                                        /* an angle, not 0 */
static void func_000FE4C4(ppu_context* c) { c->gpr[3] = WAY; }
static void func_002E1700(ppu_context*) { given++; w32(SHOT + 0xCB4, r32(SHOT + 0xCB4) | 0x800); }  /* the physics take it */
static void copy_bytes(uint32_t to, uint32_t from, uint32_t n) { std::vector<uint8_t> all(vm_base + from, vm_base + from + n); memcpy(vm_base + to, all.data(), n); }
static void func_005CAF60(ppu_context* c) { copy_bytes(r32((uint32_t)c->gpr[3] + 0x34), (uint32_t)c->gpr[4], 0x30); }
static void func_005CAEE0(ppu_context* c) { copy_bytes(r32((uint32_t)c->gpr[3] + 0x30), (uint32_t)c->gpr[4], 0x10); }
static void func_000FEE78(ppu_context* c) { copy_bytes(TRY + 0x10, FACE, 0x30); copy_bytes(TRY + 0x40, FACE + 0x40, 0x10); c->gpr[3] = 0; }          /* nothing is in the way */
static void func_005CA470(ppu_context* c)               /* a step of the flight: f1 seconds, f2 the pull of the ground; it turns, and once it turns over */
{
    const float t = (float)c->fpr[1], g = (float)c->fpr[2], v = rf(WAY + 0x148); wf(FACE + 0x40, rf(FACE + 0x40) + rf(WAY + 0x140) * t); wf(FACE + 0x48, rf(FACE + 0x48) + v * t + g * t * t / 2); wf(WAY + 0x148, v + g * t);
    steps++; const float a = 3 * (float)steps / 30, over = steps > 12 ? -1.f : 1.f; const float m[9] = { cosf(a), sinf(a), 0, -sinf(a) * over, cosf(a) * over, 0, 0, 0, over }; for (int i = 0; i < 9; i++) wf(FACE + i / 3 * 16 + i % 3 * 4, m[i]);
}
#include "lifted.inc"

/* ---- pictures */
static ppu_context cpu; static std::vector<uint8_t> image;
static void again_from_the_start(float scale = 1, double with_limit = 0)
{
    static const tm_rate_state first = { 1.0, 1.0, 0.5, 0.0, 1u, 0u, 0u };
    memcpy(vm_base, image.data(), image.size()); memset(vm_base + image.size(), 0, MEMORY - image.size());
    limit = 30; tm_rate_clock(1. / 30, 0); tm_rate_ms(0, 0, 0); tm_rate_ms(0, 0, 1); limit = with_limit;
    tm_rate_now = first; passed = 0; cpu = {}; cpu.gpr[1] = STACK;
    w32(0x17DFE68, ROOM); w32(ROOM + 8, ROOM + 0x10);         /* the object that tells the seconds, and its function */
    for (uint32_t c : { 0x17DFD70u, 0x17DFDE0u }) { wf(c + 0x20, 8 / 60.f); wf(c + 0x24, 1); }          /* the longest picture, the scale */
    wf(0x17DFD94, scale);
}
static void picture(double seconds, void clock(ppu_context*) = func_004EF048)           /* what the main thread does first */
{
    called = [=](ppu_context* c) { wd((uint32_t)c->gpr[3] + 8, seconds); };
    clock(&cpu);
}
struct Rate { std::string name; std::vector<double> fps; double limit = 0; };
static const Rate CONSOLE = { "30", { 30 }, 30 };           /* the original: the limit of 30 switches the rules off */
static std::vector<Rate> rates = { { "29.97", { 29.97 } }, { "45", { 45 } }, { "60", { 60 } }, { "120", { 120 } }, { "144", { 144 } }, { "165", { 165 } }, { "240", { 240 } }, { "300", { 300 } },
                                   { "60 200 97 40", { 60, 200, 97, 40 } }, { "240 35", { 240, 35 } }, { "30 and 240", { 30, 240, 240, 30, 240, 240, 240, 240, 30 } }, { "30, no limit", { 30 } }, { "changing", {} } };
/* The pictures of this time. Every third of a second falls on the end of one, so that all rates can be compared there. */
static std::vector<double> pictures(const Rate& r, double seconds)
{
    std::vector<double> all; double t = 0, stop = 1. / 3;
    for (size_t i = 0; t < seconds - 1e-9; i++) {
        double dt = 1 / r.fps[i % r.fps.size()]; const bool cut = t + dt > stop - 1e-4; if (cut) { dt = stop - t; stop += 1. / 3; }
        t += dt; all.push_back(dt);
    }
    return all;
}
static int bad, checks; static std::string title;
static void check(const std::string& what, double is, double want, double off)
{
    checks++; if (std::abs(is - want) <= off) return;
    if (bad++ < 40) printf("BAD  %s, %s: %.6g, should be %.6g +- %.3g\n", title.c_str(), what.c_str(), is, want, off);
}
/* A thing goes on once a picture. Where it is after this time must be where it is at 30. */
static void same(const std::string& what, double seconds, double from, double off, const std::function<void(double&, double)>& once, float scale = 1)
{
    title = what; double want = 0;
    auto play = [&](const Rate& r) { again_from_the_start(scale, r.limit); double x = from; for (double dt : pictures(r, seconds)) { picture(dt); once(x, dt); } return x; };
    want = play(CONSOLE);
    for (const Rate& r : rates) check(r.name, play(r), want, off);
}

static double fall_speed, turned, before; static uint64_t number; static int left_to_wait;
static void every_rule()
{
    same("step", 2, 0, 1e-3, [](double& x, double) { x += tm_rate_part(.7f); });
    same("kept", 1, 100, 1e-3, [](double& x, double) { x *= tm_rate_keep(.95f); });
    same("grows", 1, 1, 1e-4, [](double& x, double) { x *= tm_rate_keep(1.05f); });
    for (float q : { .04f, .1f, .32f, .5f, .85f, 1.f }) same("share", 1 / 3., 1e9, 1e6 * pow(1 - q, 10), [q](double& x, double) { x -= x * tm_rate_mix(q); });
    static int lane; static ppu_vr four; for (int i = 0; i < 4; i++) tm_rate_set_lane(&four, i, .1f * (float)(i + 1));
    for (lane = 0; lane < 4; lane++) {
        same("vector, step", 1, 0, 1e-3, [](double& x, double) { ppu_vr v; vmx_rate_part(&v, &four); x += tm_rate_lane(&v, lane); });
        same("vector, kept", 1 / 3., 100, 1e-3, [](double& x, double) { ppu_vr v; vmx_rate_keep(&v, &four); x *= tm_rate_lane(&v, lane); });
        same("vector, share", 1 / 3., 100, 1e-3, [](double& x, double) { ppu_vr v; vmx_rate_mix(&v, &four); x -= x * tm_rate_lane(&v, lane); });
    }
    same("what one picture brought", 1, 0, 1e-3, [](double& x, double dt) { x = tm_rate_over((float)(3 * dt)); });
    same("the same, vector", 1, 0, 1e-3, [](double& x, double dt) { ppu_vr v; for (int i = 0; i < 4; i++) tm_rate_set_lane(&v, i, (float)(3 * dt)); vmx_rate_over(&v, &v); x = tm_rate_lane(&v, 2); });
    const auto all = rates; rates.resize(8);                /* (it does not follow a rate that changes while it waits; only sliders of the menus use it) */
    same("every fifth picture", 20, 0, 9, [](double& x, double) { if (x == 0) left_to_wait = 0, x = 1e-9; if (--left_to_wait <= 0) { x++; left_to_wait = (int)tm_rate_count(5); } });
    rates = all;
    same("the next picture stays the next", 1, 0, 0, [](double& x, double) { x = (double)(tm_rate_count(0) * 10 + tm_rate_count(1)); });
    same("number of the picture", 10, 0, 1, [](double& x, double) { x = (double)tm_rate_number(r32(PICTURE)); });
    same("addition", 5, 0, 16, [](double& x, double) { x = (double)tm_rate_undo((uint64_t)x + 16, 16); });
    same("addition of less than nothing", 5, 4000, 16, [](double& x, double) { x = (double)tm_rate_undo((uint64_t)x - 16, (uint64_t)-16); });
    same("once in 1/30 s", 5, 0, 1, [](double& x, double) { if (tm_rate_tick()) x++; });
    same("one or the other, register", 5, 0, 1, [](double& x, double) { x += (double)tm_rate_tick_r(1, 0); });
    same("one or the other, number", 5, 0, 1, [](double& x, double) { x += tm_rate_tick_f(1, 0); });
    same("a fall (3 % is what steps of 1/30 s fall too far)", 1, 0, 15, [](double& x, double) { if (x == 0) fall_speed = 0; fall_speed += tm_rate_part(1); x += fall_speed; x = tm_rate_rest(x, fall_speed); });
    same("in slow motion a whole tick", 2, 1, 2e-3, [](double& x, double dt) { x *= pow(.98, tm_rate_on() ? tm_rate_span(dt * 60 * .3) : std::max(1., dt * 60 * .3)); }, .3f);
    same("runs once in 1/30 s", 5, 0, .04, [](double& x, double dt) { if (tm_rate_tick()) x += tm_rate_since(dt); });
    same("half of the way", 1. / 3, 20000, .5, [](double& x, double) { x = tm_rate_halfway((float)(x + 2000), 2000) / 2; });
    same("half of the way, a new target", 2 / 3., 0, 1, [](double& x, double) { x = tm_rate_halfway((float)(x + 2000), 2000) / 2; });
    same("the other share", 1, 0, 0, [](double& x, double) { ppu_vr v; for (int i = 0; i < 4; i++) tm_rate_set_lane(&v, i, .1f); vmx_rate_lost(&v, .9f); x = std::abs(tm_rate_lane(&v, 3) - .1f) < 1e-6; });
    /* an angle per picture goes a twentieth of the way to the one the driver wants, at least 0.001 (8A054, 88740) */
    same("turning", 2, 0, .03, [](double& x, double dt) {
        if (x == 0) before = 0;
        before = tm_rate_last(before); const double way = 1.5 * dt - before, most = std::abs(way);
        before += std::copysign(std::min(std::max(most * tm_rate_mix(.05f), tm_rate_part(tm_rate_part(.001f))), most), way); x += before; });
    title = "between"; again_from_the_start();
    for (double dt : { 1 / 30., 1 / 100., 1 / 30., 1 / 30. }) { picture(dt); turned = turned * 10 + tm_rate_pick(1, 2); number = number * 10 + (uint64_t)tm_rate_run(1, 2); }
    check("short pictures", turned, 1211, 0); check("and the first long one behind", (double)number, 1221, 0);
}

/* The game's own ways to a target: 63F8F0 and 63F940 a picture, 63F9C0 a time. */
static void ways()
{
    static float share, least; static uint32_t by;
    auto way = [](double& x, double) {
        ppu_context& c = cpu; c.fpr[1] = (float)x; c.fpr[2] = 2; c.fpr[3] = share; c.fpr[4] = least;
        if (by != 0x63F9C0) { c.fpr[3] = tm_rate_mix(c.fpr[3]); c.fpr[4] = tm_rate_part(c.fpr[4]); }
        (by == 0x63F8F0 ? func_0063F8F0 : by == 0x63F940 ? func_0063F940 : func_0063F9C0)(&c); x = c.fpr[1]; };
    for (uint32_t f : { 0x63F8F0u, 0x63F940u, 0x63F9C0u }) for (auto [s, l] : { std::pair{ .05f, .0001f }, { .1f, .01f }, { .25f, .05f }, { 0.f, .02f }, { .01f, .01f } })
        for (float scale : { 1.f, .3f, .05f }) for (double seconds : { 1 / 3., 1. }) {
            by = f; share = s; least = l; char b[80]; snprintf(b, 80, "way %X, share %.2f, least %.4f, time x %.2f", f, s, l, scale); same(b, seconds, 1, .02, way, scale); }
}

/* The clock: seconds, ticks, whole milliseconds, one long picture. */
static void clocks()
{
    for (float scale : { 1.f, .31f }) for (const Rate& r : rates) {
        again_from_the_start(scale); title = "clock, " + r.name; double t = 0, longest = 0; int ticks = 0; for (double dt : pictures(r, 30)) { picture(dt); t += dt; ticks += tm_rate_tick(); longest = std::max(longest, tm_rate_k()); }
        check("seconds", rd(0x17DFD70), t * scale, 1e-3); check("the menus' seconds", rd(0x17DFDE0), t, 1e-3); check("number", (double)tm_rate_number(r32(PICTURE)), 900, 1); check("every 1/30 s begins once", ticks, 900, 1);
        check("ms", r32(0x17DFD80), scale == 1 ? 900 * 33 : 900 * 10, 12); check("the menus' ms", r32(0x17DFDF0), 900 * 33, 12); check("ticks of 1/60 s", rf(0x17DFE64), t * 60, r.fps[0] < 30 ? 2 : .5); check("k", longest, std::min(1., 30 / *std::min_element(r.fps.begin(), r.fps.end())), 1e-9); }
    title = "long pictures"; again_from_the_start(); picture(.045); check("45 ms", rf(0x17DFD88), .045, 1e-6); check("counts once", passed, 1, 0); picture(.4); check("0.4 s", rf(0x17DFD88), .05, 1e-6); check("counts once", passed, 2, 0); check("k", tm_rate_k(), 1, 0);
    /* off, on and off again: the number never goes back, and off is one more with every picture */
    title = "switch"; again_from_the_start(); uint32_t was = 0; int back = 0; for (int i = 0; i < 900; i++) { limit = i / 100 % 2 ? 0 : 30; picture(1 / 200.); const uint32_t is = (uint32_t)tm_rate_number(r32(PICTURE)); back += is < was || (limit == 30 && is != was + 1); was = is; }
    check("the number goes on", back, 0, 0); check("and goes by time while it is on", was, 500 + 400 * 30 / 200., 5);
    /* at a limit of 30, whatever the pictures take, and with 33.3 ms without a limit: the original, to the bit */
    for (double at : { 30., 25., 0. }) {
        title = "original"; std::vector<uint8_t> memory[2]; ppu_context end[2];
        for (int i : { 0, 1 }) { again_from_the_start(.7f); limit = at; std::mt19937 dice(7); for (int n = 0; n < 3000; n++) { const double ms = at ? 5 + dice() % 200 : 33 + (dice() % 7) / 10.; picture(ms / 1000, i ? func_004EF048 : old_004EF048);
                cpu.fpr[1] = 1; cpu.fpr[2] = (float)(dice() % 5); cpu.fpr[3] = .1f; cpu.fpr[4] = .01f; (i ? func_0063F9C0 : old_0063F9C0)(&cpu); }
            memory[i].assign(vm_base, vm_base + MEMORY); end[i] = cpu; }
        check("memory", memory[0] == memory[1], 1, 0); check("registers", memcmp(end[0].fpr, end[1].fpr, sizeof cpu.fpr) == 0 && memcmp(end[0].gpr, end[1].gpr, sizeof cpu.gpr) == 0, 1, 0); }
}

/* Shots in a minute: a time that runs down and is wound up again, or the moment of the next shot. 29.97 pictures: the console. */
static void shots()
{
    static float time; static bool moment;
    auto minute = [](const Rate& r, float scale) {
        again_from_the_start(scale, r.limit); double t = 0, now = 0; int n = 0; float left = 0;
        for (size_t i = 0; t < 60; i++) { const double dt = 1 / r.fps[i % r.fps.size()]; t += dt; picture(dt); now = rd(CLOCK);
            if (moment) { if (left <= (float)now) { n++; left = (float)tm_rate_moment((float)now + time, word(left)); } }
            else { left -= rf(0x17DFD88) * scale; if (left <= 0) { n++; left = (float)tm_rate_again(time, word(left)); } } }
        return n; };
    for (bool m : { false, true }) for (float s : { .05f, .0667f, .1f, 1 / 7.5f, .15f, 1 / 6.f, .18f, .2f, .25f, .35f, .9f }) for (float scale : { 1.f, .5f }) {
        moment = m; time = s; const double want = minute({ "29.97", { 29.97 }, 30 }, scale); char b[80]; snprintf(b, 80, "shots in a minute, %s %.4f s, time x %.1f", m ? "moment" : "again", s, scale); title = b;
        for (const Rate& r : rates) check(r.name, minute(r, scale), want, want * .006 + 1.5); }
    title = "shots"; again_from_the_start(); picture(1 / 60.); check("a time that ran out long ago is not taken off", tm_rate_again(.05f, word(-3)), 2 / 30., 1e-6); check("nor a moment", tm_rate_moment(rd(CLOCK) + .1f, word(-3)) - rd(CLOCK), .1, 1e-4);
    check("a moment that is now stays", tm_rate_moment(rd(CLOCK), 0), rd(CLOCK), 0); check("and one far away", tm_rate_moment(1000, 0), 1000, 0);
}

/* The game's list of tasks (pool F52EF4), with its own functions: one that waits for pictures, and one that says when it wants to run again. */
static void waits()
{
    struct Seen { double first = -1, second = -1; int runs = 0; };
    auto wait = [](const Rate& r, uint32_t n, uint32_t rerun, bool other) {
        again_from_the_start(1, r.limit); const uint32_t POOL = ROOM + 0x1000, LIST = ROOM + 0x800; Seen seen; w32(0xF52EF4, POOL);
        for (uint32_t i = 0; i < 16; i++) { w32(POOL + i * 0x20, i ? POOL + (i - 1) * 0x20 : 0); w32(POOL + i * 0x20 + 4, i < 15 ? POOL + (i + 1) * 0x20 : 0); }
        w32(ROOM + 0x20, ROOM + 0x30);           /* the task's function */
        double t = 0; for (int i = 0; i < 7; i++) picture(1 / r.fps[0]);
        auto add = [&](uint32_t pictures_to_wait) { ppu_context& c = cpu; c.gpr[3] = LIST; if (other) { c.gpr[4] = 0; c.gpr[5] = ROOM + 0x20; c.gpr[6] = 77; c.gpr[7] = pictures_to_wait; func_004EEB5C(&c); } else { c.gpr[4] = ROOM + 0x20; c.gpr[5] = 77; c.gpr[6] = pictures_to_wait; func_004EEAC8(&c); } };
        add(1); add(n); int one = 0;
        for (size_t i = 0; t < 6; i++) { const double dt = 1 / r.fps[i % r.fps.size()]; t += dt; picture(dt);
            called = [&](ppu_context* c) { const bool first = (uint32_t)r32(LIST + 4) == POOL; if (first) { one += i == 0; c->gpr[3] = 0; return; } (seen.runs++ ? seen.second : seen.first) = t; c->gpr[3] = seen.runs == 1 ? rerun : 0; };
            cpu.gpr[3] = LIST; func_004EED30(&cpu); }
        check(r.name + ", the next picture", one, 1, 0); check(r.name + ", runs", seen.runs, 2, 0); return seen; };
    for (bool other : { false, true }) for (uint32_t n : { 5u, 60u }) {
        title = "task that waits " + std::to_string(n) + (other ? " (4EEB5C)" : " (4EEAC8)"); const Seen want = wait(CONSOLE, n, 20, other);
        for (const Rate& r : rates) { const Seen is = wait(r, n, 20, other); check(r.name, is.first, want.first, .035); check(r.name + ", again", is.second - is.first, want.second - want.first, .035); } }
}

/* .. and the rules go off while it waits. */
static void waits_on()
{
    title = "task, rules switched off meanwhile"; again_from_the_start(); for (int i = 0; i < 9; i++) picture(1 / 200.);
    const uint32_t due = (uint32_t)tm_rate_later(r32(PICTURE) + 60, r32(PICTURE)); int n = 0; double t = 0;
    for (; t < 5 && (uint32_t)tm_rate_due(due) > r32(PICTURE); n++) { const double dt = t < 1 ? 1 / 200. : 1 / 30.; limit = t < 1 ? 0 : 30; t += dt; picture(dt); }
    check("seconds", t, 2, .035); check("the next picture", (double)tm_rate_later(1002, 1000), 1002, 0); check("no wait", (double)tm_rate_later(0xFFFFFFFFull, 0), 0xFFFFFFFF, 0);
}

/* A thrown car hits things (tm_rate_blow): touches in every step of the physics for a while sound as often as at 30 pictures, one
 * short blow is always heard, with all its touches, and two cars do not take each other's. */
static void blows()
{
    title = "blows"; struct Heard { double pushing, single, second; };
    auto hit = [](const Rate& r) {
        again_from_the_start(1, r.limit); Heard h = {}; double t = 0, blow = 0.5; size_t i = 0;
        for (; t < 12; i++) { const double dt = 1 / r.fps[i % r.fps.size()]; picture(dt);
            const double at = fmod(t, 3); if (at < 0.5) for (int touch = 0; touch < 3; touch++) h.pushing += tm_rate_blow(25 + touch, 20, 0x500) >= 20;      /* half a second in a wall, every 3 s */
            if (t >= blow) { blow += 0.75; for (int touch = 0; touch < 4; touch++) { h.single += tm_rate_blow(30, 20, 0x510) >= 20; h.second += tm_rate_blow(40, 20, 0x520) >= 20; } }      /* one picture long */
            if (tm_rate_blow(19, 20, 0x500) != 19) h.second = -1;                 /* too soft: as it is */
            t += dt; }
        return h; };
    const Heard want = hit(CONSOLE); check("the console, pushing", want.pushing, 180, 12); check("the console, one blow", want.single, 64, 0);
    for (const Rate& r : rates) { const Heard is = hit(r); check(r.name + ", pushing", is.pushing, want.pushing, want.pushing * .12); check(r.name + ", one blow", is.single, want.single, 0); check(r.name + ", another car", is.second, want.second, 0); }
}

/* Files for textures: read only when the chip is through with the picture of the copies; never for good. */
static void files()
{
    title = "files"; for (uint32_t behind : { 0u, 1u, 3u }) { again_from_the_start(); queued = 100; reached = 100 - behind; for (int i = 0; i < 4; i++) picture(1 / 200.); tm_rate_files(); int n = 0; while (n < 200) { queued++; reached++; if (tm_rate_files_wait(5) == 5) break; n++; } check("pictures behind", n, behind, 0); }
    queued = 100; reached = 90; tm_rate_files(); int n = 0; while (n < 200 && tm_rate_files_wait(5) != 5) n++; check("a queue that stands still", n, 60, 0); tm_rate_files(); check("other states", tm_rate_files_wait(4), 4, 0);
    for (int always : { 1, 0 }) { files_always = always; limit = 30; picture(1 / 30.); queued = 100; reached = 99; tm_rate_files(); int n = 0; while (n < 9 && tm_rate_files_wait(5) != 5) n++, reached++; check(always ? "at 30" : "at 30, switched off", n, always ? 2 : 0, 0); }
    files_always = 1;
}

/* Room for textures: as many bytes in a second as at 30, never more than one texture over the limit in a picture. */
static void moves()
{
    title = "textures moved"; const uint32_t size = 0x8000;
    auto second = [&](const Rate& r) { again_from_the_start(1, r.limit); double all = 0; for (double dt : pictures(r, 1)) { picture(dt); uint64_t m = 0; while (m < tm_rate_room(0x400000)) m += size; all += (double)m; } return all / 0x100000; };
    const double want = second(CONSOLE); check("the console, MB", want, 120, 0); for (const Rate& r : rates) check(r.name + ", MB", second(r), want, r.name == "changing" ? 8 : 4);
}

/* The store of near textures with the game's own functions: a car goes round a level of 240 textures, of which a third has room. What the
 * chip draws has to be the texture that belongs there; what the game takes as loaded has to stand on the store's list; nothing is
 * written to an address that is none; and as much is seen near as at 30. (3CB170: the age of a texture that was drawn in the picture
 * before is 0 whole ticks above 60 pictures a second.) */
static void store()
{
    constexpr uint32_t ITEMS = ROOM + 0x10000, FAR_ONES = ROOM + 0x20000, NEAR_ONES = ROOM + 0x30000, FAR_DATA = 0x01A60000, N = 240, CONTEXT = ROOM + 0x9000; struct Seen { double wrong, lost, wild, near_share; };
    auto mark = [](uint32_t to, uint32_t size, uint32_t with) { w32(to, with); w32(to + size / 2, with); w32(to + size - 4, with); };
    auto same_mark = [](uint32_t at, uint32_t size, uint32_t with) { return r32(at) == with && r32(at + size / 2) == with && r32(at + size - 4) == with; };
    auto drive = [&](const Rate& r, uint32_t behind) {
        again_from_the_start(1, r.limit); Seen s = {}; copies.clear(); queued = 100; reached = queued - behind; double all = 0, close = 0, t = 0; uint32_t need = 0;
        struct Draw { uint32_t picture, at, item; }; std::vector<Draw> draws; std::mt19937 dice(11); std::vector<double> where(N);
        w32(0x01A5DB40, CONTEXT); w32(CONTEXT + 4, CONTEXT + 0x2000); w32(CONTEXT + 8, CONTEXT + 0x10); w32(OPEN_FILE + 0x98, 1);
        for (uint32_t i = 0; i < N; i++) {
            const uint32_t item = ITEMS + i * 0x30, size = 128u * (8u << dice() % 4), rest = 128 * 4; const float from = (float)(100 << dice() % 3); where[i] = i * (6000. / N);
            w32(item, FAR_ONES + i * 0x20); w32(item + 4, NEAR_ONES + i * 0x20); wf(item + 8, from); wf(item + 12, from * 2.5f); w32(item + 0x10, size); w32(item + 0x14, rest); w32(item + 0x18, i); need += size + rest;
            w32(FAR_ONES + i * 0x20 + 0x14, FAR_DATA + i * rest); mark(FAR_DATA + i * rest, rest, 0xB0000000 | i); }
        w32(STORE + 0x5A48, PLACE); w32(STORE + 0x6A5C, need / 3); w32(STORE + 0x6A74, 1); w32(STORE + 4 + 0x140, ITEMS); w32(STORE + 4 + 0x144, N); w32(STORE + 0x6A58, 1); vm_base[STORE + 0x6A71] = 1;
        for (uint32_t a : { 0x6A4C, 0x6A50, 0x6A54 }) w32(STORE + a, PLACE);
        read_file = [&](uint32_t to, uint32_t size, uint32_t from) { if (to < PLACE || to + size > PLACE + need / 3) s.wild++; else mark(to, size, 0xA0000000 | from); };
        auto chip = [&](uint32_t up_to) {
            for (; reached != up_to; ) { reached++;
                for (const Copy& c : copies) if (c.picture == reached) { if (c.to < PLACE || c.to + c.size > PLACE + need / 3) s.wild++; else { std::vector<uint8_t> all(vm_base + c.from, vm_base + c.from + c.size); memcpy(vm_base + c.to, all.data(), c.size); } }
                for (const Draw& d : draws) if (d.picture == reached) { const uint32_t item = ITEMS + d.item * 0x30, size = r32(item + 0x10); s.wrong += !same_mark(d.at, size, 0xA0000000 | d.item) || !same_mark(d.at + size, 512, 0xB0000000 | d.item); } }
            std::erase_if(copies, [](const Copy& c) { return c.picture <= reached; }); std::erase_if(draws, [](const Draw& d) { return d.picture <= reached; }); };
        for (double dt : pictures(r, 40)) {
            picture(dt); t += dt; w32(CONTEXT + 8, CONTEXT + 0x10); const double car = fmod(t * 260, 6000);
            cpu.gpr[3] = STORE; func_003CB698(&cpu); cpu.gpr[3] = STORE; func_003CAB78(&cpu);
            for (uint32_t i = 0; i < N; i++) {              /* what is seen: up to 1500 before and behind the car */
                const uint32_t item = ITEMS + i * 0x30; const double off = std::abs(where[i] - car), way = std::min(off, 6000 - off); if (way > 1500) continue;
                const bool near_one = r32(item + 0x1C) == 1; if (near_one) draws.push_back({ queued + 1, r32(NEAR_ONES + i * 0x20 + 0x14), i });
                if (t > 5 && way < rf(item + 8) / 2) { all++; close += near_one; }
                cpu.gpr[3] = STORE; cpu.gpr[4] = item; cpu.gpr[5] = (uint32_t)(int64_t)rf(0x17DFE64); cpu.fpr[1] = way; func_003CBA14(&cpu); }
            queued++; chip(queued - behind);
            const int listed = r16(STORE + 0x6A66); if (listed < 0) { s.wild++; break; }
            if (r32(STORE + 0x6A58) != 4) { int loaded = 0, on = 0; for (uint32_t i = 0; i < N; i++) loaded += r32(ITEMS + i * 0x30 + 0x1C) == 1; for (int i = 0; i < listed; i++) on += r32(r32(STORE + 0x5A4C + 4 * i) + 0x1C) == 1; s.lost = std::max(s.lost, (double)std::abs(loaded - on)); }
        }
        s.near_share = close / all; return s; };
    for (uint32_t behind : { 0u, 2u }) {
        title = "near textures, the chip " + std::to_string(behind) + " pictures behind"; const Seen want = drive(CONSOLE, behind); check("the console sees them near", want.near_share > .8, 1, 0);
        std::vector<Rate> these = { CONSOLE }; these.insert(these.end(), rates.begin(), rates.end());
        for (const Rate& r : these) { const Seen is = drive(r, behind); check(r.name + ", wrong pictures", is.wrong, 0, 0); check(r.name + ", loaded but off the list", is.lost, 0, 0); check(r.name + ", wild", is.wild, 0, 0); check(r.name + ", share seen near", std::min(is.near_share, want.near_share), want.near_share, .04); }
    }
    title = "the store's number"; check("less than nothing", (double)tm_rate_listed((uint64_t)-5, 17), 17, 0); check("as it is", (double)tm_rate_listed(9, 9), 9, 0);
}

/* The ground's hold on a car: at rest a tenth of the speed in 1/30 s; one that jumps loses it once, two cars do not mix. */
static void ground()
{
    ppu_vr up = {}, down = {}; tm_rate_set_lane(&up, 2, 1); tm_rate_set_lane(&down, 2, -1);
    for (const Rate& r : rates) { if (*std::max_element(r.fps.begin(), r.fps.end()) <= 30) continue; again_from_the_start(); const double first = r.fps[0] > 30 ? .75 : 1; title = "ground, " + r.name; double rest = -5, jump = 70, low = 30, other = -70; for (double dt : pictures(r, 1 / 3.)) { picture(dt); rest *= tm_rate_ground(.9f, 0x1000, rest, &up); jump *= tm_rate_ground(.9f, 0x2000, jump, &up); low *= tm_rate_ground(.9f, 0x3000, low, &up); other *= tm_rate_ground(.9f, 0x4000, other, &down); }
        check("at rest", rest, -5 * pow(.9, 10), 1e-3); check("a jump", jump, 70 * pow(.9, first), 1e-2); check("a small one", low, 30 * pow(.9, 2.75), 1e-2); check("the normal the other way", other, -70 * pow(.9, first), 1e-2);
        for (uint32_t car : { 0x1000u, 0x2000u, 0x3000u, 0x4000u }) tm_rate_ground(.9f, car, 0, &up); }
    again_from_the_start(); title = "ground"; picture(1 / 30.); for (int i = 0; i < 4; i++) check("30 pictures", tm_rate_ground(.9f, 0x5000, 70, &up), .9f, 0); tm_rate_ground(.9f, 0x5000, 0, &up);
}

/* The wheels go to the left from straight ahead, then to the right: fast while the angle has the other sign. Damping of the physics. */
static void turns()
{
    auto steer = [](const Rate& r, double seconds) {
        again_from_the_start(1, r.limit); double angle = 0, t = 0; const uint32_t car = ROOM + 0x3000, other = car + 0x4000;
        for (double dt : pictures(r, seconds)) {
            const double wish = t < 1 / 3. - 1e-4 ? -1 : 1; picture(dt); t += dt;
            const double share = (angle < 0 ? -1 : 1) != wish ? .25f : .05f; tm_rate_turn(.05f, -wish, other);
            angle += (wish - angle) * tm_rate_mix(tm_rate_turn(share, wish, car)); }
        return angle; };
    for (double s : { 1 / 3., 2 / 3., 1. }) { title = "steering after " + std::to_string(s) + " s"; const double want = steer(CONSOLE, s); for (const Rate& r : rates) check(r.name, steer(r, s), want, s < .5 ? 1e-3 : .06); }
    same("damping", 1 / 3., 100, 1e-2, [](double& x, double dt) { x *= 1 - tm_rate_mix(tm_rate_over((float)(7.5 * dt))); });
    same("damping that stops it at once", 1 / 3., 100, 0, [](double& x, double dt) { x *= std::max(0., 1 - tm_rate_mix(tm_rate_over((float)(45 * dt)))); });
}

/* What the game moves by hand: a part of the level goes 300 feet a second and turns 2 a second, is seen where it was at the end of the last
 * picture (0), of this one (1) or once in 1/30 s (2), and now and then the program is held up for 80 ms. After 2 s it stands still; or
 * (3) it lies 15 feet from its place at once. Never above 600 feet a second (the console: up to
 * 4 times its speed), and at its place in the end. Nothing in the level moves by (2) today: with it 780 can be seen (3,333 before), so it has a wider limit. */
static double body_at[6], body_to[6];
void func_00BC4400_lifted(ppu_context* c)
{
    for (int i = 0; i < 6; i++) wf((uint32_t)c->gpr[6] + 0x1B0 + 4 * i + (i > 2) * 4, (float)((float)(body_to[i] - body_at[i]) * c->fpr[1]));
}
static void parts()
{
    struct Seen { double fastest, spin, lag, over; };
    auto go = [](const Rate& r, int kind, bool held) {
        again_from_the_start(1, r.limit); Seen s = {}; double t = 0, from = 0, next = .7; const uint32_t body = ROOM + 0x3000; for (int i = 0; i < 6; i++) body_at[i] = body_to[i] = 0;
        for (double dt : pictures(r, 4)) {
            const bool holds = held && t > next && t < 2; if (holds) { next += .43; dt += .08; }
            picture(dt); const double step = rf(0x17DFD88), was = t; t += step; if (kind == 2 && t < 2) from = floor(t * 30) / 30; else if (kind != 2) from = kind ? t : was;
            for (int i = 0; i < 6; i++) body_to[i] = kind == 3 ? (t > .5 ? (i == 0) * 15. : 0.) : std::min(from, 2.) * (i == 0 ? 300 : i == 5 ? 2 : 0);
            if (kind == 3 && t < .4) { body_at[1] = body_to[1] = 0; }
            cpu.gpr[6] = body; cpu.fpr[1] = 1 / step; func_00BC4400(&cpu);
            for (int i = 0; i < 6; i++) body_at[i] += rf(body + 0x1B0 + 4 * i + (i > 2) * 4) * step;
            if (t > .3) { s.fastest = std::max(s.fastest, (double)std::abs(rf(body + 0x1B0))); s.spin = std::max(s.spin, (double)std::abs(rf(body + 0x1C8))); }
            if (t > 1.5 && t < 2 && !held) s.lag = std::max(s.lag, std::abs(300 * t - body_at[0])); s.over = std::max(s.over, body_at[0] - 15); }
        return s; };
    for (int kind = 0; kind < 4; kind++) for (int held = 0; held < 2; held++) {
        title = std::string("a part of the level, ") + (kind == 0 ? "place of the last picture" : kind == 1 ? "place of this picture" : kind == 2 ? "place of the last 1/30 s" : "a jump") + (held ? ", held up" : "");
        for (const Rate& r : rates) {
            const Seen s = go(r, kind, held); const double most = kind == 3 ? 475 : kind == 2 ? 800 : 600, turn = kind == 2 ? 5 : 4; check(r.name + ", fastest", std::max(s.fastest, most), most, 0); if (kind != 3) check(r.name + ", spin", std::max(s.spin, turn), turn, 0);
            if (kind != 3 && !held) check(r.name + ", behind its place", s.lag, 0, kind == 1 ? 3 : kind ? 30 : 14);
            check(r.name + ", at its place in the end", body_at[0], body_to[0], .1); check(r.name + ", turned in the end", body_at[5], body_to[5], .01); if (kind == 3) check(r.name + ", past its place", s.over, 0, 1.6); }
    }
    title = "a part of the level at 30, to the bit"; again_from_the_start(1, 30); uint32_t w = 0; for (double& x : body_at) x = 0; for (int i = 0; i < 90; i++) { picture(1. / 30); for (double& x : body_to) x = i * i * .01; cpu.gpr[6] = ROOM + 0x3000; cpu.fpr[1] = 30; func_00BC4400(&cpu); w |= r32(ROOM + 0x31B0) ^ word((float)((float)body_to[0] * 30.)); }
    check("the console", w, 0, 0); again_from_the_start(); w = 0; for (double& x : body_at) x = 0; for (int i = 0; i < 90; i++) { picture(1. / 30); for (double& x : body_to) x = i * i * .01; cpu.gpr[6] = ROOM + 0x3000; cpu.fpr[1] = 30; func_00BC4400(&cpu); w |= r32(ROOM + 0x31B0) ^ word((float)((float)body_to[0] * 30.)); } check("30, no limit", w, 0, 0);
}

/* The sum of the ticks after half a day, where a single number has no room for small steps any more. */
static void long_sums()
{
    title = "sum of the ticks after 14 hours";
    auto gained = [](const Rate& r) { again_from_the_start(1, r.limit); wf(0x17DFE64, 3e6f); for (double dt : pictures(r, 60)) picture(dt); return (double)rf(0x17DFE64) - 3e6; };
    const double want = gained(CONSOLE); check("the console", want, 3600, 2); for (const Rate& r : rates) check(r.name, gained(r), want, 2);
}

/* The turret of the SUV: 150 pictures of fire, a shot every 3, the second gun every 10 (2FD2F4), and the same seen on the others' PCs (2FD504). */
static void bursts()
{
    struct Burst { int first, second; double until; };
    auto fire = [](const Rate& r, void piece(ppu_context*), bool both) {
        again_from_the_start(1, r.limit); const uint32_t GUN = ROOM + 0x1000, CAR = ROOM + 0x2000; w32(GUN + 0x13C, CAR); w32(GUN + 0x2B8, r32(0xF498FC)); w32(GUN + 0x2BC, both);
        fired[0] = fired[1] = 0; double t = 0, until = 0;
        for (double dt : pictures(r, 20)) {
            picture(dt); t += dt; if ((int32_t)r32(GUN + 0x2B8) <= 0) break;
            until = t; cpu.gpr[31] = GUN; cpu.gpr[30] = 2; cpu.gpr[27] = 0; cpu.cr = 0; cpu.gpr[4] = r32(GUN + 0x2B8); piece(&cpu);
            if (both && !r32(GUN + 0x2BC)) w32(GUN + 0x2BC, 1);         /* the button: let go and down again */
        }
        return Burst{ fired[0], fired[1], until }; };
    for (int which = 0; which < 3; which++) {
        title = which == 2 ? "burst of the others" : which ? "burst, both guns" : "burst"; const auto piece = which == 2 ? burst_of_others : burst;
        const Burst want = fire(CONSOLE, piece, which == 1); check("the console shoots", want.first > 9 && (which != 1 || want.second > 4) && want.until < 19, 1, 0);
        for (const Rate& r : rates) { const Burst is = fire(r, piece, which == 1); check(r.name + ", first gun", is.first, want.first, 0); check(r.name + ", second gun", is.second, want.second, 0); check(r.name + ", seconds", is.until, want.until, .05); }
    }
}

/* Tapped twice: hands that tap by chance, seen by the game's own function at 30, and by ours at every rate. Where they do not agree a time
 * lies right at the border, and there the looks of the console come one way or the other as well. */
static void taps()
{
    std::mt19937 dice(5); auto between = [&](double a, double b) { return a + (b - a) * (dice() % 10001) / 10000; };
    auto hits = [](const Rate& r, const std::vector<double>& hand, uint32_t button) {      /* when it goes down, up, down .. */
        again_from_the_start(1, r.limit); const uint32_t PAD = 0x01913578u + 2 * 0x5C4, LOOK = ROOM + 0x100; int n = 0; double t = 0;
        for (Button& b : buttons[2]) b = {};
        for (double dt : pictures(r, 5)) {
            picture(dt); t += dt; bool on = false; for (double at : hand) on ^= t >= at;
            for (uint32_t i = 0; i < 0x24; i += 4) w32(LOOK + i, 0); vm_base[LOOK + 1 + button] = on ? 0x80 : 0;
            cpu.gpr[3] = PAD; cpu.gpr[4] = LOOK; func_005C09C0(&cpu);
            cpu.gpr[3] = PAD; cpu.gpr[4] = button; cpu.gpr[5] = 8; cpu.gpr[6] = 16; cpu.gpr[7] = 0; cpu.fpr[1] = cpu.fpr[2] = 0; func_005C0BF0(&cpu); n += (uint32_t)cpu.gpr[3] != 0; }
        return n; };
    std::vector<int> other(rates.size()), more(rates.size()); int all = 0, turbo = 0; std::vector<double> hand;
    for (int i = 0; i < 400; i++) {
        hand = { 1 }; for (int k = 0; k < 6; k++) hand.push_back(hand.back() + (k % 2 ? between(.04, .8) : between(.04, .5)));
        const int want = hits(CONSOLE, hand, 5); all++; turbo += want; for (size_t k = 0; k < rates.size(); k++) { const int is = hits(rates[k], hand, 5); other[k] += is != want; more[k] += is - want; }
    }
    title = "tapped twice"; check("the console sees some", turbo > 200, 1, 0); for (size_t k = 0; k < rates.size(); k++) { check(rates[k].name + ", hands seen another way", other[k], 0, all * .08); check(rates[k].name + ", more of them", more[k], 0, turbo * .05); }
    for (const Rate& r : rates) { check(r.name + ", 80 ms and 80 ms", hits(r, { 1, 1.08, 1.16 }, 2), 1, 0); check(r.name + ", held for 0.4 s first", hits(r, { 1, 1.4, 1.5 }, 2), 0, 0); check(r.name + ", 0.7 s between", hits(r, { 1, 1.1, 1.8 }, 2), 0, 0); }
}

/* What runs at an event, or is counted from 0 in every picture, or is worked out in one go: at every rate as often, as hard and as far as at 30. */
static void events()
{
    auto start = [](const Rate& r) { again_from_the_start(1, r.limit); cpu.gpr[31] = CAR; hits = beams = given = steps = 0; };
    auto go = [](void piece(ppu_context*)) { cpu.gpr[1] = STACK; piece(&cpu); };
    /* the hearse's coffin: it flies 4 s, 32 and 150 feet a second; at 30 it is at the place before the one it flies to */
    for (double speed : { 32., 150. }) {
        title = "the coffin at " + std::to_string((int)speed) + " feet a second"; struct Flight { std::vector<double> x, z; double end = 0, fastest = 0, lost = 0, squeezed = 1, blind = 0; };
        auto fly = [&](const Rate& r) {
            start(r); Flight f; double t = 0, was = 0; bool first = true;
            for (double dt : pictures(r, 5)) {
                picture(dt);
                if (first) {
                    first = false; go(coffin_step); const float step = (float)cpu.fpr[1]; for (uint32_t i = 0; i < 9; i++) wf(FACE + i / 3 * 16 + i % 3 * 4, i % 4 == 0); copy_bytes(TRY + 0x10, FACE, 0x30); wf(FACE + 0x48, 50); wf(TRY + 0x48, 50);
                    wf(WAY + 0x78, step); w32(WAY + 0x184, TRY); w32(WAY + 0xC0, FACE + 0x40); w32(WAY + 0xC4, FACE); wf(WAY + 0x140, (float)speed); wf(WAY + 0x148, 60); w32(0x1145624, 5); wf(0x180176C, -9000);
                    w32(SHOT + 0xCB4, 1 << 23); w32(SHOT + 0x3D4, SHOWN); w32(SHOWN, 1); w32(SHOT + 0x3CC, CAR); cpu.gpr[3] = WAY; go(func_000FF4A8); copy_bytes(FACE + 0x40, WAY + 0x200, 0x10); continue; }
                t += dt; cpu.gpr[3] = SHOT; go(func_002E1128); const double x = rf(SHOWN + 0x40);
                if (t > .1 && !given) { f.fastest = std::max(f.fastest, (x - was) / dt); f.lost = std::max(f.lost, (double)std::abs(rf(SHOT + 0x100) - was)); f.blind += rf(CAR + 0x3DD8) == 0;
                    for (int i = 0; i < 3; i++) { double s = 0; double skew = 0; for (int j = 0; j < 3; j++) s += pow(rf(SHOWN + 0x10 + 16 * i + 4 * j), 2), skew += rf(SHOWN + 0x10 + 16 * i + 4 * j) * rf(SHOWN + 0x10 + 16 * ((i + 1) % 3) + 4 * j); s -= std::abs(skew); f.squeezed = std::min(f.squeezed, s); } }
                was = x; if (t + .001 > (double)(f.x.size() + 1) / 3 - pictures(r, 5)[0]) f.x.push_back(x), f.z.push_back(rf(SHOWN + 0x48));
                if (given) { f.end = t; f.x.push_back(x); f.z.push_back(rf(SHOWN + 0x48)); break; } }
            return f; };
        const Flight want = fly(CONSOLE); check("the console: seconds", want.end, 4.2, .1); check("the console: a flight", want.x.back(), 4.2 * speed, speed / 8); check("the console: it looks where it flies", want.blind, 0, 0);
        for (const Rate& r : rates) {
            const Flight is = fly(r); check(r.name + ", seconds", is.end, want.end, .06); check(r.name + ", the whole way", is.x.back(), want.x.back(), speed * .005); check(r.name + ", how low it ends", is.z.back(), want.z.back(), 2.1); check(r.name + ", given to the physics", given, 1, 0);
            for (size_t i = 0; i + 1 < std::min(is.x.size(), want.x.size()); i++) check(r.name + ", a place on the way", is.x[i], want.x[i], speed * .07);
            check(r.name + ", never faster than it flies", std::max(is.fastest, speed * 1.02), speed * 1.02, 0); check(r.name + ", knows where it was", is.lost, 0, .01); check(r.name + ", never squeezed", is.squeezed, 1, .001); check(r.name + ", looks where it flies", is.blind, 0, 0); }
    }
    /* a jammed semi: 40 blows a picture, the last 9 do not count; put back after 5 pictures of 1/30 s of it */
    struct Jam { double off, back; };
    auto jam = [&](const Rate& r) {
        start(r); const uint32_t EVENT = CAR + 0x400, LISTENER = CAR + 0x500; w32(LISTENER + 0x14, CAR); w32(EVENT + 0x18, CAR + 0x600); double off = 0, n = 0, t = 0, back = 0;
        for (double dt : pictures(r, 2)) { picture(dt); t += dt; n++; for (int i = 0; i < 40; i++) { vm_base[CAR + 0x60F] = 0; cpu.gpr[3] = LISTENER; cpu.gpr[4] = EVENT; go(contact); off += vm_base[CAR + 0x60F] == 8; } cpu.gpr[3] = CAR; go(func_000D07DC); if (!back && r32(CAR + 0x1B70) >= 5) back = t; }
        return Jam{ off / n, back }; };
    { title = "a jammed semi"; const Jam want = jam(CONSOLE); check("the console: blows that do not count", want.off, 9, 0); check("the console: put back after", want.back, 5 / 30., .001); for (const Rate& r : rates) { const Jam is = jam(r); check(r.name + ", blows that do not count", is.off, want.off, 0); check(r.name + ", put back after", is.back, want.back, .034); } }
    /* a dropped leader's mark while his meter runs; and in the story, where it always is 12 above its place */
    same("a leader's mark", 1 / 3., 100, 1.5, [&](double& x, double) { cpu.gpr[31] = CAR; cpu.gpr[27] = CAR; cpu.gpr[3] = CAR; wf(CAR + 0x40, 1); wf(STACK + 0x160, .01f); cpu.fpr[5] = x; cpu.fpr[6] = 300; cpu.fpr[15] = -12; cpu.fpr[25] = .5; cpu.fpr[28] = 0; go(mark); x = put_down; });
    same("a leader's mark at rest", 3, 100, .1, [&](double& x, double) { cpu.gpr[31] = CAR; cpu.gpr[27] = CAR; cpu.gpr[3] = CAR; wf(CAR + 0x40, 1); wf(STACK + 0x160, .01f); cpu.fpr[5] = x; cpu.fpr[6] = 300; cpu.fpr[15] = -12; cpu.fpr[25] = .5; cpu.fpr[28] = 0; go(mark); x = put_down; });
    same("a leader's mark in the story", 1, 0, 0, [&](double& x, double) { cpu.gpr[27] = CAR; cpu.gpr[3] = 7; wf(CAR + 0x40, 1); cpu.fpr[6] = 300; cpu.fpr[15] = -12; cpu.fpr[28] = 0; go(mark_in_story); x = put_down; });
    /* a fall into the pit costs a tenth, and the car is put back in the same picture */
    auto falls = [&](const Rate& r) {
        start(r); int n = 0; double t = 0; w32(CAR, CAR + 0x700); w32(CAR + 0x710, CAR + 0x900); w32(CAR + 0x700 + 0x1A4, CAR + 0x900); wf(CAR + 0x10, 100); wf(CAR + 0x28, 100);
        for (double dt : pictures(r, 3)) { picture(dt); t += dt; if (t < .37 * (n + 1)) continue; n++; called = [](ppu_context* c) { c->gpr[3] = CAR + 0x300; }; cpu.gpr[31] = CAR; cpu.gpr[8] = CAR; cpu.gpr[21] = CAR; cpu.fpr[29] = 0; cpu.fpr[30] = .1f; go(pit); }
        return (double)rf(CAR + 0x28); };
    { title = "eight falls into the pit, health left"; const double want = falls(CONSOLE); check("the console", want, 20, .001); for (const Rate& r : rates) check(r.name, falls(r), want, .001); }
    /* half a second in a beam: damage and push together */
    same("beam of a boss", .5, 0, 1, [&](double& x, double) { if (x == 0) beams = 0; cpu.gpr[10] = 0xF47; cpu.gpr[31] = CAR; go(beam); x = beams + 1e-9; });
    /* the ridden rat rocket: its lean is a new number per picture, as large as at 30, its nose wanders as far */
    auto shake = [&](const Rate& r) { start(r); chance.seed(7); w32(CAR + 0x3D4, CAR + 0x1000); double lean = 0, n = 0, nose = 0; for (double dt : pictures(r, 300)) { picture(dt); wf(CAR + 0x184, 0); const double was = rf(CAR + 0x180); cpu.gpr[31] = CAR; go(rocket); lean += pow(rf(CAR + 0x184), 2); nose += pow(rf(CAR + 0x180) - was, 2); n++; } return std::make_pair(sqrt(lean / n), sqrt(nose)); };
    { title = "a ridden rat rocket"; const auto want = shake(CONSOLE); check("the console leans", want.first, .01 / sqrt(3), 1e-4); for (const Rate& r : rates) { const auto is = shake(r); check(r.name + ", lean", is.first, want.first, 2e-4); check(r.name + ", nose", is.second, want.second, .02 * want.second); } }
    same("the helicopter's second rotor", 1, 0, .01, [&](double& x, double) { cpu.gpr[31] = CAR; cpu.fpr[31] = 1; w32(CAR + 0x7BD0, CAR + 0x1000); wf(CAR + 0x7C04, (float)x); go(rotor); x = rf(CAR + 0x7C04); });
    /* the camera of a script (D5440) gets faster up to a limit and turns after the stick: to the left, to the right */
    for (float side : { 1.f, -1.f }) for (double seconds : { 1., 3. }) same("camera of a script", seconds, 0, seconds > 1 ? .012 : .006, [&, side](double& x, double) {
        const uint32_t C = CAR + 0x100, EYE = CAR + 0x2000; if (x == 0) wf(C + 0x80, 0); w32(C + 0x60, 2); w32(C + 0x70, EYE); wf(C + 0x20, .003f); wf(EYE + 0x8974, side); wf(C + 0x78, (float)x); cpu.gpr[3] = C; go(func_000D5440); x = rf(C + 0x78); });
}

/* k = 1: every rule hands back what it got, to the bit. Else: the Rust functions, which the played build uses, give the same bits. */
#ifdef TWINS
extern "C" {
double rs_when(uint64_t, uint64_t, double, double); double rs_part(double); double rs_over(double); double rs_keep(double); double rs_mix(double); double rs_last(double); double rs_span(double); double rs_since(double); double rs_tick_f(double, double); double rs_pick(double, double); double rs_run(double, double); double rs_rest(double, double); double rs_halfway(double, double);
uint64_t rs_count(uint64_t); uint64_t rs_room(uint64_t); uint64_t rs_number(uint64_t); uint64_t rs_undo(uint64_t, uint64_t); uint64_t rs_tick_r(uint64_t, uint64_t); uint64_t rs_least(uint64_t, uint64_t); int rs_on(void); int rs_tick(void);
void rs_vpart(ppu_vr*, const ppu_vr*); void rs_vover(ppu_vr*, const ppu_vr*); void rs_vkeep(ppu_vr*, const ppu_vr*); void rs_vmix(ppu_vr*, const ppu_vr*); void rs_vlost(ppu_vr*, double);
}
#endif
static void bits()
{
    using D1 = double (*)(double); using D2 = double (*)(double, double); using R1 = uint64_t (*)(uint64_t); using R2 = uint64_t (*)(uint64_t, uint64_t); using V2 = void (*)(ppu_vr*, const ppu_vr*);
#ifdef TWINS
#define WITH(cpp, rust) { #cpp, tm_rate_##cpp, rust }
#define WITHV(cpp, rust) { #cpp, vmx_rate_##cpp, rust }
#else
#define WITH(cpp, rust) { #cpp, tm_rate_##cpp, nullptr }
#define WITHV(cpp, rust) { #cpp, vmx_rate_##cpp, nullptr }
#endif
    struct { const char* n; D1 c, r; } d1[] = { WITH(part, rs_part), WITH(over, rs_over), WITH(keep, rs_keep), WITH(mix, rs_mix), WITH(last, rs_last), WITH(span, rs_span), WITH(since, rs_since) };
    struct { const char* n; D2 c, r; } d2[] = { WITH(tick_f, rs_tick_f), WITH(pick, rs_pick), WITH(run, rs_run), WITH(rest, rs_rest), WITH(halfway, rs_halfway) };
    struct { const char* n; R1 c, r; } r1[] = { WITH(count, rs_count), WITH(room, rs_room), WITH(number, rs_number) };
    struct { const char* n; R2 c, r; } r2[] = { WITH(undo, rs_undo), WITH(tick_r, rs_tick_r), WITH(least, rs_least) };
    struct { const char* n; V2 c, r; } v2[] = { WITHV(part, rs_vpart), WITHV(over, rs_vover), WITHV(keep, rs_vkeep), WITHV(mix, rs_vmix) };
    auto raw = [](double d) { uint64_t w; memcpy(&w, &d, 8); return w; };
    std::mt19937_64 dice(1); auto number = [&]() -> double { const uint64_t w = dice(); double d; switch (dice() % 8) { case 0: memcpy(&d, &w, 8); return d; case 1: return as_float((uint32_t)w); case 2: return 0; case 3: return -(double)(float)(w % 1000 / 999.); case 4: return (float)(w % 100000 / 7.); default: return (float)(w % 100000 / 99999.); } };
    uint64_t moved = 0, differ = 0; std::string who;
    for (int i = 0; i < 400000; i++) {
        const bool one = i % 4 == 0; const double k = one ? 1 : i % 4 == 1 ? 30. / 165 : (double)(1 + dice() % 1000) / 1001; const uint32_t tick = one || dice() % 3 == 0;
        tm_rate_now = { k, one ? 1 : k / .37, one ? .5 : 1 - pow(.5, k), one ? 0 : k / 30, tick, one ? 0u : (uint32_t)dice(), !one };
        const double a = number(), b = number(); const uint64_t p = dice() % 3 ? dice() % 200000 : dice(), q = dice(); ppu_vr v, x, y; for (int l = 0; l < 4; l++) tm_rate_set_lane(&v, l, (float)number()); if (dice() % 2) v.d[1] = v.d[0] = v.w[0] * 0x100000001ull;
        for (auto& f : d1) { const uint64_t c = raw(f.c(a)); if (one && c != raw(a)) moved++, who = f.n; if (f.r && raw(f.r(a)) != c) differ++, who = f.n; }
        for (auto& f : d2) { const uint64_t c = raw(f.c(a, b)); if (one && c != raw(a)) moved++, who = f.n; if (f.r && raw(f.r(a, b)) != c) differ++, who = f.n; }
        for (auto& f : r1) { const uint64_t c = f.c((uint32_t)p); if (one && c != (uint32_t)p) moved++, who = f.n; if (f.r && f.r((uint32_t)p) != c) differ++, who = f.n; }
        for (auto& f : r2) { const uint64_t c = f.c(p, q); if (one && c != p) moved++, who = f.n; if (f.r && f.r(p, q) != c) differ++, who = f.n; }
        for (auto& f : v2) { f.c(&x, &v); if (one && memcmp(&x, &v, 16)) moved++, who = f.n; if (f.r) { f.r(&y, &v); if (memcmp(&x, &y, 16)) differ++, who = f.n; } }
        x = v; vmx_rate_lost(&x, b); if (one && memcmp(&x, &v, 16)) moved++, who = "lost";
#ifdef TWINS
        for (uint64_t is : { p, q, p | 1ull << 40 }) if (raw(rs_when(is, p, a, b)) != raw(tm_rate_when(is, p, a, b))) differ++, who = "when";
        y = v; rs_vlost(&y, b); if (memcmp(&x, &y, 16) || rs_on() != tm_rate_on() || rs_tick() != tm_rate_tick()) differ++, who = "lost, on or tick";
#endif
    }
    title = "bits"; check("at 30 pictures nothing changes: " + who, (double)moved, 0, 0); check("C++ and Rust: " + who, (double)differ, 0, 0);
}

static void cost()
{
    tm_rate_now.k = 30. / 165; volatile double x = .3, y = 0; const uint32_t old = word(0);
    auto ns = [&](auto f) { const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 5000000; i++) y = f(x); return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count() / 5e6; };
    const double nothing = ns([](double v) { return v; });
    printf("ns a call: step %.1f, share %.1f, kept %.1f, a shot %.1f; the clock %.1f\n", ns([](double v) { return tm_rate_part(v); }) - nothing, ns([](double v) { return tm_rate_mix(v); }) - nothing, ns([](double v) { return tm_rate_keep(v); }) - nothing,
           ns([=](double v) { return tm_rate_again(v, old); }) - nothing, ns([](double v) { return tm_rate_clock(v / 50, 0); }) - nothing);
#ifdef TWINS
    printf("   in Rust: step %.1f, share %.1f, kept %.1f\n", ns([](double v) { return rs_part(v); }) - nothing, ns([](double v) { return rs_mix(v); }) - nothing, ns([](double v) { return rs_keep(v); }) - nothing);
#endif
}

int main(int argc, char** argv)
{
    vm_base = (uint8_t*)calloc(1, MEMORY + 16); FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr; if (!f || !vm_base) { puts("rate_test <the program's memory as loaded>"); return 2; }
    image.resize(0x01A00000); const size_t n = fread(image.data(), 1, image.size(), f); fclose(f); if (n < 0x01000000) return 2;
    std::mt19937 dice(3); for (int i = 0; i < 997; i++) rates.back().fps.push_back(32 + dice() % 209);
#define PART(f) if (argc < 3 || !strcmp(argv[2], #f) || !strcmp(argv[2], "cost")) f()
    PART(every_rule); PART(ways); PART(clocks); PART(shots); PART(waits); PART(waits_on); PART(blows); PART(files); PART(moves); PART(store); PART(ground); PART(turns); PART(parts); PART(long_sums); PART(bursts); PART(taps); PART(events); PART(bits);
    if (argc > 2 && !strcmp(argv[2], "cost")) cost();
    printf("%d checks, %d bad\n", checks, bad); return bad != 0;
}

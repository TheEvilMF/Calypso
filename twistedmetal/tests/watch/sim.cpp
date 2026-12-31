// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The cameras and the director of somebody who watches (the real tm_watch_cam.cpp and tm_watch_director.cpp) without the game: cars that drive, fight, jump and die in a small town of boxes, frame by frame.
 * sim.exe <seconds> <frames a second> <seed> <director | chase | close | wide | orbit | free | step>. It says how often it cut, how long pictures stood, and the worst jerk of the picture between two cuts. TM_WATCH_TRACE=file has all of it. */
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../src/tm_watch.h"
#include "../../src/tm_watch_in.h"
using namespace tm_watch_in;
extern "C" { const void* g_tm_gameface; void* g_tm_gamefile; int cellPad_mouse_aim(double* x, double* y) { *x = *y = 0; return 0; } int cellPad_mouse_notches(void) { return 0; } PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*); }
uint8_t* vm_base; static void nothing(void*) {} static int s_matrices; static void matrices(void*) { s_matrices++; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { return a == 0x006808B8u ? matrices : nothing; }
bool tm_mouse_page(void) { return false; } bool tm_watch_in::last_picture() { return false; } bool tm_watches(uint32_t p) { return p == 8; } bool tm_watch_view(void) { return true; }
int tm_watch_in::my_place() { return 8; } static int s_by[16];
extern "C" { int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size, g_null_sweep_hi, g_barrier_sync_watch, ppu_hle_inject_base = 0xFFF00000u; const unsigned char* g_spu_coh_bits;
#undef vm_read8
#undef vm_read32
#undef vm_read64
#undef vm_write8
#undef vm_write32
#undef vm_write64
uint8_t vm_read8(uint64_t a) { return vm_base[(uint32_t)a]; } uint32_t vm_read32(uint64_t a) { uint32_t v; memcpy(&v, vm_base + (uint32_t)a, 4); return _byteswap_ulong(v); } uint64_t vm_read64(uint64_t a) { uint64_t v; memcpy(&v, vm_base + (uint32_t)a, 8); return _byteswap_uint64(v); }
void vm_write8(uint64_t a, uint8_t v) { vm_base[(uint32_t)a] = v; } void vm_write32(uint64_t a, uint32_t v) { v = _byteswap_ulong(v); memcpy(vm_base + (uint32_t)a, &v, 4); } void vm_write64(uint64_t a, uint64_t v) { v = _byteswap_uint64(v); memcpy(vm_base + (uint32_t)a, &v, 8); } }
#ifndef SIM_NO_MAIN
int tm_watch_in::killer(int p) { return p >= 0 && p < 16 ? s_by[p] : -1; }
static Sticks s_sticks; Sticks tm_watch_in::sticks() { return s_sticks; }
#endif
struct Box { P3 a, b; }; static std::vector<Box> s_box; static int s_rays;
static double ray(const P3& from, const P3& to, double ball) /* 0..1 */ { s_rays++; double best = 1; for (const Box& b : s_box) { double t0 = 0, t1 = 1; bool hit = true; const double f[3] = { from.x, from.y, from.z }, d[3] = { to.x - from.x, to.y - from.y, to.z - from.z }, lo[3] = { b.a.x - ball, b.a.y - ball, b.a.z - ball }, hi[3] = { b.b.x + ball, b.b.y + ball, b.b.z + ball };
    for (int i = 0; i < 3 && hit; i++) { if (std::fabs(d[i]) < 1e-9) { hit = f[i] > lo[i] && f[i] < hi[i]; continue; } double u = (lo[i] - f[i]) / d[i], v = (hi[i] - f[i]) / d[i]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); hit = t0 <= t1; } if (hit && t0 > 0) best = std::min(best, t0); }
    if (to.z < ball && from.z > ball) best = std::min(best, (from.z - ball) / (from.z - to.z)); return best; }
double tm_look_room(ppu_context*, uint32_t, const double f[3], const double e[3]) { return ray({ f[0], f[1], f[2] }, { e[0], e[1], e[2] }, 2.2); }
bool tm_look_ground(ppu_context*, const double at[3], double above, double below, double* z) { if (at[2] + above < 0 || at[2] - below > 0) return false; *z = 0; return true; }
bool tm_look_slide(ppu_context*, const double f[3], double t[3], double, double[3]) { if (ray({ f[0], f[1], f[2] }, { t[0], t[1], t[2] }, 0) >= 1) return false; for (int i = 0; i < 3; i++) t[i] = f[i]; return true; }
bool tm_look_clear(ppu_context*, const double f[3], const double t[3]) { return ray({ f[0], f[1], f[2] }, { t[0], t[1], t[2] }, 0) >= 1; }
static void wf(uint32_t a, double v) { const float f = (float)v; uint32_t u; memcpy(&u, &f, 4); vm_write32(a, u); }
struct Drv { P3 at; double yaw, steer = 0, speed = 80, vz = 0, health = 1, dead = 0, think = 0; int foe = -1; } s_d[8];
static double rnd() { return rand() / (double)RAND_MAX; }
static P3 place() { for (;;) { const P3 p = { rnd() * 1200 - 600, rnd() * 1200 - 600, 3 }; bool in = false; for (const Box& b : s_box) in |= p.x > b.a.x - 12 && p.x < b.b.x + 12 && p.y > b.a.y - 12 && p.y < b.b.y + 12; if (!in) return p; } }
static void put(int i)
{
    const Drv& d = s_d[i]; const uint32_t v = vehicle((uint32_t)i), n = vm_read32(v + V_NODE); const P3 f = { std::sin(d.yaw), std::cos(d.yaw), 0 }; const P3 r = { f.y, -f.x, 0 }; const auto w3 = [](uint32_t a, const P3& p) { wf(a, p.x); wf(a + 4, p.y); wf(a + 8, p.z); };
    w3(n + 0x10, r); w3(n + 0x20, f); w3(n + 0x30, { 0, 0, 1 }); w3(n + 0x40, d.at); wf(v + V_MOST, 100); wf(v + V_HEALTH, 100 * std::max(d.health, 0.0)); vm_write32(v + V_LOADED, 4); vm_write32(v + V_ON_MAP, d.dead > 0 ? 0 : 1u << 30);
}
static void drive(int i, double dt)
{
    Drv& d = s_d[i]; if (d.dead > 0) { if ((d.dead -= dt) <= 0) { d = {}; d.at = place(); d.yaw = rnd() * 6.28; } put(i); return; }
    if ((d.think -= dt) <= 0) { d.think = 0.4 + rnd(); double best = 1e9; for (int j = 0; j < 8; j++) if (j != i && s_d[j].dead <= 0) { const double l = len(s_d[j].at - d.at); if (l < best) { best = l; d.foe = j; } } double to = d.foe >= 0 ? std::atan2(s_d[d.foe].at.x - d.at.x, s_d[d.foe].at.y - d.at.y) : 0; if (rnd() < 0.3) to += rnd() * 3 - 1.5; d.steer = std::clamp(std::remainder(to - d.yaw, 6.28318) * 1.5, -1.8, 1.8); d.speed = 40 + rnd() * 110; if (rnd() < 0.05) d.vz = 25; if (rnd() < 0.03) d.steer = 7; }
    d.yaw += d.steer * dt; P3 to = d.at + P3{ std::sin(d.yaw), std::cos(d.yaw), 0 } * (d.speed * dt); for (const Box& b : s_box) if (to.x > b.a.x - 6 && to.x < b.b.x + 6 && to.y > b.a.y - 6 && to.y < b.b.y + 6) { d.yaw += 2.2 * dt; to = d.at; break; } if (std::fabs(to.x) > 900 || std::fabs(to.y) > 900) { to = d.at; d.yaw += 2 * dt; } d.at = to;
    d.vz -= 32 * dt; d.at.z += d.vz * dt; if (d.at.z < 3) { d.at.z = 3; d.vz = 0; } d.at.z += std::sin(GetTickCount() * 0.0) * 0;
    if (d.foe >= 0 && s_d[d.foe].dead <= 0 && len(s_d[d.foe].at - d.at) < 150 && rnd() < dt * 0.8) { Drv& o = s_d[d.foe]; o.health -= 0.08 + rnd() * 0.12; if (o.health <= 0) { o.dead = 4; s_by[d.foe] = i; } } put(i);
}
static void sim_world(ppu_context& ctx, int seed)
{
    srand((unsigned)seed); vm_base = (uint8_t*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_NOACCESS); for (const uint32_t a : { 0x00E00000u, 0x00F00000u, 0x01000000u, 0x01200000u, 0x01500000u, 0x01600000u, 0x01700000u, 0x01800000u, 0x01900000u, 0x01A00000u, 0x20000000u, 0x7F400000u, 0x7F500000u, 0x7F600000u, 0x7F700000u }) VirtualAlloc(vm_base + a, 0x100000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + 0x00FE0000u, 0x100000, MEM_COMMIT, PAGE_READWRITE);
    for (int k = 0; k < 60; k++) { const P3 p = { rnd() * 1600 - 800, rnd() * 1600 - 800, 0 }; s_box.push_back({ p, p + P3{ 30 + rnd() * 80, 30 + rnd() * 80, 10 + rnd() * 60 } }); }
    ctx.gpr[1] = 0x200F0000u; vm_write32(0x01A41570u, 0x20080000u); vm_write8(MODE, 0); wf(CAMERA + 0x134, -28); wf(CAMERA + 0x138, 10); vm_write32(CAMERA + 0x174, 2); vm_write32(0x00FBB010u + 0x24A0u, 1);
    for (int i = 0; i < 16; i++) { vm_write8(player(i) + P_VEHICLE, (uint8_t)i); if (i > 8) continue; const uint32_t v = 0x20000000u + i * 0x8000u; vm_write32(VEHICLES + 4 * i, v); vm_write32(v + V_NODE, v + 0x7000u); vm_write32(v, 0x20090000u); vm_write8(v + 0x4F54u, (uint8_t)i); vm_write32(driver_of(i) + C_WHO, i < 3 ? 1 : i < 8 ? 2 : 1); vm_write32(player(i) + P_STATE, 12); if (i < 8) { s_d[i].at = place(); put(i); } }
}
#ifndef SIM_NO_MAIN
int main(int argc, char** argv)
{
    const double secs = atof(argv[1]), rate = atof(argv[2]); const std::string what = argv[4]; static ppu_context ctx; sim_world(ctx, atoi(argv[3]));
    if (what != "director") { director_set(false); } double t = 0, cut_at = 0, moved = 0; int cuts = 0, glides = 0, frames = 0, was_place = -1; std::vector<double> stood; double worst_turn = 0, worst_eye = 0, nearest = 1e9, inside = 0; P3 eye1{}, eye2{}, f1{}, f2{}; int calm = 0, with_car = 0, off = 0, low = 0; std::vector<double> turns, eyes; bool started = false; double dt1 = 0;
    while (t < secs) {
        const double dt = 1 / rate * (0.85 + 0.3 * rnd()); uint64_t b; memcpy(&b, &dt, 8); vm_write64(0x017DFE70u, b); vm_write32(0x0194B524u, (uint32_t)++frames); t += dt;
        cam_frame(&ctx, true); if (!started && followed() >= 0) { started = true; if (what == "director") {} else for (int k = 0; k < (what == "close" ? 1 : what == "wide" ? 2 : what == "orbit" ? 3 : 0); k++) { ask_way(); cam_frame(&ctx, true); } if (what == "free") ask_free(); }
        if (what == "step" && frames % (int)(rate * 4) == 0) ask_step(1); if (what == "free") { s_sticks.y = std::fmod(t, 6) < 3 ? 1.0f : 0.0f; s_sticks.look_x = std::fmod(t, 5) < 1.5 ? 0.8f : 0.0f; s_sticks.look_y = std::sin(t) > 0.8 ? -0.5f : 0; s_sticks.fast = std::fmod(t, 20) > 14; }
        const double made = moved > 0 ? moved : dt; moved = dt; /* as in the title: the cars have made the step of the picture before, and the picture is measured by that */ for (int i = 0; i < 8; i++) drive(i, made); const int m = s_matrices; tm_watch_camera(&ctx); const bool cut = s_matrices != m; const uint32_t v = 0x20080000u; const P3 e = { vm_f32(v + 0x310), vm_f32(v + 0x314), vm_f32(v + 0x318) }, f = { vm_f32(v + 0x2F0), vm_f32(v + 0x2F4), vm_f32(v + 0x2F8) }, r = { vm_f32(v + 0x2E0), vm_f32(v + 0x2E4), vm_f32(v + 0x2E8) };
        if (!(len(e) < 1e5) || std::fabs(len(f) - 1) > 1e-3 || std::fabs(dot(f, r)) > 1e-3 || std::fabs(len(r) - 1) > 1e-3) { printf("BROKEN at %.2f: eye %g %g %g ahead %g %g %g\n", t, e.x, e.y, e.z, f.x, f.y, f.z); return 1; }
        if (followed() != was_place && was_place >= 0) { stood.push_back(t - cut_at); cut_at = t; if (!cut) glides++; } was_place = followed(); if (cut) { cuts++; calm = 0; } else calm++;
        if (const Car& c = car(followed()); c.there && way() != FREE) { const P3 u = { vm_f32(v + 0x300), vm_f32(v + 0x304), vm_f32(v + 0x308) }, d = c.at - e; const double deep = dot(d, f) * 0.42, x = dot(d, r) / deep * 0.5625, y = dot(d, u) / deep; with_car++; const bool out = !(deep > 0) || std::fabs(x) > 0.95 || std::fabs(y) > 0.95; off += out; low += out || y < -0.62; if (out && getenv("SIM_SAY")) printf("  not in the picture at %.2f way %d place %d since %.2f\n", t, way(), followed(), since_cut()); }
        if (calm >= 2) { const double turn = len((f - f1) * (1 / made) - (f1 - f2) * (1 / dt1)) * 57.3, acc = len((e - eye1) * (1 / made) - (eye1 - eye2) * (1 / dt1)); turns.push_back(turn); eyes.push_back(acc); if (turn > worst_turn) worst_turn = turn; if (turn > 60) { if (getenv("SIM_SAY")) printf("  turn jerk %.0f at %.2f way %d place %d since %.2f\n", turn, t, way(), followed(), since_cut()); } if (acc > worst_eye) worst_eye = acc; if (acc > 250) { if (getenv("SIM_SAY")) printf("  eye jerk %.0f at %.2f way %d place %d since %.2f\n", acc, t, way(), followed(), since_cut()); } }
        for (const Box& x : s_box) if (e.x > x.a.x && e.x < x.b.x && e.y > x.a.y && e.y < x.b.y && e.z < x.b.z) { inside += dt; if (getenv("SIM_SAY")) printf("  in a wall at %.2f way %d place %d since %.2f\n", t, way(), followed(), since_cut()); break; } if (e.z < nearest) nearest = e.z; eye2 = eye1; eye1 = e; f2 = f1; f1 = f; dt1 = made; }
    std::sort(turns.begin(), turns.end()); std::sort(eyes.begin(), eyes.end()); const auto q = [](const std::vector<double>& v, double p) { return v.empty() ? 0 : v[(size_t)(p * (v.size() - 1))]; }; double least = 1e9, sum = 0; for (double s : stood) { least = std::min(least, s); sum += s; }
    printf("%-8s %.0f s at %.0f: %d cuts, %d glides to others, a picture stands %.1f s (least %.1f); change of turning (deg/s from picture to picture) half %.2f, 99%% %.1f, worst %.0f; of the way (ft/s) half %.2f, 99%% %.1f, worst %.0f; lowest %.1f ft, inside a wall %.2f s, %.1f rays a picture; his car out of the picture %.1f%%, out of it or under the plate %.1f%%\n", what.c_str(), secs, rate, cuts, glides, stood.empty() ? secs : sum / stood.size(), stood.empty() ? 0 : least, q(turns, .5), q(turns, .99), worst_turn, q(eyes, .5), q(eyes, .99), worst_eye, nearest, inside, (double)s_rays / frames, with_car ? 100.0 * off / with_car : 0, with_car ? 100.0 * low / with_car : 0); return 0;
}
#endif

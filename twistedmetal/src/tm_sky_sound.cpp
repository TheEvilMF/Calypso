// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What the weathers sound like: RAIN, SNOW (wind). As made, clear and fog: nothing here runs, nothing is in memory. All of it is computed on this PC when a match with such a weather loads (tm_sky_sound_make.h), on a
 * thread of its own that everybody else goes before: about a second.
 *
 * The title's main thread says once a frame what is wanted (tm_sky_sound_update); the mixer's thread (cellAudio.c, blocks of 5.33 ms) adds it and never waits for anything:
 *   - as loud as the title's own effects are just now (its mixer's number for the group SFX: the player's slider, the fade of its pause menu, all in it), so it is silent in the pause as they are, and stands still meanwhile.
 *   - under everything else: it is about 10 dB below a match, and gives way by up to 6 dB more when the title is loud (engine, weapons, announcer, music). It never makes the sum clip.
 *   - under a roof it is dull and quieter. One ray at a time goes from each player's ears up into the sky, 13 ways in turn: how many of them come through says how open the place is.
 *   - when the match is over it fades within a second.
 * TM_SKY_SOUND_LOG=1 (testing): what it does, every two seconds. TM_SKY_SOUND_OUT=<file>: only the weather, as raw f32 stereo 48 kHz, as AUDIO_WAV has the whole mix.
 */
#include "tm_sky_sound.h"
#include "tm_sky_sound_make.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include "tm_guest.h"
#include "tm_sky.h"
#include "tm_test_env.h"

extern "C" void cellAudio_weather(void (*mix)(float* stereo, float (*pairs)[512], unsigned frames));
bool tm_look_clear(ppu_context* ctx, const double from[3], const double to[3]);      /* tm_look.cpp: nothing of the map between the two */

namespace {
using sky_make::Sound;
enum { RAIN = WX_RAIN, SNOW = WX_SNOW };
bool sounds(int w) { return w == RAIN || w == SNOW; }

/* ---- making them ---- */
enum Loop { L_RAIN, L_SNOW, LOOPS };
std::atomic<const Sound*> s_loop[LOOPS];      /* made once, kept */
template <class T> void done(std::atomic<const Sound*>& to, T make) { if (to.load()) return; try { to = new Sound(make()); } catch (const std::bad_alloc&) { fprintf(stderr, "[sky] sound: no memory for it\n"); } }
std::atomic<bool> s_makes;
void make(int weather)      /* asked for at every start of a level: what is there already is not made again */
{
    if (s_makes.exchange(true)) return;
    try { std::thread([weather] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); const ULONGLONG t = GetTickCount64(); size_t n = 0;
        if (weather == RAIN) done(s_loop[L_RAIN], sky_make::rain_steady);
        if (weather == SNOW) done(s_loop[L_SNOW], sky_make::wind_snow);
        for (auto& s : s_loop) if (s.load()) n += s.load()->pcm.size() * 2;
        fprintf(stderr, "[sky] sound: made in %.1f s, %.0f MB\n", (GetTickCount64() - t) / 1000.0, n / 1048576.0); fflush(stderr); s_makes = false; }).detach(); } catch (const std::exception&) { s_makes = false; }
}

/* ---- from the title's thread to the mixer's ---- */
std::atomic<int> s_weather{ 0 }; std::atomic<float> s_loud{ 0 }, s_open{ 1 }; std::atomic<ULONGLONG> s_said{ 0 }; std::atomic<bool> s_plays{ false };      /* 0 = nothing wanted; the effects' loudness; how open the place is; when it was said */

/* ---- the mixer's thread ---- */
constexpr float HIGH[LOOPS] = { 0.095f, 0.190f };      /* rain: 4 dB less than in 1.1.8. The loops are made 19 dB under full; a match is about 28 dB under it */
constexpr unsigned MOST = 256;
struct Dull {      /* two poles for both ears: a roof over us */
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x[4][2] = {}, y[4][2] = {}; float at = -1;
    void to(float hz) { if (std::fabs(hz - at) < 1) return; at = hz; const auto t = sky_make::Two::of('l', hz, 0.62); b0 = t.b0; b1 = t.b1; b2 = t.b2; a1 = t.a1; a2 = t.a2; }
    float go(int c, double v) { double* const p = x[c]; double* const q = y[c]; const double o = b0 * v + b1 * p[0] + b2 * p[1] - a1 * q[0] - a2 * q[1]; p[1] = p[0]; p[0] = v; q[1] = q[0]; q[0] = std::fabs(o) < 1e-15 ? 0 : o; return (float)o; }
};
struct Mixer {
    float all = 0, loop[LOOPS] = {}, open = 1, loud = 0, held = 1; size_t at[LOOPS] = {}; Dull rain, wind; FILE* out = nullptr;
    static float near_to(float is, float want, float seconds) { return is + (want - is) * (1 - std::exp(-(float)sky_make::STEP / sky_make::RATE / seconds)); }
    void block(float* x, float (*pairs)[512], unsigned n);
} s_m;
void Mixer::block(float* x, float (*pairs)[512], unsigned n)
{
    double e = 0; float peak = 0; for (unsigned i = 0; i < 2 * n; i++) { e += (double)x[i] * x[i]; peak = std::max(peak, std::fabs(x[i])); } const float now = (float)std::sqrt(e / (2.0 * n)); loud = near_to(loud, now, now > loud ? 0.06f : 0.7f);      /* the title, just now */
    const int w = s_weather.load(std::memory_order_relaxed); const bool wanted = w && GetTickCount64() - s_said.load(std::memory_order_relaxed) < 1000;      /* its thread stands still, a level loads: silence */
    const float want = wanted ? s_loud.load(std::memory_order_relaxed) : 0, was = all; all = want > all ? near_to(all, want, wanted && all < 0.02f ? 0.9f : 0.25f) : near_to(all, want, w ? 0.05f : 0.35f); if (all < 0.0003f && want <= 0) all = 0;
    if (all <= 0 && was <= 0) { if (!w) { for (float& g : loop) g = 0; s_plays = false; } return; }
    const float under = loud > 0.032f ? std::max(0.5f, std::pow(0.032f / loud, 0.45f)) : 1.0f; open = near_to(open, s_open.load(std::memory_order_relaxed), 0.22f);
    const float o = std::clamp(open, 0.0f, 1.0f); rain.to(750 * std::pow(21.0f, o)); wind.to(420 * std::pow(37.0f, o));
    float r[2 * MOST] = {}, b[2 * MOST] = {}, wi[2 * MOST] = {}, bw[2 * MOST] = {}, sum[2 * MOST], back[2 * MOST];
    const bool on[LOOPS] = { w == RAIN, w == SNOW };
    for (int l = 0; l < LOOPS; l++) {
        const Sound* const s = s_loop[l].load(std::memory_order_acquire); const float g0 = loop[l]; if (!s) continue; const float g1 = loop[l] = near_to(g0, (on[l] || (!w && g0 > 0)) ? 1.0f : 0.0f, 0.5f); if (g0 < 1e-4f && g1 < 1e-4f) continue;
        const size_t len = s->frames(), other = len * 3 / 7; const int16_t* const p = s->pcm.data(); float* const to = l == L_RAIN ? r : wi; float* const ba = l == L_RAIN ? b : bw; size_t a = at[l];
        for (unsigned i = 0; i < n; i++) { const float g = (g0 + (g1 - g0) * (float)i / (float)n) * HIGH[l] / 32768; to[2 * i] += p[2 * a] * g; to[2 * i + 1] += p[2 * a + 1] * g; if (pairs) { const size_t q = (a + other) % len; ba[2 * i] += p[2 * q] * g; ba[2 * i + 1] += p[2 * q + 1] * g; } if (++a == len) a = 0; }
        at[l] = a; }
    const float kr = 0.36f + 0.64f * o, kw = 0.25f + 0.75f * o; float ours = 0;
    for (unsigned i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
        const unsigned j = 2 * i + c; const float d = rain.go(c, r[j]) * kr * under + wind.go(c, wi[j]) * kw * under; sum[j] = d; ours = std::max(ours, std::fabs(sum[j])); if (pairs) back[j] = (rain.go(2 + c, b[j]) * kr + wind.go(2 + c, bw[j]) * kw) * under; }
    const float room = std::max(0.12f, 0.96f - peak), h0 = held, fits = ours * std::max(was, all) > room ? room / (ours * std::max(was, all)) : 1; held = fits < held ? fits : near_to(held, fits, 0.3f);      /* the sum does not clip because of us */
    for (unsigned i = 0; i < n; i++) { const float k = (float)i / (float)n, g = (was + (all - was) * k) * (h0 > held ? held : h0 + (held - h0) * k); for (int c = 0; c < 2; c++) { const unsigned j = 2 * i + c; sum[j] *= g; x[j] += sum[j]; if (pairs) { pairs[0][j] += sum[j] * 0.75f; pairs[2][j] += back[j] * g * 0.75f; } } }
    if (out) fwrite(sum, 4, 2 * n, out);
}
void mix(float* x, float (*pairs)[512], unsigned n)
{
    if (!s_plays.load(std::memory_order_acquire) || n > MOST) { if (s_m.out) { static const float none[2 * MOST] = {}; fwrite(none, 4, 2 * std::min(n, MOST), s_m.out); } return; }
    const auto before = s_m.out ? ftell(s_m.out) : 0; s_m.block(x, pairs, n); if (s_m.out && ftell(s_m.out) == before) { static const float none[2 * MOST] = {}; fwrite(none, 4, 2 * n, s_m.out); }
}

/* ---- the title's thread ---- */
constexpr uint32_t LEVEL = 0x00F3EB44u /* the match; + 0x1C6C: 2 it is on, 5 it is over, 3 it is left */, SFX = 0x0192CA14u /* the title's mixer: how loud the group SFX is, the slider and its pause in it */, EARS = 0x0192B000u /* +20 where they are, +64 is there a player; 0x60 each */;
float number(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
struct Ears { float open[13]; bool known = false; } s_ears[4]; int s_ray;
constexpr double UP = 500, SIDE = 260;
void listen(ppu_context* ctx, bool first)      /* one ray for each player, a hundred times a second at most */
{
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (first) for (Ears& e : s_ears) e.known = false; else if (now - last < 9) return; last = now;
    const int k = s_ray = (s_ray + 5) % 13; double sum = 0; int n = 0;
    for (int i = 0; i < 4; i++) {
        const uint32_t at = EARS + 0x60u * (uint32_t)i; if (!vm_read8(at + 0x64u)) { s_ears[i].known = false; continue; } Ears& e = s_ears[i]; const double p[3] = { number(at + 0x20u), number(at + 0x24u), number(at + 0x28u) }; if (!(std::fabs(p[0]) < 1e6 && std::fabs(p[1]) < 1e6 && std::fabs(p[2]) < 1e6)) continue;
        for (int j = e.known ? k : 0, last_ = e.known ? k : 12; j <= last_; j++) {      /* 0 straight up, 1..6 steep, 7..12 flat */
            const double turn = (j - 1) * 1.0471976 + (j > 6 ? 0.5236 : 0), up = j > 6 ? 0.36 : 0.85, flat = std::sqrt(1 - up * up), l = j ? SIDE : UP; const double q[3] = { p[0] + (j ? std::cos(turn) * flat * l : 0), p[1] + (j ? std::sin(turn) * flat * l : 0), p[2] + (j ? up : 1) * l }; e.open[j] = tm_look_clear(ctx, p, q) && (j > 6 || tm_look_clear(ctx, q, p)) /* many a roof has no underside: from above it is there */ ? 1.0f : 0.0f; }
        e.known = true; double o = e.open[0] * 4; for (int j = 1; j < 13; j++) o += e.open[j] * (j > 6 ? 0.45 : 1.0); sum += std::min(1.0, o / 8.2); n++; }      /* a street between houses is open */
    if (n) s_open = (float)(sum / n);
}
}   // namespace

void tm_sky_sound_update(ppu_context* ctx)
{
    static uint32_t level; static bool on; static int made; const rsx_weather sky = tm_sky_now(); const int w = sky.kind; const uint32_t l = vm_read32(LEVEL);
    if (!sounds(w)) { if (on) { on = false; s_weather = 0; } made = 0; return; }
    if (made != w && !s_makes) { made = w; make(w); static bool once; if (!once) { once = true; if (const char* const f = tm_test_env("TM_SKY_SOUND_OUT")) s_m.out = fopen(f, "wb"); cellAudio_weather(mix); } }
    const bool runs = sky.play && l > 0x10000u && vm_read32(l + 0x1C6Cu) == 2u;
    if (runs != on || (runs && l != level)) { on = runs; level = l; s_weather = runs ? w : 0; if (runs) { listen(ctx, true); s_m.open = s_open; s_said = GetTickCount64(); s_plays.store(true, std::memory_order_release); } fprintf(stderr, "[sky] sound: %s\n", !runs ? "the match is over, it fades" : w == RAIN ? "rain" : "wind with snow"); fflush(stderr); }
    if (!runs) return;
    listen(ctx, false); s_loud = std::clamp(number(SFX), 0.0f, 1.0f); s_said = GetTickCount64();
    static const bool log = tm_test_env("TM_SKY_SOUND_LOG") != nullptr; static ULONGLONG said; if (log && GetTickCount64() - said > 2000) { said = GetTickCount64(); fprintf(stderr, "[sky] sound: effects %.2f, open %.2f, plays at %.2f, the title %.1f dB, clock %.1f\n", s_loud.load(), s_open.load(), s_m.all, 20 * std::log10(s_m.loud + 1e-6f), sky.seconds); fflush(stderr); }
}

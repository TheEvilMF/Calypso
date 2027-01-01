// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The beat of Thumper's Sound Wave: 2.75 s of it, its first hit on the first wave, its second on the second. Calypso's own beat; tm_newcars_beat_pcm.h holds it (48 kHz, two channels), made by tools/beat_header.py.
 * The specials' other sounds are the title's, played by the title's mixer. This one the title does not know: the mixer's thread (cellAudio.c, blocks of 5.33 ms) adds it, as the weather's (tm_sky_sound.cpp), and never waits for anything.
 *   - as loud as the title's effects are just now (the player's slider, the fade of its pause menu), full within 70 ft, gone at 900, from the side the car is on.
 *   - the title's own sounds go down by up to 45 % under it, as far as the beat itself is near.
 *   - it runs on the game's time: in the pause it waits, after a long frame it catches up.
 * TM_BEAT_LOG=1 (testing).
 */
#include "tm_newcars_beat.h"
#include "tm_newcars_beat_pcm.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "tm_guest.h"
#include "tm_test_env.h"

extern "C" void cellAudio_beat(void (*mix)(float* stereo, float (*pairs)[512], unsigned frames));

namespace {
constexpr int VOICES = 3; constexpr float RATE = 48000, LOUD = 0.75f, DUCKS = 0.45f, NEAR_ = 70, FAR_ = 900;
constexpr unsigned LENGTH = sizeof BEAT_PCM / 4, STEP = 480, MOST = 256;
constexpr uint32_t SFX = 0x0192CA14u /* how loud the title's effects are */, EARS = 0x0192B000u /* 0x60 for each player; +20 where they are, +40 what is right of them, +64 is there one */, EAR_SIDE = 0x40;
short sample(unsigned frame, int c) { return (short)(BEAT_PCM[frame >> 1] >> ((frame & 1) * 32 + c * 16)); }
float number(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }

struct Voice { std::atomic<uint32_t> turn{ 0 }; std::atomic<float> age{ 0 }, left{ 0 }, right{ 0 }; uint32_t v = 0; float at[3] = {}, t = -1; } s_voice[VOICES];      /* turn: counts the starts; the rest of a start is written before it */
std::atomic<ULONGLONG> s_said{ 0 };

/* ---- the mixer's thread ---- */
struct Plays { uint32_t turn = 0; unsigned pos = LENGTH; float l = 0, r = 0; bool fresh = false; } s_plays[VOICES];
float s_duck = 1;
void mix(float* x, float (*pairs)[512], unsigned n)
{
    if (n > MOST) return; const bool alive = GetTickCount64() - s_said.load(std::memory_order_relaxed) < 400; float sum[2 * MOST] = {}, deep = 0; bool any = false;
    for (int i = 0; i < VOICES; i++) {
        Voice& v = s_voice[i]; Plays& p = s_plays[i]; const uint32_t turn = v.turn.load(std::memory_order_acquire); if (turn != p.turn) { p = Plays{}; p.turn = turn; p.pos = 0; p.fresh = true; } if (p.pos >= LENGTH) continue;
        const float ahead = (float)p.pos / RATE - v.age.load(std::memory_order_relaxed); const bool waits = !alive || ahead > 0.25f; if (ahead < -0.30f) p.pos = std::min(LENGTH, (unsigned)((float)p.pos - ahead * RATE));
        const float l1 = waits ? 0 : v.left.load(std::memory_order_relaxed), r1 = waits ? 0 : v.right.load(std::memory_order_relaxed); if (p.fresh) { p.l = l1; p.r = r1; p.fresh = false; }
        if (waits && p.l + p.r < 1e-4f) continue;      /* it stands still where it is */
        const float k = 1 - std::exp(-(float)n / RATE / 0.03f), l0 = p.l, r0 = p.r; p.l += (l1 - p.l) * k; p.r += (r1 - p.r) * k; const unsigned m = std::min(n, LENGTH - p.pos); any = true;
        for (unsigned j = 0; j < m; j++) { const float a = (float)j / (float)n, g = LOUD / 32768; sum[2 * j] += (float)sample(p.pos + j, 0) * g * (l0 + (p.l - l0) * a); sum[2 * j + 1] += (float)sample(p.pos + j, 1) * g * (r0 + (p.r - r0) * a); }
        deep = std::max(deep, (float)BEAT_LEVEL[std::min<unsigned>(p.pos / STEP, sizeof BEAT_LEVEL - 1)] / 255 * std::min(1.0f, std::max(p.l, p.r))); p.pos += n; }
    const float d0 = s_duck, want = 1 - DUCKS * deep; s_duck += (want - s_duck) * (1 - std::exp(-(float)n / RATE / 0.02f)); if (!any && s_duck > 0.9995f) { s_duck = 1; if (d0 >= 1) return; }
    for (unsigned j = 0; j < n; j++) { const float d = d0 + (s_duck - d0) * (float)j / (float)n; for (int c = 0; c < 2; c++) { float y = x[2 * j + c] * d + sum[2 * j + c]; if (const float a = std::fabs(y); a > 0.7f && any) y = std::copysign(0.7f + 0.28f * std::tanh((a - 0.7f) / 0.28f), y); x[2 * j + c] = y; }      /* rounded off at the top, never cut */
        if (pairs) for (int k = 0; k < 4; k++) for (int c = 0; c < 2; c++) pairs[k][2 * j + c] *= d; }
}

/* ---- the title's thread ---- */
void hears(Voice& o)      /* how loud and from where: the nearest of the players at this PC */
{
    float best = 0, pan = 0;
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t e = EARS + 0x60u * i; if (!vm_read8(e + 0x64u)) continue; const float r[3] = { o.at[0] - number(e + 0x20u), o.at[1] - number(e + 0x24u), o.at[2] - number(e + 0x28u) }, far_ = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (!(far_ < FAR_)) continue;
        const float g = std::pow(NEAR_ / std::max(NEAR_, far_), 1.15f) * std::min(1.0f, (FAR_ - far_) / 300); if (g <= best) continue; best = g;
        const float side = (r[0] * number(e + EAR_SIDE) + r[1] * number(e + EAR_SIDE + 4) + r[2] * number(e + EAR_SIDE + 8)) / std::max(far_, 1.0f); pan = std::isfinite(side) ? std::clamp(side, -1.0f, 1.0f) * std::min(1.0f, far_ / 60) * 0.7f : 0; }
    const float all = best * std::clamp(2 * number(SFX), 0.0f, 1.4f) /* the slider as it comes: .5 */; o.left.store(all * std::min(1.0f, 1 - pan), std::memory_order_relaxed); o.right.store(all * std::min(1.0f, 1 + pan), std::memory_order_relaxed);
}
}   // namespace

void tm_beat_start(uint32_t v, const float at[3])
{
    static bool once; if (!once) { once = true; cellAudio_beat(mix); }
    Voice* o = &s_voice[0]; for (auto& a : s_voice) if (a.v == v || a.t < 0) { o = &a; break; } else if (a.t > o->t) o = &a;
    o->v = v; memcpy(o->at, at, sizeof o->at); o->t = 0; o->age.store(0, std::memory_order_relaxed); hears(*o); s_said = GetTickCount64(); o->turn.fetch_add(1, std::memory_order_release);
    static const bool log = tm_test_env("TM_BEAT_LOG") != nullptr; if (log) { fprintf(stderr, "[beat] car %08X at %.0f %.0f %.0f: left %.2f, right %.2f, effects %.2f\n", v, at[0], at[1], at[2], o->left.load(), o->right.load(), number(SFX)); fflush(stderr); }
}
void tm_beat_frame(uint32_t v, const float at[3]) { for (auto& o : s_voice) if (o.t >= 0 && o.v == v) memcpy(o.at, at, sizeof o.at); }
void tm_beat_time(float d)
{
    bool any = false; for (auto& o : s_voice) if (o.t >= 0) { any = true; o.t += d; o.age.store(o.t, std::memory_order_relaxed); hears(o); if (o.t > (float)LENGTH / RATE + 0.5f) { o.t = -1; o.v = 0; } } if (any) s_said = GetTickCount64();
}

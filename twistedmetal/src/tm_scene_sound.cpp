// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The story's scenes (the flight before a match, a boss's scenes, the way out) wait for their sound: the script stands still until the voice and the noise of the scene have enough
 * in hand (1.06: 5BCB0 and 5BD48, both ask 61FEB0). The title asks only "enough yet?" and never whether the sound is still there. It has eight buffers for its streams; when all
 * are taken by the noises of the place, or when a piece could not be read on a busy PC, the voice's stream is stopped before it ever began. Then the answer stayed "not yet" for
 * good: the camera stood still, the player could only skip.
 *
 * Here the scene's two sounds are looked at while it waits. One that is gone is given back to the title as "not made yet", and its own next look makes it anew. And no scene waits
 * longer than WAITS: it goes on without what is missing. The time while the picture is still being faded in does not count, the title waits for that too.
 * The scene with the health truck or the Juggernaut has no end of its own: the script asks once a frame "is it there?" (5B3C4) and goes on after 200 times yes. That was 6.7 s at the
 * title's 30 frames a second and 1.2 s at 165: the picture was gone before the voice had said how it works. The answer is yes thirty times a second now, however many frames there are.
 * TM_SCENE_SOUND=0: as the title has it.
 * TM_SCENE_TEST=<file> (testing): 1 in it = the voice of the next scene is stopped once while the scene waits, 2 = it never gets ready. The file is emptied then.
 */
#include <cstdlib>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "tm_guest.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
struct Sound { uint32_t name, handle, ready; const char* what; };
constexpr Sound k_sound[2] = { { 0x0192AB5Cu, 0x0192ABDCu, 0x0192ABE0u, "noise" }, { 0x0192ABE8u, 0x0192AC68u, 0x0192AC6Cu, "voice" } };
constexpr uint32_t THERE = 0x009C3378u, STREAMS = 0x009C406Cu, STREAM = 0x009C3F88u, STOP = 0x009C45E4u;      /* (handle): is it alive; how many streams it plays; (handle, which); (handle, how) */
constexpr uint32_t LOCK = 0x009F084Cu, FIND = 0x009F0714u, UNLOCK = 0x009F07BCu, FADE = 0x0010D4D4u, FADER = 0x00F5A498u;
constexpr double WAITS = 3.0, GONE = 0.3, NEVER = 1.0;      /* seconds: the longest wait; a stream that was there and is not; one that never came */

tm_ppu_fn s_semi, s_pager, s_there;
struct Wait { ULONGLONG at; double all; double gone[2]; bool seen[2]; int again[2]; char test; } s_w;

bool missing(int i) { return vm_read8(k_sound[i].name) && !vm_read8(k_sound[i].ready); }
void drop(Frame& f, int i) { const uint32_t h = vm_read32(k_sound[i].handle); vm_write32(k_sound[i].handle, 0); if (h) f.call(STOP, h, 0); }

/* 0 = the title may go on by itself, 1 = it waits (the title's own answer). */
void wait(ppu_context* ctx, tm_ppu_fn title)
{
    const ULONGLONG now = GetTickCount64(); static const char* const test = getenv("TM_SCENE_TEST");
    if (!s_w.at || now - s_w.at > 1000u) {      /* another scene */
        s_w = Wait(); s_w.at = now;
        if (FILE* const f = test ? fopen(test, "rb") : nullptr) { const int c = fgetc(f); fclose(f); if (c == '1' || c == '2') { s_w.test = (char)c; if (FILE* const e = fopen(test, "wb")) fclose(e); fprintf(stderr, "[scene] test %c\n", c); fflush(stderr); } } }
    if (s_w.test != '2') { title(ctx); drain(ctx); } else ctx->gpr[3] = 1;
    const double step = now - s_w.at < 100u ? (double)(now - s_w.at) * 0.001 : 0.1; s_w.at = now;      /* a frame that took long is no waiting of the voice's */
    if (!(ctx->gpr[3] & 0xFFu)) {
        if (s_w.again[0] || s_w.again[1]) { fprintf(stderr, "[scene] its sound is there again after %.1f s, the scene goes on\n", s_w.all); fflush(stderr); }
        s_w.at = 0; return; }
    Frame f(ctx); const uint32_t fader = vm_read32(FADER);
    if (fader && (f.call(FADE, fader, 0) & 0xFFu)) return;      /* the picture is not there yet either */
    if (s_w.test == '1' && s_w.seen[1] && vm_read32(k_sound[1].handle)) { s_w.test = '0'; fprintf(stderr, "[scene] test: the voice is stopped\n"); f.call(STOP, vm_read32(k_sound[1].handle), 0); }
    s_w.all += step;
    for (int i = 0; i < 2; i++) {
        const uint32_t h = vm_read32(k_sound[i].handle); if (!missing(i) || !h) continue;
        if (f.call(THERE, h) && f.call(STREAMS, h)) { s_w.seen[i] = true; s_w.gone[i] = 0; continue; }
        if ((s_w.gone[i] += step) < (s_w.seen[i] ? GONE : NEVER) || s_w.again[i] >= 3) continue;
        fprintf(stderr, "[scene] the %s \"%s\" (0x%08X) %s: made anew\n", k_sound[i].what, (const char*)vm_base + k_sound[i].name, h, s_w.seen[i] ? "was stopped before it began" : "never got a stream"); fflush(stderr);
        drop(f, i); s_w.gone[i] = 0; s_w.seen[i] = false; s_w.again[i]++; }
    if (s_w.all < WAITS) return;
    for (int i = 0; i < 2; i++) if (missing(i)) {
        const uint32_t h = vm_read32(k_sound[i].handle), there = h ? f.call(THERE, h) : 0, n = there ? f.call(STREAMS, h) : 0, child = n ? f.call(STREAM, h, 0) : 0; int reads = -1, plays = -1;
        if (child) { f.call(LOCK); if (const uint32_t s = f.call(FIND, child)) { plays = vm_read8(s + 0x584u); if (const uint32_t part = vm_read32(s + 0x57Cu)) reads = (int)vm_read32(part + 0x1E68u); } f.call(UNLOCK); }
        fprintf(stderr, "[scene] the %s \"%s\" has not come in %.1f s (0x%08X %s, %u streams, at %d, reads %d): the scene goes on without it\n", k_sound[i].what, (const char*)vm_base + k_sound[i].name, s_w.all, h, there ? "alive" : "gone", n, plays, reads); fflush(stderr);
        drop(f, i); vm_write8(k_sound[i].ready, 1); }
    s_w.test = '0';      /* the title's next look finds both ready and starts the scene */
}
void there(ppu_context* ctx)
{
    static LARGE_INTEGER rate, at; static double have; constexpr double STEP = 1.0 / 30.0;
    s_there(ctx); drain(ctx); if (!(ctx->gpr[3] & 0xFFu)) { at.QuadPart = 0; return; }
    if (!rate.QuadPart) QueryPerformanceFrequency(&rate);
    LARGE_INTEGER now; QueryPerformanceCounter(&now); const double past = at.QuadPart ? (double)(now.QuadPart - at.QuadPart) / (double)rate.QuadPart : 1.0; at = now;
    if (past > 0.5) { have = 0; return; }      /* another scene, or the first look */
    have += past < 0.1 ? past : 0.1; if (have < STEP) ctx->gpr[3] = 0; else have = have - STEP < STEP ? have - STEP : STEP;
}
void semi(ppu_context* ctx) { wait(ctx, s_semi); }
void pager(ppu_context* ctx) { wait(ctx, s_pager); }
}

void tm_scene_sound_install(void)
{
    if (const char* e = getenv("TM_SCENE_SOUND"); e && e[0] == '0') return;
    if ((s_semi = ppu_lookup_function(0x0005BCB0u))) ppu_register_function(0x0005BCB0u, semi);
    if ((s_pager = ppu_lookup_function(0x0005BD48u))) ppu_register_function(0x0005BD48u, pager);
    if ((s_there = ppu_lookup_function(0x0005B3C4u))) ppu_register_function(0x0005B3C4u, there);
}

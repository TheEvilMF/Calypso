// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What a DualSense and a DualShock 4 are told: motors, triggers that push back, light bar, player lights, the light of the
 * microphone button. Only bytes in here, no device and no system (tests/test_pad_ps.c); pad_hid.c sends them on Windows,
 * cellPad.c's SDL side takes the common part. The layouts are the ones of the Linux driver (hid-playstation.c) and SDL.
 */
#ifndef PAD_PS_H
#define PAD_PS_H
#include "ps3emu/ps3types.h"

/* ---- what a trigger does ----
 * Its way has ten places, 0 = let go, 9 = all the way down. force and force2 from 1 to 8. */
enum { PAD_TRIG_FREE = 0,
       PAD_TRIG_PUSH,       /* pushes back from `from` on, with `force` there up to `force2` at the end (force2 0: the same all the way) */
       PAD_TRIG_BREAK,      /* a point that has to be broken: from `from` (2 to 7) to `to` (one more to 8) */
       PAD_TRIG_SHAKE };    /* shakes `hz` times a second from `from` on */
typedef struct { u8 how, from, to, force, force2, hz; } pad_trigger;

/* What a player should feel and see just now. light: 1 = r, g, b count. */
typedef struct { pad_trigger lt, rt; u8 light, r, g, b; } pad_feel;

/* Everything a pad was told, or should be: compared as a whole, so the same thing never goes out twice. */
typedef struct {
    u8 motors, lo, hi;                 /* motors 1: they have been used, 2: the same with the finer way newer DualSense have; lo: the large one */
    u8 triggers, lt[11], rt[11];       /* triggers 1: the blocks count */
    u8 light, r, g, b;
    u8 lamps;                          /* DualSense: player lights, 0 = never touched, else 1 + the player (0 = all dark) */
    u8 mic;                            /* DualSense: the light of the microphone button, 0 = never touched, 1 off, 2 on */
    u8 wake;                           /* DualSense: 1 = take the lights from the pad's own show (once, before the first colour) */
} pad_ps_state;

#ifdef __cplusplus
extern "C" {
#endif
void pad_ps_trigger(const pad_trigger* t, int percent, u8 out[11]);      /* percent: the player's strength, 0 = free */
/* The report for this state; its length. kind: PAD_KIND_DS4 or PAD_KIND_DS5; seq counts what went out over Bluetooth. */
u32  pad_ps_report(int kind, int bluetooth, const pad_ps_state* s, u8 seq, u8 out[78]);
void pad_ps_common(const pad_ps_state* s, u8 out[47]);                   /* the part both ways of a DualSense share */
int  pad_ps_fine_motors(u32 pid, const u8* firmware, u32 n);             /* from feature report 0x20: 1 = it knows the finer way */
u32  pad_ps_crc32(u8 first, const u8* p, u32 n);
/* 100 = green, 50 = yellow, 0 = red; in steps, so that a slow change does not send all the time. */
void pad_ps_health(double percent, u8 rgb[3]);
/* A report in words, for a log and the tests: read by its own code, not by the one that wrote it. 0 = not a good one. */
int  pad_ps_say(const u8* r, u32 n, char* out, u32 cap);
#ifdef __cplusplus
}
#endif
#endif

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PlayStation and Switch controllers on Windows, read directly (see pad_hid.h).
 *
 * XInput only knows Xbox-style pads. A DualShock 4, a DualSense or a Switch Pro Controller is a plain HID
 * device: it streams input reports (sticks, buttons, triggers at fixed byte offsets) and takes output reports
 * (rumble). One thread looks for new pads at the start and when Windows says that a device came or went; each pad found gets a thread
 * that waits on its reports. Nothing here runs on a game thread: pad_hid_get copies the last state.
 *
 * What a PlayStation pad is told (motors, triggers, lights) is put together in that thread too, from what the title wants just
 * now (pad_ps.h has the bytes). It goes out when it is something else than the last time, a few milliseconds apart at least, and
 * nobody waits for it: a report on its way does not hold up the ones that come in.
 */
#include "pad_hid.h"
#include "pad_sim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- reports -> XInput layout (no Windows calls: tests/test_pad_hid.c) ------------------------------------ */

static i16hid stick_u8(u8 v, int up_is_small)
{
    const int d = (int)v - 128, x = d * 32767 / (d < 0 ? 128 : 127);      /* 0, 128, 255 -> all the way, the middle, all the way */
    return (i16hid)(up_is_small ? -x : x);
}

/* The PlayStation button bytes: hat + face, then shoulders / create / options / stick clicks. */
static u16 ps_buttons(u8 b0, u8 b1)
{
    static const u16 hat[8] = { HIDPAD_UP, HIDPAD_UP | HIDPAD_RIGHT, HIDPAD_RIGHT, HIDPAD_RIGHT | HIDPAD_DOWN,
                                HIDPAD_DOWN, HIDPAD_DOWN | HIDPAD_LEFT, HIDPAD_LEFT, HIDPAD_LEFT | HIDPAD_UP };
    u16 b = (b0 & 15u) < 8u ? hat[b0 & 15u] : 0;
    if (b0 & 0x10) b |= HIDPAD_X;                 /* square */
    if (b0 & 0x20) b |= HIDPAD_A;                 /* cross */
    if (b0 & 0x40) b |= HIDPAD_B;                 /* circle */
    if (b0 & 0x80) b |= HIDPAD_Y;                 /* triangle */
    if (b1 & 0x01) b |= HIDPAD_LB;
    if (b1 & 0x02) b |= HIDPAD_RB;
    if (b1 & 0x10) b |= HIDPAD_BACK;              /* share / create */
    if (b1 & 0x20) b |= HIDPAD_START;             /* options */
    if (b1 & 0x40) b |= HIDPAD_LS;
    if (b1 & 0x80) b |= HIDPAD_RS;
    return b;
}

static void ps_sticks(const u8* p, pad_hid_state* s)
{
    s->lx = stick_u8(p[0], 0); s->ly = stick_u8(p[1], 1);
    s->rx = stick_u8(p[2], 0); s->ry = stick_u8(p[3], 1);
}

/* Switch sticks: 12 bits each, up = larger; calibration = centre and travel per axis. */
static i16hid nsw_axis(int v, int centre, int neg, int pos)
{
    const int d = v - centre;
    double x = d < 0 ? (double)d / (neg > 0 ? neg : 1400) : (double)d / (pos > 0 ? pos : 1400);
    if (x < -1.0) x = -1.0;
    if (x > 1.0) x = 1.0;
    return (i16hid)(x * 32767.0);
}

void pad_hid_nsw_default_cal(pad_nsw_cal* c)
{
    for (int a = 0; a < 4; a++) { c->centre[a] = 2048; c->neg[a] = 1400; c->pos[a] = 1400; }
}

static void unpack12(const u8* p, int* a, int* b)
{
    *a = p[0] | ((p[1] & 0x0F) << 8);
    *b = (p[1] >> 4) | (p[2] << 4);
}

/* The 18 factory calibration bytes at flash 0x603D: left = max, centre, min; right = centre, min, max. */
int pad_hid_nsw_parse_cal(const u8* d, pad_nsw_cal* c)
{
    pad_nsw_cal n;
    unpack12(d + 0,  &n.pos[0], &n.pos[1]);
    unpack12(d + 3,  &n.centre[0], &n.centre[1]);
    unpack12(d + 6,  &n.neg[0], &n.neg[1]);
    unpack12(d + 9,  &n.centre[2], &n.centre[3]);
    unpack12(d + 12, &n.neg[2], &n.neg[3]);
    unpack12(d + 15, &n.pos[2], &n.pos[3]);
    for (int a = 0; a < 4; a++)                    /* erased flash or nonsense: keep the defaults */
        if (n.centre[a] < 1024 || n.centre[a] > 3072 || n.neg[a] < 500 || n.neg[a] > 2047 || n.pos[a] < 500 || n.pos[a] > 2047)
            return 0;
    *c = n;
    return 1;
}

static int s16le(const u8* p) { return (short)(p[0] | (p[1] << 8)); }

/* The flick that makes the turbo dash: the front goes down with more than 5 radians a second, in two reports one after the other. A
 * hand that steers or shakes stays far below. The way back up is none, and half a second must lie between two. */
int pad_hid_flick(pad_flick* f, int nose, unsigned long long ms)
{
    const int fast = nose < -4700, hit = fast && f->was && ms - f->at > 500;
    f->was = fast; if (hit) f->at = ms;
    return hit;
}

int pad_hid_silent(pad_silence* q, const pad_hid_state* r, unsigned long long ms)
{
    if (r) {
        pad_hid_state s = *r; s.nose = 0; s.motion = s.flicks = 0;
        if (q->at && !memcmp(&s, &q->was, sizeof s) && q->same < 100) q->same++;      /* the same thing again: it sends without a reason */
        q->was = s; q->at = ms; q->told = 0; return 0;
    }
    if (q->same < 100 || q->told || ms - q->at < 500) return 0;
    q->told = 1; return 1;
}

int pad_hid_parse(int kind, const pad_nsw_cal* cal, const u8* r, u32 n, pad_hid_state* s)
{
    memset(s, 0, sizeof *s); s->battery = PAD_BATTERY_UNKNOWN;
    if (kind == PAD_KIND_DS4) {
        const u8* p;
        if (n >= 10 && r[0] == 0x01) p = r + 1;            /* USB, and the short Bluetooth report */
        else if (n >= 12 && r[0] == 0x11) p = r + 3;       /* full Bluetooth report */
        else return 0;
        ps_sticks(p, s);
        s->buttons = ps_buttons(p[4], p[5]);
        s->lt = p[7]; s->rt = p[8];
        s->touch = p[6] >> 1 & 1;
        if (p + 14 <= r + n) s->nose = s16le(p + 12);
        if (r[0] == 0x11 ? n >= 33 : n == 64) {            /* on the cable 0 to 10 while it charges, 11 full */
            const int l = p[29] & 15; s->cable = p[29] >> 4 & 1; s->battery = (u8)(l < 10 ? l * 10 + 5 : 100); }
        return 1;
    }
    if (kind == PAD_KIND_DS5) {
        if (n >= 10 && r[0] == 0x01 && n != 64) {          /* the short Bluetooth report has the DualShock 4 order; Windows hands it over as long as the longest one */
            ps_sticks(r + 1, s);
            s->buttons = ps_buttons(r[5], r[6]); s->touch = r[7] >> 1 & 1;
            s->lt = r[8]; s->rt = r[9];
            return 1;
        }
        const u8* p;
        if (n >= 12 && r[0] == 0x01) p = r + 1;
        else if (n >= 12 && r[0] == 0x31) p = r + 2;
        else return 0;
        ps_sticks(p, s);
        s->lt = p[4]; s->rt = p[5];
        s->buttons = ps_buttons(p[7], p[8]);
        s->touch = p[9] >> 1 & 1; s->mic = p[9] >> 2 & 1;
        if (p + 17 <= r + n) s->nose = s16le(p + 15);
        if (p + 53 <= r + n) {                             /* tenths; above: 0 runs on its battery, 1 charges, 2 is full, the rest are faults */
            const int l = p[52] & 15, how = p[52] >> 4;
            if (how < 3) { s->battery = (u8)(how == 2 || l >= 10 ? 100 : l * 10 + 5); s->cable = how != 0; } }
        return 1;
    }
    if (kind == PAD_KIND_NSW) {
        if (n >= 12 && (r[0] == 0x30 || r[0] == 0x21)) {   /* full report, also in front of command replies */
            const u8 R = r[3], M = r[4], L = r[5];
            u16 b = 0;
            /* by position, as on the other pads: Nintendo's B is the bottom button */
            if (R & 0x04) b |= HIDPAD_A;
            if (R & 0x08) b |= HIDPAD_B;
            if (R & 0x01) b |= HIDPAD_X;
            if (R & 0x02) b |= HIDPAD_Y;
            if (R & 0x40) b |= HIDPAD_RB;
            if (L & 0x40) b |= HIDPAD_LB;
            if (M & 0x01) b |= HIDPAD_BACK;
            if (M & 0x02) b |= HIDPAD_START;
            if (M & 0x04) b |= HIDPAD_RS;
            if (M & 0x08) b |= HIDPAD_LS;
            if (L & 0x01) b |= HIDPAD_DOWN;
            if (L & 0x02) b |= HIDPAD_UP;
            if (L & 0x04) b |= HIDPAD_RIGHT;
            if (L & 0x08) b |= HIDPAD_LEFT;
            s->buttons = b;
            s->lt = (L & 0x80) ? 255 : 0;                  /* ZL and ZR are switches */
            s->rt = (R & 0x80) ? 255 : 0;
            int lx, ly, rx, ry;
            unpack12(r + 6, &lx, &ly); unpack12(r + 9, &rx, &ry);
            s->lx = nsw_axis(lx, cal->centre[0], cal->neg[0], cal->pos[0]);
            s->ly = nsw_axis(ly, cal->centre[1], cal->neg[1], cal->pos[1]);
            s->rx = nsw_axis(rx, cal->centre[2], cal->neg[2], cal->pos[2]);
            s->ry = nsw_axis(ry, cal->centre[3], cal->neg[3], cal->pos[3]);
            /* three looks at the sensors in a full report, turning about the axis to the left: plus is down; 14.3 = one degree a second */
            if (r[0] == 0x30 && n >= 49) s->nose = -(s16le(r + 21) + s16le(r + 33) + s16le(r + 45)) / 3 * 8 / 7;
            return 1;
        }
        return 0;
    }
    return 0;
}


/* Four bytes per side: high-band frequency and strength, low-band frequency and strength. */
void pad_hid_nsw_rumble(double lo, double hi, u8 out[4])
{
    double a = lo > hi ? lo : hi;
    if (a < 0.0) a = 0.0;
    if (a > 0.8) a = 0.8;                                  /* above this the motors rattle */
    int e = 0;
    if (a > 0.23) e = (int)(log2(a * 8.7) * 32.0 + 0.5);
    else if (a > 0.12) e = (int)(log2(a * 17.0) * 16.0 + 0.5);
    else if (a > 0.01) e = (int)(a / 0.12 * 16.0) + 1;
    if (e < 0) e = 0;
    if (e > 100) e = 100;
    const u32 lamp = (u32)(e / 2) + 0x40u + ((e & 1) ? 0x8000u : 0u);
    out[0] = 0x00;
    out[1] = (u8)(0x01 + e * 2);
    out[2] = (u8)(0x40 + ((lamp >> 8) & 0x80u));
    out[3] = (u8)(lamp & 0xFFu);
}

int pad_hid_kind_of(u32 vid, u32 pid)
{
    if (vid == 0x054C && (pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0)) return PAD_KIND_DS4;
    if (vid == 0x054C && (pid == 0x0CE6 || pid == 0x0DF2)) return PAD_KIND_DS5;
    if (vid == 0x057E && pid == 0x2009) return PAD_KIND_NSW;
    return 0;
}

/* The order most of them have (SDL's own guess for a pad it does not know, and the one of Simon SAR's port): left, bottom, right, top, L1 R1 L2 R2,
 * back, start, the sticks; the right stick on Z and Rz, or on Rx and Ry where these are missing; else Rx and Ry are the triggers. */
void pad_hid_guess(const pad_hid_raw* r, pad_hid_state* s)
{
    static const u16 is[12] = { HIDPAD_X, HIDPAD_A, HIDPAD_B, HIDPAD_Y, HIDPAD_LB, HIDPAD_RB, 0, 0, HIDPAD_BACK, HIDPAD_START, HIDPAD_LS, HIDPAD_RS };
    static const u16 way[8] = { HIDPAD_UP, HIDPAD_UP | HIDPAD_RIGHT, HIDPAD_RIGHT, HIDPAD_RIGHT | HIDPAD_DOWN, HIDPAD_DOWN, HIDPAD_DOWN | HIDPAD_LEFT, HIDPAD_LEFT, HIDPAD_LEFT | HIDPAD_UP };
    memset(s, 0, sizeof *s);
    for (int i = 0; i < 12; i++) if (r->b[i]) s->buttons |= is[i];
    if (r->cross >= 0 && r->cross < 8) s->buttons |= way[r->cross];
    if (r->b[6]) s->lt = 255; if (r->b[7]) s->rt = 255;
    i16hid v[6]; for (int i = 0; i < 6; i++) { float a = (r->have >> i & 1u) ? r->axis[i] : 0.0f; if (a > 1.0f) a = 1.0f; if (a < -1.0f) a = -1.0f; v[i] = (i16hid)(a * 32767.0f); }
    const int z = (r->have & 0x24u) == 0x24u, x = z ? 2 : 3, y = z ? 5 : 4;
    s->lx = v[0]; s->ly = (i16hid)-v[1]; s->rx = v[x]; s->ry = (i16hid)-v[y];
    if (z && (r->have & 0x18u) == 0x18u) for (int i = 3; i < 5; i++) { const u8 t = (u8)((v[i] + 32768) / 257); if (i == 3 && t > s->lt) s->lt = t; if (i == 4 && t > s->rt) s->rt = t; }
}
void (*pad_hid_unknown_hook)(const char* name, int reads);

/* ---- Windows ------------------------------------------------------------------------------------------------ */
#if defined(_MSC_VER)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")
#include <cfgmgr32.h>      /* types only: CM_Register_Notification is asked for at run time */

typedef struct {
    volatile LONG used;                /* a thread serves this slot */
    volatile LONG connected;           /* a report has arrived */
    int kind, bluetooth;
    u32 in_len, out_len;
    HANDLE dev, wake;
    wchar_t path[512];
    SRWLOCK lock;
    pad_hid_state st;
    volatile LONG rumble, sent;        /* lo << 16 | hi: wanted, and what the pad has */
    pad_nsw_cal cal;
    u8 counter, motion, flicks; pad_flick flick;
    PHIDP_PREPARSED_DATA pp;           /* a KIND_GUESS: how to read its reports, its axes' ends, which of them have been near their middle */
    LONG lo[6], hi[6]; u32 have, live; int cross_lo, cross_n;
    char name[256];
    /* a PlayStation pad: what the title wants of it, under the lock, and what it was told */
    pad_feel feel; ULONGLONG feel_at; volatile LONG player, mic_light; volatile LONG mic_presses;
    pad_ps_state told; u8 seq, fine, lights_mine, writing, fails; ULONGLONG write_at, retry_at; OVERLAPPED wo; u8 wbuf[1024];
    volatile LONG calm;                /* the end was asked for, and it has had its last report */
    u8 mac[6]; u32 pid, clock; int sim; ULONGLONG since;
} hid_slot;
enum { KIND_GUESS = 5 };               /* not in PAD_KIND_*: the others see an Xbox pad */
static hid_slot s_slot[PAD_HID_SLOTS];
static volatile LONG s_quiet, s_triggers, s_lights;      /* the end; the player's settings */

/* ---- the pad that is not there (pad_sim.h) ---- */
static FILE* s_sim_log;
static int sim_read(hid_slot* h, u8* buf, DWORD ms)
{
    static pad_sim_state s; static int there = 1; static ULONGLONG at; static const char* path; const ULONGLONG now = GetTickCount64();
    WaitForSingleObject(h->wake, ms < 4 ? ms : 4);
    if (!at || now - at >= 15) {
        if (!at) { path = getenv("PAD_SIM_FILE"); pad_sim_read_line("0", &s); } at = now;
        FILE* f = path ? fopen(path, "rb") : NULL; if (f) { char b[128]; b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); if (b[0]) there = pad_sim_read_line(b, &s); } }
    return there ? (int)pad_sim_report(h->kind, h->bluetooth, &s, (u32)(now - h->since), buf) : -1;
}
static void sim_write(hid_slot* h, const u8* r, u32 n)
{
    char say[400]; pad_ps_say(r, n, say, sizeof say); if (!s_sim_log) return;
    fprintf(s_sim_log, "%llu", GetTickCount64() - h->since); for (u32 i = 0; i < n; i++) fprintf(s_sim_log, i ? "%02X" : " %02X", r[i]);
    fprintf(s_sim_log, " %s\n", say); fflush(s_sim_log);
}

static int hid_write(hid_slot* h, const u8* data, u32 n)
{
    u8 buf[1024];
    u32 len = h->out_len > n ? h->out_len : n;              /* Windows wants the device's full report length */
    if (len > sizeof buf) return 0;
    memset(buf, 0, len); memcpy(buf, data, n);
    OVERLAPPED ov = {0};
    ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    DWORD done = 0;
    BOOL ok = WriteFile(h->dev, buf, len, NULL, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, 200) != WAIT_OBJECT_0) CancelIoEx(h->dev, &ov);
        ok = GetOverlappedResult(h->dev, &ov, &done, TRUE);
    }
    CloseHandle(ov.hEvent);
    return ok != 0;
}

/* One input report, waiting up to `ms`; its length, 0 = none in time, -1 = the pad is gone. */
static int hid_read(hid_slot* h, u8* buf, u32 cap, DWORD ms)
{
    if (h->sim) return sim_read(h, buf, ms);
    OVERLAPPED ov = {0};
    ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    DWORD got = 0; int r;
    BOOL ok = ReadFile(h->dev, buf, h->in_len < cap ? h->in_len : cap, NULL, &ov);
    if (!ok && GetLastError() != ERROR_IO_PENDING) r = -1;
    else {
        HANDLE w[2] = { ov.hEvent, h->wake };
        const DWORD wr = ok ? WAIT_OBJECT_0 : WaitForMultipleObjects(2, w, FALSE, ms);
        if (wr != WAIT_OBJECT_0) CancelIoEx(h->dev, &ov);
        if (GetOverlappedResult(h->dev, &ov, &got, TRUE)) r = (int)got;
        else r = GetLastError() == ERROR_OPERATION_ABORTED ? 0 : -1;
    }
    CloseHandle(ov.hEvent);
    return r;
}

static int nsw_command(hid_slot* h, u8 cmd, const u8* arg, u32 n, u8* reply, u32 reply_n)
{
    u8 o[64] = {0}, in[512];
    static const u8 rest[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
    for (int attempt = 0; attempt < 3; attempt++) {
        o[0] = 0x01; o[1] = h->counter++ & 15u; memcpy(o + 2, rest, 8); o[10] = cmd;
        if (n) memcpy(o + 11, arg, n);
        if (!hid_write(h, o, 11 + n)) return 0;
        for (int k = 0; k < 40; k++) {
            const int g = hid_read(h, in, sizeof in, 100);
            if (g < 0) return 0;
            if (g >= 20 && in[0] == 0x21 && in[14] == cmd) {
                if (reply && (u32)g >= 20u + reply_n) memcpy(reply, in + 20, reply_n);
                return (in[13] & 0x80) != 0;
            }
        }
    }
    return 0;
}

static void nsw_start(hid_slot* h)
{
    pad_hid_nsw_default_cal(&h->cal);
    if (!h->bluetooth) {                                   /* over USB it stays silent until greeted */
        static const u8 hello[4] = { 0x02, 0x03, 0x02, 0x04 };
        u8 in[512];
        for (int i = 0; i < 4; i++) {
            u8 o[2] = { 0x80, hello[i] };
            hid_write(h, o, 2);
            if (i < 3) hid_read(h, in, sizeof in, 100);
        }
    }
    u8 spi[5] = { 0x3D, 0x60, 0x00, 0x00, 18 }, d[18];
    if (nsw_command(h, 0x10, spi, 5, d, 18)) pad_hid_nsw_parse_cal(d, &h->cal);
    u8 a = 0x01; nsw_command(h, 0x48, &a, 1, NULL, 0);     /* rumble on */
    nsw_command(h, 0x40, &a, 1, NULL, 0);                  /* motion sensors on */
    a = (u8)((1u << ((u32)(h - s_slot) + 1u)) - 1u); nsw_command(h, 0x30, &a, 1, NULL, 0);   /* player lights */
    a = 0x30; nsw_command(h, 0x03, &a, 1, NULL, 0);        /* full reports, 60 a second */
}

static void nsw_send_rumble(hid_slot* h, u32 v)
{
    u8 o[10] = { 0x10, (u8)(h->counter++ & 15u) };
    pad_hid_nsw_rumble((v >> 16) / 65535.0, (v & 0xFFFFu) / 65535.0, o + 2);
    memcpy(o + 6, o + 2, 4);
    hid_write(h, o, 10);
}

/* ---- a PlayStation pad: what it should be told now ---- */
enum { FEEL_LASTS = 500, LIGHT_SHOW = 4000 };
static void ps_wanted(hid_slot* h, ULONGLONG now, pad_ps_state* s)
{
    static const u8 own[5][3] = { { 0, 0, 64 }, { 0, 32, 255 }, { 255, 0, 0 }, { 0, 255, 0 }, { 255, 0, 160 } };      /* the console's order: blue, red, green, pink */
    static const pad_trigger loose; pad_feel f; const int over = s_quiet != 0; const u32 motors = over ? 0 : (u32)h->rumble; const int player = over ? 0 : (int)h->player;
    AcquireSRWLockShared(&h->lock); f = h->feel; const int fresh = !over && h->feel_at && now - h->feel_at < FEEL_LASTS; ReleaseSRWLockShared(&h->lock);
    *s = h->told; s->wake = 0;
    if (motors || s->motors) { s->motors = h->fine ? 2 : 1; s->lo = (u8)(motors >> 24); s->hi = (u8)(motors >> 8); }
    if (h->kind == PAD_KIND_DS5) {
        const int percent = (int)s_triggers; if (percent > 0) s->triggers = 1;      /* also the first time: what another program left there goes */
        if (s->triggers) { pad_ps_trigger(fresh ? &f.lt : &loose, percent, s->lt); pad_ps_trigger(fresh ? &f.rt : &loose, percent, s->rt); }
        if (h->mic_light) s->mic = (u8)(over ? 1 : h->mic_light); }
    if (s_lights || s->light) {                /* switched off, or the end: the blue it had before anybody asked */
        const u8* c = own[s_lights && player >= 0 && player <= 4 ? player : 0]; const int mine = s_lights && fresh && f.light;
        if (h->kind == PAD_KIND_DS5 && !h->lights_mine) {      /* over Bluetooth it shows its own blue first and listens to nobody until that is over (SDL's rule: 3.4 s on its own clock) */
            if (h->bluetooth && h->clock < 10200000u && now - h->since < LIGHT_SHOW) return;
            s->wake = 1; return; }
        s->light = 1; s->r = mine ? f.r : c[0]; s->g = mine ? f.g : c[1]; s->b = mine ? f.b : c[2];
        if (h->kind == PAD_KIND_DS5) s->lamps = (u8)(1 + (s_lights && player >= 0 && player <= 4 ? player : 0)); }
}
static void ps_failed(hid_slot* h, ULONGLONG now, DWORD error)      /* nobody knows what it has now: all of it again, in a moment; one that never takes any is left in peace */
{
    static int said; if (said++ < 4) { printf("[cellPad] the controller did not take a report (error %lu)\n", error); fflush(stdout); }
    memset(&h->told, 0, sizeof h->told); h->told.motors = 1; h->told.lo = 1; if (h->fails < 255) h->fails++; h->retry_at = now + (h->fails < 5 ? 1000 : 30000);
}
/* Sends what is new. The write goes on by itself; the next report waits until this one is out. */
static void ps_tell(hid_slot* h, ULONGLONG now)
{
    if (h->writing) {
        DWORD done; const BOOL ok = GetOverlappedResult(h->dev, &h->wo, &done, FALSE);
        if (!ok && GetLastError() == ERROR_IO_INCOMPLETE) { if (now - h->write_at > 1000) CancelIoEx(h->dev, &h->wo); return; }
        h->writing = 0; if (ok) h->fails = 0; else ps_failed(h, now, GetLastError()); }
    if (now < h->retry_at) return;
    pad_ps_state s; ps_wanted(h, now, &s); const int motors = s.motors != h->told.motors || s.lo != h->told.lo || s.hi != h->told.hi;
    if (!memcmp(&s, &h->told, sizeof s)) { if (s_quiet) InterlockedExchange(&h->calm, 1); return; }
    if (now - h->write_at < (motors || s_quiet ? 8u : h->bluetooth ? 30u : 15u)) return;      /* motors first: the rest can wait for the next turn */
    u8 o[78]; const u32 n = pad_ps_report(h->kind, h->bluetooth, &s, h->seq, o); h->seq = (h->seq + 1) & 15; h->write_at = now;
    if (s.wake) { h->lights_mine = 1; s.wake = 0; }
    h->told = s;
    if (h->sim) { sim_write(h, o, n); return; }
    const u32 len = h->out_len > n ? h->out_len : n; if (len > sizeof h->wbuf) { h->retry_at = ~0ull; return; }      /* Windows wants the device's full report length */
    memset(h->wbuf, 0, len); memcpy(h->wbuf, o, n); const HANDLE e = h->wo.hEvent; memset(&h->wo, 0, sizeof h->wo); h->wo.hEvent = e; ResetEvent(e);
    h->writing = 1; if (!WriteFile(h->dev, h->wbuf, len, NULL, &h->wo) && GetLastError() != ERROR_IO_PENDING) { h->writing = 0; ps_failed(h, now, GetLastError()); }
}
/* Reading the calibration switches a pad to its full reports over Bluetooth: motion, battery, touch pad. Some only answer the second time. */
static int ps_full_reports(hid_slot* h, int tries)
{
    for (int i = 0; i < tries; i++) {
        u8 f[64] = { (u8)(h->kind == PAD_KIND_DS4 ? 0x02 : 0x05) }; if (HidD_GetFeature(h->dev, f, h->kind == PAD_KIND_DS4 ? 37 : 41)) return 1; Sleep(20); }
    return 0;
}
static void ps_start(hid_slot* h)
{
    h->fine = (u8)pad_ps_fine_motors(h->pid, NULL, 0); if (h->sim) { h->fine = h->kind == PAD_KIND_DS5; return; }
    if (h->bluetooth) {
        if (!ps_full_reports(h, 3)) { printf("[cellPad] the controller did not give its full reports yet\n"); fflush(stdout); }
        wchar_t w[64] = L""; int k = 0;                    /* its address: twelve digits, whatever stands between them */
        if (HidD_GetSerialNumberString(h->dev, w, sizeof w)) for (const wchar_t* c = w; *c && k < 12; c++) {
            const int d = *c >= L'0' && *c <= L'9' ? *c - L'0' : (*c | 32) >= L'a' && (*c | 32) <= L'f' ? (*c | 32) - L'a' + 10 : -1; if (d >= 0) { h->mac[k / 2] = (u8)(h->mac[k / 2] << 4 | d); k++; } }
        if (k != 12) memset(h->mac, 0, 6);
    } else {
        u8 f[64] = { (u8)(h->kind == PAD_KIND_DS4 ? 0x12 : 0x09) };
        if (HidD_GetFeature(h->dev, f, h->kind == PAD_KIND_DS4 ? 16 : 20)) for (int i = 0; i < 6; i++) h->mac[i] = f[6 - i]; }
    if (h->kind == PAD_KIND_DS5) { u8 f[64] = { 0x20 }; if (HidD_GetFeature(h->dev, f, 64)) h->fine = (u8)pad_ps_fine_motors(h->pid, f, 64); }
}

/* One report of an unknown controller. 0 = it holds nothing of ours. */
static int guess_parse(hid_slot* h, u8* r, u32 n, pad_hid_state* s)
{
    pad_hid_raw w; memset(&w, 0, sizeof w); w.cross = -1;
    USAGE u[128]; ULONG k = 128; const NTSTATUS st = HidP_GetUsages(HidP_Input, 0x09, 0, u, &k, h->pp, (PCHAR)r, n);
    if (st == HIDP_STATUS_INCOMPATIBLE_REPORT_ID) return 0;
    if (st == HIDP_STATUS_SUCCESS) for (ULONG i = 0; i < k; i++) if (u[i] >= 1 && u[i] <= 16) w.b[u[i] - 1] = 1;
    for (int i = 0; i < 6; i++) {
        ULONG v; if (!(h->have >> i & 1u) || HidP_GetUsageValue(HidP_Input, 0x01, 0, (USAGE)(0x30 + i), &v, h->pp, (PCHAR)r, n) != HIDP_STATUS_SUCCESS) continue;
        LONG x = (LONG)v; if (h->lo[i] < 0 && HidP_GetScaledUsageValue(HidP_Input, 0x01, 0, (USAGE)(0x30 + i), &x, h->pp, (PCHAR)r, n) != HIDP_STATUS_SUCCESS) continue;
        const float a = (float)((double)((long long)x - h->lo[i]) / ((double)h->hi[i] - h->lo[i]) * 2.0 - 1.0);
        const int trigger = (i == 3 || i == 4) && (h->have & 0x3Cu) == 0x3Cu;      /* rests at its end */
        if (trigger || (a > -0.3f && a < 0.3f)) h->live |= 1u << i;
        if (h->live >> i & 1u) { w.have |= 1u << i; w.axis[i] = a > -0.02f && a < 0.02f ? 0.0f : a; } }      /* a lever that stands at its end from the start is no stick */
    if ((h->have & 0x24u) == 0x24u) w.have |= 0x24u;      /* which axes are the right stick stays, also before they count */
    if (h->cross_n) { ULONG v; if (HidP_GetUsageValue(HidP_Input, 0x01, 0, 0x39, &v, h->pp, (PCHAR)r, n) == HIDP_STATUS_SUCCESS) { const int c = (int)v - h->cross_lo; if (c >= 0 && c < h->cross_n) w.cross = c * 8 / h->cross_n; } }
    pad_hid_guess(&w, s);
    return 1;
}
static int guess_open(hid_slot* h, HANDLE d)      /* what it has */
{
    HIDP_CAPS caps; HIDP_VALUE_CAPS vc[64]; HIDP_BUTTON_CAPS bc[32]; USHORT nv = 64, nb = 32; int buttons = 0;
    h->pp = NULL; h->have = h->live = 0; h->cross_n = 0; if (!HidD_GetPreparsedData(d, &h->pp)) return 0;
    if (HidP_GetCaps(h->pp, &caps) == HIDP_STATUS_SUCCESS && caps.NumberInputValueCaps <= 64 && caps.NumberInputButtonCaps <= 32) {
        if (caps.NumberInputButtonCaps && HidP_GetButtonCaps(HidP_Input, bc, &nb, h->pp) == HIDP_STATUS_SUCCESS)
            for (int i = 0; i < nb; i++) if (bc[i].UsagePage == 9) buttons += bc[i].IsRange ? bc[i].Range.UsageMax - bc[i].Range.UsageMin + 1 : 1;
        if (caps.NumberInputValueCaps && HidP_GetValueCaps(HidP_Input, vc, &nv, h->pp) == HIDP_STATUS_SUCCESS)
            for (int i = 0; i < nv; i++) if (vc[i].UsagePage == 1) for (int g = vc[i].IsRange ? vc[i].Range.UsageMin : vc[i].NotRange.Usage, to = vc[i].IsRange ? vc[i].Range.UsageMax : g; g <= to; g++) {
                if (g >= 0x30 && g <= 0x35) { const int a = g - 0x30; h->lo[a] = vc[i].LogicalMin; h->hi[a] = vc[i].LogicalMax;
                    if (h->hi[a] <= h->lo[a]) { h->lo[a] = 0; h->hi[a] = vc[i].BitSize >= 31 ? 0x7FFFFFFF : (LONG)((1u << vc[i].BitSize) - 1u); }      /* 0 to 65535 is written as 0 to -1 */
                    h->have |= 1u << a; }
                if (g == 0x39) { h->cross_lo = vc[i].LogicalMin; h->cross_n = vc[i].LogicalMax - vc[i].LogicalMin + 1; if (h->cross_n != 8 && h->cross_n != 4) h->cross_n = 0; } } }
    if (buttons >= 6 && (h->have & 3u) == 3u) return 1;
    HidD_FreePreparsedData(h->pp); h->pp = NULL; return 0;
}

static HANDLE s_look;      /* a device came or went, or a pad's thread ended: look again */
static DWORD WINAPI hid_pad_thread(LPVOID p)
{
    hid_slot* h = (hid_slot*)p;
    static const char* const names[] = { "", "Xbox", "DualShock 4", "DualSense", "Switch Pro Controller", "a controller the game does not know" };
    u8 buf[1024]; const int ps = h->kind == PAD_KIND_DS4 || h->kind == PAD_KIND_DS5; h->since = GetTickCount64();
    if (h->kind == PAD_KIND_NSW) nsw_start(h); else if (ps) ps_start(h);
    printf("[cellPad] %s connected (%s%s), read directly\n", h->pid == 0x0DF2 ? "DualSense Edge" : names[h->kind], h->kind == KIND_GUESS ? "its buttons guessed, from the first press on" : h->bluetooth ? "Bluetooth" : "USB",
           h->sim ? ", a simulated one" : h->fine ? ", the finer motors" : "");
    fflush(stdout);
    ULONGLONG sent_at = 0, short_at = 0; int silent = 0, asked = 0; pad_silence q; memset(&q, 0, sizeof q);
    for (;;) {
        const int n = hid_read(h, buf, sizeof buf, 100);
        if (n < 0) break;
        if (ps && !n && pad_hid_silent(&q, NULL, GetTickCount64())) {      /* out of reach: it holds nothing, the gas neither */
            AcquireSRWLockExclusive(&h->lock); pad_hid_state s = h->st; memset(&h->st, 0, sizeof h->st); h->st.motion = s.motion; h->st.flicks = s.flicks; h->st.battery = s.battery; h->st.cable = s.cable; ReleaseSRWLockExclusive(&h->lock); }
        if (ps && n > 0 && h->bluetooth && buf[0] == 0x01 && asked < 2) {      /* still, or again, the short ones: ask again */
            const ULONGLONG t = GetTickCount64(); if (!short_at) short_at = t; if (t - short_at > 2000) { short_at = t; asked++; ps_full_reports(h, 1); } }
        if (n > 0) {
            pad_hid_state s; silent = 0;
            if (h->kind == KIND_GUESS) {
                if (!guess_parse(h, buf, (u32)n, &s) || (!h->connected && !s.buttons && s.lt < 200 && s.rt < 200)) continue;
                AcquireSRWLockExclusive(&h->lock); h->st = s; ReleaseSRWLockExclusive(&h->lock);
                if (!InterlockedExchange(&h->connected, 1) && pad_hid_unknown_hook) pad_hid_unknown_hook(h->name, 1);
            } else if (pad_hid_parse(h->kind, &h->cal, buf, (u32)n, &s)) {
                if (s.nose) h->motion = 1;                 /* copies of these pads have none: always 0 */
                if (pad_hid_flick(&h->flick, s.nose, GetTickCount64())) h->flicks++;
                s.motion = h->motion; s.flicks = h->flicks;
                if (ps) { pad_hid_silent(&q, &s, GetTickCount64()); if (s.mic && !h->st.mic) InterlockedIncrement(&h->mic_presses); }
                if (h->kind == PAD_KIND_DS5 && n >= 33 && buf[0] == 0x31) { const u8* t = buf + 2 + 27; h->clock = t[0] | (u32)t[1] << 8 | (u32)t[2] << 16 | (u32)t[3] << 24; }
                AcquireSRWLockExclusive(&h->lock); h->st = s; ReleaseSRWLockExclusive(&h->lock);
                InterlockedExchange(&h->connected, 1);
            } else if (h->kind == PAD_KIND_NSW && buf[0] == 0x3F) {   /* fell back to short reports */
                u8 a = 0x30; nsw_command(h, 0x03, &a, 1, NULL, 0);
            }
        } else if (h->kind == PAD_KIND_NSW && ++silent > 30) break;   /* it streams all the time while it is there */
        const u32 want = (u32)InterlockedCompareExchange(&h->rumble, 0, 0);
        const ULONGLONG now = GetTickCount64();
        if (h->kind == KIND_GUESS) continue;                          /* no two of them shake the same way */
        if (ps) { ps_tell(h, now); continue; }
        /* a Switch pad's motors run out by themselves: renewed while they should turn */
        if (want != (u32)h->sent || (want && now - sent_at > 40)) {
            if (now - sent_at >= 8) { nsw_send_rumble(h, want); h->sent = (LONG)want; sent_at = now; }
        }
        if (s_quiet && !h->sent) InterlockedExchange(&h->calm, 1);
    }
    InterlockedExchange(&h->connected, 0);
    printf("[cellPad] %s gone\n", names[h->kind]); fflush(stdout);
    if (h->writing) { DWORD done; CancelIoEx(h->dev, &h->wo); GetOverlappedResult(h->dev, &h->wo, &done, TRUE); h->writing = 0; }
    if (h->wo.hEvent) { CloseHandle(h->wo.hEvent); h->wo.hEvent = NULL; }
    if (!h->sim) CloseHandle(h->dev); CloseHandle(h->wake);
    if (h->pp) { HidD_FreePreparsedData(h->pp); h->pp = NULL; }
    h->rumble = h->sent = 0; h->path[0] = 0;
    InterlockedExchange(&h->used, 0); if (s_look) SetEvent(s_look);
    return 0;
}

/* A slot as it is before its pad has said anything. The counts of presses go on: a page may be waiting for the next one. */
static void hid_fresh(hid_slot* h, int kind, HANDLE d, u32 pid)
{
    h->kind = kind; h->dev = d; h->pid = pid; h->wake = CreateEventW(NULL, FALSE, FALSE, NULL); h->wo.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    h->connected = 0; h->rumble = h->sent = 0; h->counter = h->motion = h->flicks = 0; memset(&h->flick, 0, sizeof h->flick);
    memset(&h->st, 0, sizeof h->st); h->st.battery = PAD_BATTERY_UNKNOWN; pad_hid_nsw_default_cal(&h->cal);
    memset(&h->feel, 0, sizeof h->feel); h->feel_at = 0; h->player = 0; h->calm = 0; memset(&h->told, 0, sizeof h->told);
    h->seq = h->fine = h->lights_mine = h->writing = h->fails = 0; h->write_at = h->retry_at = 0; memset(h->mac, 0, 6); h->clock = 0; h->sim = 0;
}
static int hid_run(hid_slot* h)
{
    HANDLE t = CreateThread(NULL, 0, hid_pad_thread, h, 0, NULL);
    if (t) { SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(t); return 1; }
    CloseHandle(h->wake); CloseHandle(h->wo.hEvent); h->wo.hEvent = NULL; if (h->pp) { HidD_FreePreparsedData(h->pp); h->pp = NULL; } InterlockedExchange(&h->used, 0);
    return 0;
}
static void sim_look(void)      /* PAD_SIM: put in at the start, and again when its file no longer says it is gone */
{
    const char* e = getenv("PAD_SIM"); if (!e || strncmp(e, "ds", 2) || (e[2] != '4' && e[2] != '5')) return;
    for (int i = 0; i < PAD_HID_SLOTS; i++) if (s_slot[i].used && s_slot[i].sim) return;
    const char* path = getenv("PAD_SIM_FILE"); FILE* f = path ? fopen(path, "rb") : NULL; if (f) { char b[8] = ""; (void)fread(b, 1, 4, f); fclose(f); if (!strcmp(b, "gone")) return; }
    if (!s_sim_log && getenv("PAD_SIM_LOG")) s_sim_log = fopen(getenv("PAD_SIM_LOG"), "w");
    for (int i = 0; i < PAD_HID_SLOTS; i++) {
        hid_slot* h = &s_slot[i]; if (InterlockedCompareExchange(&h->used, 1, 0) != 0) continue;
        h->pp = NULL; h->name[0] = 0; h->path[0] = 0; hid_fresh(h, e[2] == '5' ? PAD_KIND_DS5 : PAD_KIND_DS4, NULL, e[2] == '5' ? 0x0CE6 : 0x09CC); h->bluetooth = strstr(e, "bt") != NULL; h->sim = 1; hid_run(h); return; }
}

static int hid_guesses(void) { static int on = -1; if (on < 0) { const char* e = getenv("PAD_GUESS"); on = e && e[0] == '1'; } return on; }      /* off until such a pad has been tried */
/* unknown: its name, for one that is not in pad_hid_kind_of; NULL = only those that are. 0 = nothing reads it. */
static int s_kept;      /* the last look found a pad that another program keeps to itself */
static int hid_try_open(const wchar_t* path, const char* unknown)
{
    for (int i = 0; i < PAD_HID_SLOTS; i++) if (s_slot[i].used && !_wcsicmp(s_slot[i].path, path)) return 1;
    /* asked without access first: opening every keyboard and mouse for reading is neither needed nor allowed */
    HANDLE q = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (q == INVALID_HANDLE_VALUE) return 0;
    HIDD_ATTRIBUTES at; at.Size = sizeof at;
    int kind = HidD_GetAttributes(q, &at) ? pad_hid_kind_of(at.VendorID, at.ProductID) : 0; const u32 pid = kind ? at.ProductID : 0;
    CloseHandle(q);
    if (!kind && unknown) kind = KIND_GUESS;
    if (!kind) return 0;
    HANDLE d = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED, NULL);
    if (d == INVALID_HANDLE_VALUE && kind == KIND_GUESS)   /* some take nothing */
        d = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (d == INVALID_HANDLE_VALUE) {                       /* another program keeps it to itself (DS4Windows): its own copy of it plays */
        if (kind != KIND_GUESS) s_kept = 1;
        static u32 told[8]; static int n; u32 x = 2166136261u; for (const wchar_t* c = path; *c; c++) x = (x ^ (u32)*c) * 16777619u;
        int new_one = kind != KIND_GUESS && n < 8; for (int i = 0; i < n; i++) if (told[i] == x) new_one = 0;
        if (new_one) { told[n++] = x; printf("[cellPad] maker 054C or 057E number %04X is there, but another program keeps it to itself (error %lu)\n", pid, GetLastError()); fflush(stdout); }
        return 0; }
    PHIDP_PREPARSED_DATA pp = NULL; HIDP_CAPS caps = {0};
    if (!HidD_GetPreparsedData(d, &pp) || HidP_GetCaps(pp, &caps) != HIDP_STATUS_SUCCESS ||
        caps.UsagePage != 1 || (caps.Usage != 4 && caps.Usage != 5) || !caps.InputReportByteLength) {
        if (pp) HidD_FreePreparsedData(pp);
        CloseHandle(d); return 0;
    }
    HidD_FreePreparsedData(pp);
    for (int i = 0; i < PAD_HID_SLOTS; i++) {
        hid_slot* h = &s_slot[i];
        if (InterlockedCompareExchange(&h->used, 1, 0) != 0) continue;
        h->pp = NULL; h->name[0] = 0;
        if (kind == KIND_GUESS) { strncpy_s(h->name, sizeof h->name, unknown, _TRUNCATE); if (!guess_open(h, d)) { InterlockedExchange(&h->used, 0); CloseHandle(d); return 0; } }
        hid_fresh(h, kind, d, pid);
        h->in_len = caps.InputReportByteLength; h->out_len = caps.OutputReportByteLength;
        h->bluetooth = h->in_len != 64;
        wcsncpy_s(h->path, 512, path, _TRUNCATE);
        HidD_SetNumInputBuffers(d, 8);
        if (hid_run(h)) return 1;
        break;
    }
    CloseHandle(d);
    return 1;                                              /* no slot free, or no thread: the next look */
}

/* Every game device once in the log, with its name and its maker's numbers, also the ones read another way or not at all:
 * a player's "my controller does nothing" is answered there. */
static int hid_say(const wchar_t* path, char* unknown, int cap)      /* 1 = one nobody reads so far: unknown gets its name */
{
    int r = 0;
    HANDLE q = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (q == INVALID_HANDLE_VALUE) return 0;
    HIDD_ATTRIBUTES at; at.Size = sizeof at; PHIDP_PREPARSED_DATA pp = NULL; HIDP_CAPS caps = {0}; wchar_t name[128] = L"";
    if (HidD_GetAttributes(q, &at) && HidD_GetPreparsedData(q, &pp) && HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS &&
        caps.UsagePage == 1 && (caps.Usage == 4 || caps.Usage == 5)) {
        char n[256] = "";
        if (HidD_GetProductString(q, name, sizeof name)) WideCharToMultiByte(CP_UTF8, 0, name, -1, n, sizeof n, NULL, NULL);
        wchar_t low[512]; wcsncpy_s(low, 512, path, _TRUNCATE); _wcslwr_s(low, 512);
        printf("[cellPad] game device \"%s\", maker %04X number %04X: %s\n", n[0] ? n : "without a name", at.VendorID, at.ProductID,
               wcsstr(low, L"&ig_") ? "an Xbox controller for Windows" : pad_hid_kind_of(at.VendorID, at.ProductID) ? "read directly" : "not one the game knows");
        fflush(stdout);
        r = !wcsstr(low, L"&ig_") && !pad_hid_kind_of(at.VendorID, at.ProductID);
        if (r) snprintf(unknown, (size_t)cap, "%s", n[0] ? n : "without a name");
    }
    if (pp) HidD_FreePreparsedData(pp);
    CloseHandle(q);
    return r;
}
static int hid_is_new(const wchar_t* path, int first)      /* was it there in the last round? first: a new round begins */
{
    static u32 seen[2][256]; static int n[2], now;
    if (first) { now ^= 1; n[now] = 0; return 0; }
    u32 h = 2166136261u; for (const wchar_t* c = path; *c; c++) h = (h ^ (u32)*c) * 16777619u;
    if (n[now] < 256) seen[now][n[now]++] = h;
    for (int i = 0; i < n[now ^ 1]; i++) if (seen[now ^ 1][i] == h) return 0;
    return 1;
}

/* Asking Windows for all devices every two seconds, all match long, is not free: it goes through the registry and the device manager, and on some PCs everything that wants a device waits meanwhile. So it is
 * done when Windows says that a device came or went, five times then (a pad is not ready at once), and every ten seconds while a pad is there that another program keeps to itself. Where Windows does not say it
 * (and under Wine, which may only claim to): every two seconds as before. PAD_LOOK=1: also as before. */
static DWORD CALLBACK hid_changed(HCMNOTIFICATION n, PVOID c, CM_NOTIFY_ACTION a, PCM_NOTIFY_EVENT_DATA d, DWORD size)
{
    (void)n; (void)c; (void)d; (void)size; if (a == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL || a == CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL) SetEvent(s_look); return ERROR_SUCCESS;
}
static int hid_is_told(const GUID* g)
{
    typedef CONFIGRET (WINAPI *reg_fn)(PCM_NOTIFY_FILTER, PVOID, PCM_NOTIFY_CALLBACK, PHCMNOTIFICATION); static HCMNOTIFICATION n;
    const char* e = getenv("PAD_LOOK"); const HMODULE nt = GetModuleHandleW(L"ntdll.dll"); if ((e && e[0] == '1') || getenv("PAD_SIM") || (nt && GetProcAddress(nt, "wine_get_version"))) return 0;
    const HMODULE m = LoadLibraryExW(L"cfgmgr32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); const reg_fn reg = m ? (reg_fn)(void (*)(void))GetProcAddress(m, "CM_Register_Notification") : NULL;
    s_look = CreateEventW(NULL, FALSE, FALSE, NULL); CM_NOTIFY_FILTER f; memset(&f, 0, sizeof f); f.cbSize = sizeof f; f.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE; f.u.DeviceInterface.ClassGuid = *g;
    return reg && s_look && reg(&f, NULL, hid_changed, &n) == CR_SUCCESS;
}
static DWORD WINAPI hid_scan_thread(LPVOID p)
{
    (void)p; static struct { wchar_t path[512]; char name[256]; int told; } others[8]; static int n_others;      /* the unknown ones seen so far */
    GUID g; HidD_GetHidGuid(&g); const int is_told = hid_is_told(&g); int soon = 5; if (!is_told) { printf("[cellPad] controllers are looked for every two seconds\n"); fflush(stdout); }
    for (;;) {
        int free_slot = 0; sim_look(); s_kept = 0;
        for (int i = 0; i < PAD_HID_SLOTS; i++) free_slot |= !s_slot[i].used;
        HDEVINFO di = free_slot ? SetupDiGetClassDevsW(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE) : INVALID_HANDLE_VALUE;
        if (di != INVALID_HANDLE_VALUE) {
            SP_DEVICE_INTERFACE_DATA id; id.cbSize = sizeof id; hid_is_new(NULL, 1);
            for (DWORD k = 0; SetupDiEnumDeviceInterfaces(di, NULL, &g, k, &id); k++) {
                union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; u8 raw[2048]; } u;
                u.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
                if (!SetupDiGetDeviceInterfaceDetailW(di, &id, &u.d, sizeof u, NULL, NULL)) continue;
                int other = -1; for (int i = 0; i < n_others; i++) if (!_wcsicmp(others[i].path, u.d.DevicePath)) other = i;
                char name[256]; if (hid_is_new(u.d.DevicePath, 0) && hid_say(u.d.DevicePath, name, sizeof name) && other < 0 && n_others < 8) {
                    other = n_others++; wcsncpy_s(others[other].path, 512, u.d.DevicePath, _TRUNCATE); memcpy(others[other].name, name, sizeof name); }
                if (other >= 0 && !(hid_guesses() && hid_try_open(u.d.DevicePath, others[other].name)) && !others[other].told) {
                    others[other].told = 1; printf("[cellPad] \"%s\" cannot be read\n", others[other].name); fflush(stdout);
                    if (pad_hid_unknown_hook) pad_hid_unknown_hook(others[other].name, 0); }
                /* only paths that name one of the two makers (USB "vid_054c", Bluetooth "vid&0002054c") */
                wchar_t low[512]; wcsncpy_s(low, 512, u.d.DevicePath, _TRUNCATE); _wcslwr_s(low, 512);
                if (other < 0 && (wcsstr(low, L"054c") || wcsstr(low, L"057e"))) hid_try_open(u.d.DevicePath, NULL);
            }
            SetupDiDestroyDeviceInfoList(di);
        }
        if (soon) soon--;
        if (!is_told) Sleep(2000); else if (WaitForSingleObject(s_look, soon ? 2000 : s_kept ? 10000 : INFINITE) == WAIT_OBJECT_0) { soon = 5; Sleep(200); }
    }
}

void pad_hid_start(void)
{
    static volatile LONG once;
    const char* e = getenv("PAD_NATIVE");                  /* PAD_NATIVE=0: XInput pads only */
    if ((e && e[0] == '0') || InterlockedExchange(&once, 1)) return;
    HANDLE t = CreateThread(NULL, 0, hid_scan_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
int pad_hid_get(int slot, pad_hid_state* out, int* kind)
{
    hid_slot* h = &s_slot[slot];
    if (!h->used || !h->connected) return 0;
    AcquireSRWLockShared(&h->lock); *out = h->st; ReleaseSRWLockShared(&h->lock);
    *kind = h->kind == KIND_GUESS ? PAD_KIND_XBOX : h->kind;
    return 1;
}
void pad_hid_quiet(u32 ms)
{
    int turns = 1; InterlockedExchange(&s_quiet, 1);
    for (u32 t = 0; turns && t < ms; t += 5) {
        turns = 0; for (int i = 0; i < PAD_HID_SLOTS; i++) { hid_slot* h = &s_slot[i]; InterlockedExchange(&h->rumble, 0); if (h->used && h->connected && !h->calm && h->kind != KIND_GUESS) { turns = 1; if (h->wake) SetEvent(h->wake); } }
        if (turns) Sleep(5); }
}
void pad_hid_set(int trigger_percent, int lights) { s_triggers = trigger_percent; s_lights = !!lights; }
void pad_hid_player(int slot, int player) { s_slot[slot].player = player; }
void pad_hid_feel(int slot, const pad_feel* f)
{
    static const pad_feel none; hid_slot* h = &s_slot[slot]; if (!f) f = &none;
    if (!h->used || !h->connected || s_quiet) return;
    AcquireSRWLockExclusive(&h->lock); const int fresh = memcmp(&h->feel, f, sizeof *f) != 0; h->feel = *f; h->feel_at = GetTickCount64(); ReleaseSRWLockExclusive(&h->lock);
    if (fresh && h->wake) SetEvent(h->wake);
}
u32 pad_hid_mic_presses(int slot) { u32 n = 0; for (int i = 0; i < PAD_HID_SLOTS; i++) if (slot < 0 || i == slot) n += (u32)s_slot[i].mic_presses; return n; }
void pad_hid_mic_light(int slot, int on) { for (int i = 0; i < PAD_HID_SLOTS; i++) if (slot < 0 || i == slot) s_slot[i].mic_light = on ? 2 : 1; }
int pad_hid_same(int slot)
{
    const hid_slot* h = &s_slot[slot]; static const u8 none[6]; if (!h->used || !h->connected || !h->bluetooth || !memcmp(h->mac, none, 6)) return 0;
    for (int i = 0; i < PAD_HID_SLOTS; i++) { const hid_slot* o = &s_slot[i]; if (i != slot && o->used && o->connected && !o->bluetooth && !memcmp(h->mac, o->mac, 6)) return i + 1; }
    return 0;
}
void pad_hid_rumble(int slot, u16 lo, u16 hi)
{
    hid_slot* h = &s_slot[slot];
    if (s_quiet) return;
    const LONG v = (LONG)(((u32)lo << 16) | hi);
    if (h->used && InterlockedExchange(&h->rumble, v) != v && h->wake) SetEvent(h->wake);
}
#else
void pad_hid_start(void) {}
int  pad_hid_get(int slot, pad_hid_state* out, int* kind) { (void)slot; (void)out; (void)kind; return 0; }
void pad_hid_rumble(int slot, u16 lo, u16 hi) { (void)slot; (void)lo; (void)hi; }
void pad_hid_quiet(u32 ms) { (void)ms; }
void pad_hid_set(int trigger_percent, int lights) { (void)trigger_percent; (void)lights; }
void pad_hid_player(int slot, int player) { (void)slot; (void)player; }
void pad_hid_feel(int slot, const pad_feel* f) { (void)slot; (void)f; }
u32  pad_hid_mic_presses(int slot) { (void)slot; return 0; }
void pad_hid_mic_light(int slot, int on) { (void)slot; (void)on; }
int  pad_hid_same(int slot) { (void)slot; return 0; }
#endif

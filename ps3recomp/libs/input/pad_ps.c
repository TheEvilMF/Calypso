// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a DualSense and a DualShock 4 are told (pad_ps.h). */
#include "pad_ps.h"
#include "pad_hid.h"
#include <stdio.h>
#include <string.h>

u32 pad_ps_crc32(u8 first, const u8* p, u32 n)
{
    u32 c = 0xFFFFFFFFu;
    for (u32 i = 0; i <= n; i++) {
        c ^= i ? p[i - 1] : first;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* ---- triggers ----
 * Three of the ways the pad's own firmware offers to every program: 0x21 a force for each of the ten places, 0x25 a point that breaks,
 * 0x26 shaking. 0x05 lets go. The others (0xFC and up) are the maker's tests: never sent. */
static int in(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int strong(int force, int percent) { return in((force * percent + 50) / 100, 1, 8); }

void pad_ps_trigger(const pad_trigger* t, int percent, u8 out[11])
{
    memset(out, 0, 11); out[0] = 0x05;
    if (!t->how || !t->force || percent <= 0) return;
    if (t->how == PAD_TRIG_BREAK) {
        const int from = in(t->from, 2, 7), to = in(t->to, from + 1, 8), at = 1 << from | 1 << to;
        out[0] = 0x25; out[1] = (u8)at; out[2] = (u8)(at >> 8); out[3] = (u8)(strong(t->force, percent) - 1);
        return;
    }
    if (t->how != PAD_TRIG_PUSH && t->how != PAD_TRIG_SHAKE) return;
    if (t->how == PAD_TRIG_SHAKE && !t->hz) return;
    const int from = in(t->from, 0, 9), last = t->force2 ? t->force2 : t->force; u32 places = 0, force = 0;
    for (int i = from; i < 10; i++) {
        const int f = from < 9 ? t->force + ((last - t->force) * (i - from) * 2 + (last < t->force ? -1 : 1) * (9 - from)) / (2 * (9 - from)) : last;
        places |= 1u << i; force |= (u32)(strong(f, percent) - 1) << (3 * i); }
    out[0] = t->how == PAD_TRIG_PUSH ? 0x21 : 0x26; out[1] = (u8)places; out[2] = (u8)(places >> 8);
    for (int i = 0; i < 4; i++) out[3 + i] = (u8)(force >> (8 * i));
    if (t->how == PAD_TRIG_SHAKE) out[9] = t->hz;
}

/* ---- reports ---- */
void pad_ps_common(const pad_ps_state* s, u8 o[47])
{
    static const u8 lamps[5] = { 0x00, 0x04, 0x0A, 0x15, 0x1B };      /* the middle one, two, three, four */
    memset(o, 0, 47);
    if (s->motors) { o[0] |= s->motors == 2 ? 0x02 : 0x03; if (s->motors == 2) o[38] |= 0x04; o[2] = s->hi; o[3] = s->lo; }
    if (s->triggers) { o[0] |= 0x0C; memcpy(o + 10, s->rt, 11); memcpy(o + 21, s->lt, 11); }
    if (s->mic) { o[1] |= 0x01; o[8] = s->mic == 2; }
    if (s->wake) { o[1] |= 0x08; o[38] |= 0x02; o[41] = 0x02; return; }      /* the colours come with the next one */
    if (s->light) { o[1] |= 0x04; o[44] = s->r; o[45] = s->g; o[46] = s->b; }
    if (s->lamps) { o[1] |= 0x10; o[43] = (u8)(lamps[s->lamps <= 5 ? s->lamps - 1 : 0] | 0x20); }      /* 0x20: at once */
}

u32 pad_ps_report(int kind, int bluetooth, const pad_ps_state* s, u8 seq, u8 out[78])
{
    memset(out, 0, 78);
    if (kind == PAD_KIND_DS4) {
        u8* const p = out + (bluetooth ? 3 : 1);
        out[0] = bluetooth ? 0x11 : 0x05; if (bluetooth) out[1] = 0xC4;
        if (s->motors) { p[0] |= 0x01; p[3] = s->hi; p[4] = s->lo; }
        if (s->light) { p[0] |= 0x02; p[5] = s->r; p[6] = s->g; p[7] = s->b; }
        if (!bluetooth) return 32;
    } else {
        out[0] = bluetooth ? 0x31 : 0x02;
        if (!bluetooth) { pad_ps_common(s, out + 1); return 48; }
        out[1] = (u8)(seq << 4); out[2] = 0x10; pad_ps_common(s, out + 3);
    }
    const u32 crc = pad_ps_crc32(0xA2, out, 74);
    for (int i = 0; i < 4; i++) out[74 + i] = (u8)(crc >> (8 * i));
    return 78;
}

int pad_ps_fine_motors(u32 pid, const u8* f, u32 n)
{
    return pid == 0x0DF2 || (n >= 46 && f[0] == 0x20 && (f[44] | f[45] << 8) >= 0x0224);      /* the Edge always */
}

void pad_ps_health(double percent, u8 rgb[3])
{
    int s = percent != percent ? 0 : (int)(percent * 32 / 100 + .5); s = in(s, 0, 32);      /* 16 = yellow */
    rgb[0] = (u8)(s >= 16 ? (32 - s) * 255 / 16 : 255); rgb[1] = (u8)(s >= 16 ? 255 - (32 - s) * 5 : s * 175 / 16); rgb[2] = 0;
}

/* ---- in words ---- */
static int say_trigger(const u8* t, char* out, u32 cap)
{
    const u32 places = t[1] | (u32)t[2] << 8, f = t[3] | (u32)t[4] << 8 | (u32)t[5] << 16 | (u32)t[6] << 24; int lo = -1, hi = -1;
    for (int i = 0; i < 10; i++) if (places >> i & 1u) { if (lo < 0) lo = i; hi = i; }
    switch (t[0]) {
    case 0x05: for (int i = 1; i < 11; i++) if (t[i]) return 0; snprintf(out, cap, "free"); return 1;
    case 0x21: case 0x26:
        if (lo < 0 || places >> 10 || (t[0] == 0x26) != (t[9] != 0) || f >> 30) return 0;
        for (int i = 0; i < 10; i++) if (!(places >> i & 1u) && (f >> (3 * i) & 7u)) return 0;
        if (t[0] == 0x21) snprintf(out, cap, "pushes from %d, %u to %u", lo, (f >> (3 * lo) & 7u) + 1u, (f >> (3 * hi) & 7u) + 1u);
        else snprintf(out, cap, "shakes %d Hz from %d, %u to %u", t[9], lo, (f >> (3 * lo) & 7u) + 1u, (f >> (3 * hi) & 7u) + 1u);
        return 1;
    case 0x25: { if (lo < 2 || lo > 7 || hi <= lo || hi > 8 || places != (1u << lo | 1u << hi) || t[3] > 7) return 0;
        snprintf(out, cap, "breaks at %d to %d, %d", lo, hi, t[3] + 1); return 1; }
    }
    return 0;
}

int pad_ps_say(const u8* r, u32 n, char* out, u32 cap)
{
    char L[64], R[64]; const u8* c; u32 k = 0; out[0] = 0;
#define SAY(...) do { if (k < cap) k += (u32)snprintf(out + k, cap - k, __VA_ARGS__); } while (0)
    const int bt = n == 78;
    if (bt) { const u32 crc = pad_ps_crc32(0xA2, r, 74); for (int i = 0; i < 4; i++) if (r[74 + i] != (u8)(crc >> (8 * i))) { snprintf(out, cap, "WRONG CHECKSUM"); return 0; } }
    if ((!bt && n == 32 && r[0] == 0x05) || (bt && r[0] == 0x11 && (r[1] & 0xC0) == 0xC0)) {
        c = r + (bt ? 3 : 1);
        if (c[0] & 1) SAY("motors %d %d", c[4], c[3]);
        if (c[0] & 2) SAY("%slight %d %d %d", k ? "; " : "", c[5], c[6], c[7]);
        return 1; }
    if (!bt && n >= 48 && r[0] == 0x02) c = r + 1; else if (bt && r[0] == 0x31 && r[2] == 0x10 && !(r[1] & 15)) c = r + 3; else { snprintf(out, cap, "NOT A REPORT"); return 0; }
    if (bt) SAY("no. %d", r[1] >> 4);
    if ((c[0] & 1) || (c[38] & 4)) SAY("%smotors%s %d %d", k ? "; " : "", c[38] & 4 ? " fine" : "", c[3], c[2]);
    if (c[0] & 0x0C) {
        if (!say_trigger(c + 21, L, sizeof L) || !say_trigger(c + 10, R, sizeof R)) { SAY("; WRONG TRIGGER"); return 0; }
        SAY("%sL2 %s; R2 %s", k ? "; " : "", c[0] & 8 ? L : "-", c[0] & 4 ? R : "-"); }
    if (c[1] & 8) SAY("%stakes the lights", k ? "; " : "");
    if (c[1] & 4) SAY("%slight %d %d %d", k ? "; " : "", c[44], c[45], c[46]);
    if (c[1] & 16) SAY("%splayer lights %02X", k ? "; " : "", c[43] & 0x1F);
    if (c[1] & 1) SAY("%smicrophone light %d", k ? "; " : "", c[8]);
#undef SAY
    return 1;
}

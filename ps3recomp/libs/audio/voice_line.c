// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See voice_line.h. */
#include "voice_line.h"
#include <math.h>
#include <string.h>

/* ---- rates ---------------------------------------------------------------------------------------------------------------- */

void voice_rate_start(voice_rate* r, int taps, double upto)
{
    memset(r, 0, sizeof *r); r->taps = taps; const double pi = 3.14159265358979323846;
    for (int p = 0; p <= VR_PHASES; p++) {
        double sum = 0; for (int i = 0; i < taps; i++) {
            const double x = i - (taps / 2 - 1) - (double)p / VR_PHASES, w = x / (taps / 2.0), c = fabs(w) < 1 ? 0.42 + 0.5 * cos(pi * w) + 0.08 * cos(2 * pi * w) : 0, s = fabs(x) < 1e-9 ? 2 * upto : sin(2 * pi * upto * x) / (pi * x);
            r->tab[p][i] = (float)(c * s); sum += c * s; }
        for (int i = 0; i < taps; i++) r->tab[p][i] /= (float)sum; }
    r->n = taps / 2 - 1;      /* silence before the first sample */
}
void voice_rate_put(voice_rate* r, const float* x, int n)
{
    if (n > VR_ROOM / 2) { x += n - VR_ROOM / 2; n = VR_ROOM / 2; }
    int go = (int)r->at; if (r->n + n > VR_ROOM) { const int must = r->n + n - VR_ROOM; if (go < must) go = must; } else if (go < VR_ROOM / 4 && r->n + n < VR_ROOM * 3 / 4) go = 0;
    if (go > r->n) go = r->n; if (go) { memmove(r->buf, r->buf + go, (size_t)(r->n - go) * sizeof(float)); r->n -= go; r->at = r->at > go ? r->at - go : 0; }
    memcpy(r->buf + r->n, x, (size_t)n * sizeof(float)); r->n += n;
}
int voice_rate_ready(const voice_rate* r, double step) { const double left = r->n - r->taps - r->at; return left <= 0 ? 0 : (int)(left / step); }
int voice_rate_get(voice_rate* r, float* out, int n, double step)
{
    const int can = voice_rate_ready(r, step); if (n > can) n = can;
    for (int i = 0; i < n; i++) {
        const int k = (int)r->at; const float f = (float)(r->at - k) * VR_PHASES; const int p = f < VR_PHASES ? (int)f : VR_PHASES - 1 /* rounded up to a whole one: there is no line behind the last */; const float b = f - (float)p; const float* const u = r->tab[p]; const float* const v = r->tab[p + 1]; const float* const x = r->buf + k; float s = 0;
        for (int t = 0; t < r->taps; t++) s += x[t] * (u[t] + b * (v[t] - u[t]));
        out[i] = s; r->at += step; }
    return n;
}

/* ---- the line --------------------------------------------------------------------------------------------------------------- */

enum { LONG = VC_RATE / 1000 /* samples in a ms */, MS = VC_FRAME / (VC_RATE / 1000) /* a frame */ };

void voice_line_start(voice_line* l) { memset(l, 0, sizeof *l); vc_dec_start(&l->dec); voice_rate_start(&l->rate, 16, 0.46); l->wait = 40; }

static void timed(voice_line* l, double ms, uint32_t frame)
{
    l->way[l->turn] = (float)(ms - (double)frame * MS - l->base); l->turn = (l->turn + 1) % VL_SEEN; if (l->seen < VL_SEEN) l->seen++;
    float least = 1e9f, top[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < l->seen; i++) { const float w = l->way[i]; if (w < least) least = w; for (int k = 0; k < 3; k++) if (w > top[k]) { for (int m = 2; m > k; m--) top[m] = top[m - 1]; top[k] = w; break; } }
    l->base += least; for (int i = 0; i < l->seen; i++) l->way[i] -= least;
    const float slow = (l->seen >= 24 ? top[2] : top[0]) - least + 12, was = l->wait;      /* the third slowest: one or two in two seconds may come too late */
    l->wait = slow > was ? slow : was + 0.02f * (slow - was); if (l->seen < 8 && l->wait < 35) l->wait = 35; if (l->wait < 18) l->wait = 18; if (l->wait > 260) l->wait = 260;
}
void voice_line_packet(voice_line* l, double ms, const uint8_t* d, int len)
{
    if (len <= VL_HEAD || len > VL_HEAD + VC_BYTES || d[0] != 'V' || d[1] > 1) { l->bad++; return; }
    const uint16_t low = (uint16_t)(d[2] << 8 | d[3]); uint32_t at = l->known ? l->newest + (uint32_t)(int32_t)(int16_t)(uint16_t)(low - (uint16_t)l->newest) : 0x10000u + low;
    if (l->known) { const double off = ms - (double)at * MS - l->base; if (off < -1500 || off > 1500) { l->known = 0; at = 0x10000u + low; } }      /* he has begun anew */
    if (!l->known) { l->known = 1; l->seen = l->turn = 0; l->base = ms - (double)at * MS; l->newest = at; l->on = 0; for (int i = 0; i < VL_SLOTS; i++) l->slot[i].has = 0; }
    if (l->slot[at % VL_SLOTS].has && l->slot[at % VL_SLOTS].at == at) { l->twice++; return; }
    timed(l, ms, at); if ((int32_t)(at - l->newest) > 0) l->newest = at;
    if (l->on && (int32_t)(at + VC_PACK - l->next) <= 0) { l->late++; return; }
    if (l->on && (int32_t)(at - l->next) >= VL_SLOTS) { l->on = 0; for (int i = 0; i < VL_SLOTS; i++) l->slot[i].has = 0; }
    if (!l->on) { int older = 0; for (int i = 0; i < VL_SLOTS; i++) if (l->slot[i].has && (int32_t)(l->slot[i].at - at) < 0) older = 1; if (!older) l->next = at; l->ends = 0; }
    const int k = (int)(at % VL_SLOTS); l->slot[k].at = at; l->slot[k].has = 1; l->slot[k].end = d[1] & 1; l->slot[k].len = (uint8_t)(len - VL_HEAD); memcpy(l->slot[k].d, d + VL_HEAD, (size_t)(len - VL_HEAD)); l->on = 1;
}
/* The frames from next on go into the rate changer. 0 = the pause has begun. */
static int more(voice_line* l)
{
    float pcm[VC_PACK * VC_FRAME];
    for (uint32_t back = 0; back < VC_PACK; back++) {      /* a packet that begins here, or one that began a little before and came late */
        const uint32_t at = l->next - back; const int k = (int)(at % VL_SLOTS); if (!l->slot[k].has || l->slot[k].at != at) continue;
        l->slot[k].has = 0; const int n = vc_decode(&l->dec, l->slot[k].d, l->slot[k].len, pcm); if (!n) { l->bad++; continue; } if ((uint32_t)n <= back) { l->late++; continue; }
        voice_rate_put(&l->rate, pcm + back * VC_FRAME, (n - (int)back) * VC_FRAME); l->next = at + (uint32_t)n; l->good += (uint32_t)n - back; if (l->slot[k].end) { l->ends = 1; l->stop_at = l->next; } return 1; }
    int32_t first = 0x7FFFFFFF; for (int i = 0; i < VL_SLOTS; i++) if (l->slot[i].has) { const int32_t d = (int32_t)(l->slot[i].at - l->next); if (d <= 0) l->slot[i].has = 0; else if (d < first) first = d; }
    if (l->ends && l->stop_at == l->next) { if (l->dec.lost < 2) { vc_conceal(&l->dec, pcm); memset(pcm + VC_FRAME / 2, 0, sizeof(float) * VC_FRAME / 2); for (int i = 0; i < VC_FRAME / 2; i++) pcm[i] *= 1 - (float)i / (VC_FRAME / 2); voice_rate_put(&l->rate, pcm, VC_FRAME); l->dec.lost = 9; } return 0; }
    if (l->dec.lost >= 6 || (first != 0x7FFFFFFF && first > 12)) return 0;
    vc_conceal(&l->dec, pcm); voice_rate_put(&l->rate, pcm, VC_FRAME); l->next++; l->lost++; return 1;
}
int voice_line_take(voice_line* l, double ms, float* out, int n)
{
    if (!l->on || n > 960) return 0;
    const double due = l->base + l->wait + (double)l->next * MS - voice_rate_ready(&l->rate, 1) / (double)LONG, behind = ms - due;      /* when the next sample should be heard, and how much later than that it is */
    if (l->dec.lost >= 6 || !l->rate.n || l->rate.n <= l->rate.taps) { if (behind < 0) return 0; }      /* a new sentence: not before its time */
    if (behind > 400) { const uint32_t by = (uint32_t)((behind - 40) / MS); l->next += by; l->lost += by; }
    double step = behind * 0.0004; step = (1 + (step > 0.03 ? 0.03 : step < -0.015 ? -0.015 : step)) / 3.0;
    while (voice_rate_ready(&l->rate, step) < n) if (!more(l)) {
        const int got = voice_rate_get(&l->rate, out, n, step); memset(out + got, 0, (size_t)(n - got) * sizeof(float)); l->ends = 0; l->dec.lost = 9;
        l->on = 0; for (int i = 0; i < VL_SLOTS; i++) if (l->slot[i].has && (!l->on || (int32_t)(l->slot[i].at - l->next) < 0)) { l->on = 1; l->next = l->slot[i].at; }      /* the next sentence is here already */
        return got > 0; }
    voice_rate_get(&l->rate, out, n, step); return 1;
}

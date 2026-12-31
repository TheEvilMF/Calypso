// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See voice_chat.h. */
#include "voice_chat.h"
#include "voice_in.h"
#include "voice_line.h"
#include "../network/np_vlan.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int (*voice_chat_held)(void);

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <xmmintrin.h>

static const GUID ID_ENUM = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } }, ID_IENUM = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } },
    ID_ICLIENT = { 0x1CB9AD4C, 0xDBFA, 0x4c32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } }, ID_ICAPTURE = { 0xC8ADBD64, 0xE71E, 0x48a0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
static const PROPERTYKEY KEY_NAME = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };      /* PKEY_Device_FriendlyName */

static double now_ms(void) { static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart; }
static void say(const char* f, ...) { va_list v; char b[300]; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); fprintf(stderr, "[voice] %s\n", b); fflush(stderr); }

/* ---- what the title says ----------------------------------------------------------------------------------------------- */

static SRWLOCK s_mx = SRWLOCK_INIT;      /* the next lines, and the packets that came; held for less than a microsecond */
static voice_player s_player[VOICE_PLAYERS]; static int s_players; static char s_device[128]; static volatile LONG s_mode = VOICE_OFF, s_device_no, s_mute, s_room_no; static volatile float s_volume = 1;
static volatile LONG s_room, s_mic, s_held, s_says, s_to; static volatile LONG s_heard; static volatile float s_level;
static HANDLE s_wake_mic, s_wake_play;

typedef struct { uint8_t id, len, d[VL_HEAD + VC_BYTES]; double ms; } packet;
static packet s_came[64]; static unsigned s_put, s_take; static double s_may[VOICE_PLAYERS], s_may_at[VOICE_PLAYERS]; static unsigned s_dropped;
/* Whoever does not want to hear somebody tells him so, once a second while he speaks: then nothing goes there for three seconds, and he sees that nobody hears him. A packet of ours with 2 (I do not hear you) or 3 (I do again) in its second byte. */
enum { DEAF_MS = 3000 }; static double s_deaf[VOICE_PLAYERS] /* until when he hears nothing */, s_told[VOICE_PLAYERS]; static volatile LONG s_tell, s_tell_good /* whom we have to tell: a bit for each id; the good news */;

static DWORD WINAPI mic_thread(LPVOID);
static DWORD WINAPI play_thread(LPVOID);
static void came(const uint8_t ip[4], const void* data, uint32_t len)      /* the net's thread: copy and go */
{
    if (len <= VL_HEAD || len > VL_HEAD + VC_BYTES) return;
    const double ms = now_ms(); int took = 0, tell = 0; AcquireSRWLockExclusive(&s_mx);
    for (int i = 0; i < s_players; i++) if (!memcmp(s_player[i].ip, ip, 4)) {
        const int k = s_player[i].id; const uint8_t kind = ((const uint8_t*)data)[1];
        if (kind > 1) { const double till = kind == 2 ? ms + DEAF_MS : 0; if ((till > 0) != (s_deaf[k] > 0)) InterlockedIncrement(&s_room_no); s_deaf[k] = till; break; }
        if (!s_player[i].hear) { if (ms > s_told[k] + 1000) { s_told[k] = ms; InterlockedOr(&s_tell, (LONG)(1u << k)); tell = 1; } break; }
        s_may[k] += (ms - s_may_at[k]) * 0.06; if (s_may[k] > 40) s_may[k] = 40; s_may_at[k] = ms;      /* 60 packets a second are enough for anybody */
        if (s_may[k] < 1 || s_put - s_take >= 64) { s_dropped++; break; } s_may[k] -= 1;
        packet* const p = &s_came[s_put++ & 63]; p->id = s_player[i].id; p->len = (uint8_t)(len > 255 ? 255 : len); p->ms = ms; memcpy(p->d, data, len); took = 1; break; }
    ReleaseSRWLockExclusive(&s_mx); if (took) SetEvent(s_wake_play); if (tell) SetEvent(s_wake_mic);
}
static void begin(void)
{
    if (s_wake_mic) return;
    static vc_enc once; vc_enc_start(&once);      /* the coder's tables: made here, before two threads want them */
    s_wake_mic = CreateEventW(NULL, FALSE, FALSE, NULL); s_wake_play = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE a = CreateThread(NULL, 0, mic_thread, NULL, 0, NULL), b = CreateThread(NULL, 0, play_thread, NULL, 0, NULL); if (a) CloseHandle(a); if (b) CloseHandle(b);
}
void voice_chat_set(int mode, const char* device, float volume)
{
    AcquireSRWLockExclusive(&s_mx); if (device && strcmp(device, s_device)) { snprintf(s_device, sizeof s_device, "%s", device); InterlockedIncrement(&s_device_no); } ReleaseSRWLockExclusive(&s_mx);
    s_volume = volume < 0 ? 0 : volume > 4 ? 4 : volume; if (InterlockedExchange(&s_mode, mode) != mode && s_wake_mic) SetEvent(s_wake_mic);
}
void voice_chat_mute(int on) { if (InterlockedExchange(&s_mute, on != 0) != (on != 0) && s_wake_mic) SetEvent(s_wake_mic); }
void voice_chat_room(const voice_player* p, int n)
{
    if (!n && !s_wake_mic) return;
    if (n > VOICE_PLAYERS) n = VOICE_PLAYERS;
    int tell = 0; begin(); AcquireSRWLockExclusive(&s_mx);
    if (n != s_players || (n && memcmp(s_player, p, (size_t)n * sizeof *p))) {
        for (int i = 0; i < n; i++) {
            const voice_player* was = NULL; for (int k = 0; k < s_players; k++) if (s_player[k].id == p[i].id && !memcmp(s_player[k].ip, p[i].ip, 4)) was = &s_player[k];
            if (!was) s_deaf[p[i].id & 31] = s_told[p[i].id & 31] = 0; else if (p[i].hear && !was->hear) { InterlockedOr(&s_tell_good, (LONG)(1u << (p[i].id & 31))); tell = 1; } }
        s_players = n; if (n) memcpy(s_player, p, (size_t)n * sizeof *p); InterlockedIncrement(&s_room_no); }
    ReleaseSRWLockExclusive(&s_mx); if (tell) SetEvent(s_wake_mic);
    if (InterlockedExchange(&s_room, n) != n) { np_vlan_side_to(NP_VLAN_VOICE, n ? came : NULL); SetEvent(s_wake_mic); SetEvent(s_wake_play); }
}
void voice_chat_state(voice_state* s) { s->mic = s_mic; s->held = s_held; s->says = s_says; s->to = s_to; s->heard = (uint32_t)s_heard; s->level = s_level; }

/* ---- what the loudspeakers get, for the microphone's thread ---------------------------------------------------------------- */

enum { REF = 1 << 15 }; static float s_ref[REF][2]; static volatile LONG s_ref_on, s_ref_put; static uint32_t s_ref_at;
void voice_chat_played(const float* x, int n)
{
    if (!s_ref_on) return;
    const uint32_t k = (uint32_t)s_ref_put; for (int i = 0; i < n; i++) { s_ref[(k + (uint32_t)i) & (REF - 1)][0] = x[2 * i]; s_ref[(k + (uint32_t)i) & (REF - 1)][1] = x[2 * i + 1]; }
    InterlockedExchange(&s_ref_put, (LONG)(k + (uint32_t)n));
}
typedef struct { voice_rate rate[2]; double fill; int on; } heard_t;      /* the two clocks, the loudspeakers' and the microphone's, are not the same one: by how much is learnt from how full the ring is */
static int played_block(heard_t* h, float out[2][VI_BLOCK])      /* 0 = nothing is played */
{
    enum { WANT = 768 + 720 };      /* 15 ms more than a block: the mixer works in bursts. What it mixes is heard, and comes back, later than that */
    const uint32_t put = (uint32_t)s_ref_put; int have = (int)(put - s_ref_at);
    if (!h->on || have < 0 || have > WANT + 4800) { if (put < (uint32_t)WANT) return 0; s_ref_at = put - WANT; have = WANT; h->fill = WANT; for (int c = 0; c < 2; c++) voice_rate_start(&h->rate[c], 48, 0.155); h->on = 1; }
    h->fill += 0.004 * (have - h->fill); double step = 3 * (1 + (h->fill - WANT) / 48 * 20e-6); if (step > 3.003) step = 3.003; if (step < 2.997) step = 2.997;
    while (voice_rate_ready(&h->rate[0], step) < VI_BLOCK) {
        float x[2][256]; if (have < 256) { h->on = 0; return 0; }      /* the mixer stands still */
        for (int i = 0; i < 256; i++) for (int c = 0; c < 2; c++) x[c][i] = s_ref[(s_ref_at + (uint32_t)i) & (REF - 1)][c];
        for (int c = 0; c < 2; c++) voice_rate_put(&h->rate[c], x[c], 256); s_ref_at += 256; have -= 256; }
    for (int c = 0; c < 2; c++) voice_rate_get(&h->rate[c], out[c], VI_BLOCK, step);
    return 1;
}

/* ---- the microphone ------------------------------------------------------------------------------------------------------------ */

typedef struct { IAudioClient* c; IAudioCaptureClient* r; HANDLE tick; wchar_t id[200]; int own /* Windows' choice, not the player's */; int channels, whole /* 16 bit, else float */; double step; voice_rate* rate; } mic_dev;      /* rate: we bring its sound to 16 kHz ourselves; NULL = Windows does */
static IMMDeviceEnumerator* s_devs; static HRESULT s_why;
static int has_com(void) { if (s_devs) return 1; CoInitializeEx(NULL, COINIT_MULTITHREADED); return SUCCEEDED(CoCreateInstance(&ID_ENUM, NULL, CLSCTX_ALL, &ID_IENUM, (void**)&s_devs)); }
static void mic_shut(mic_dev* d) { if (d->c) IAudioClient_Stop(d->c); if (d->r) IAudioCaptureClient_Release(d->r); if (d->c) IAudioClient_Release(d->c); if (d->tick) CloseHandle(d->tick); free(d->rate); memset(d, 0, sizeof *d); }
/* The name of the one to take: the player's, if it is there, else the one Windows uses for talking. */
static int mic_which(const char* wants, wchar_t id[200], int* own)
{
    IMMDevice* v = NULL; DWORD state = 0; if (!has_com()) return 0;
    if (*wants) { wchar_t w[128]; MultiByteToWideChar(CP_UTF8, 0, wants, -1, w, 128); w[127] = 0; if (SUCCEEDED(IMMDeviceEnumerator_GetDevice(s_devs, w, &v))) { IMMDevice_GetState(v, &state); IMMDevice_Release(v); if (state == DEVICE_STATE_ACTIVE) { wcsncpy(id, w, 199); id[199] = 0; *own = 0; return 1; } } }
    if (FAILED(s_why = IMMDeviceEnumerator_GetDefaultAudioEndpoint(s_devs, eCapture, eCommunications, &v))) return 0;
    LPWSTR n = NULL; IMMDevice_GetId(v, &n); IMMDevice_Release(v); if (!n) return 0; wcsncpy(id, n, 199); id[199] = 0; CoTaskMemFree(n); *own = 1; return 1;
}
static HRESULT mic_try(mic_dev* d, int ourselves)
{
    /* By its name, not as "the communications device": else Windows turns the game's own sound down as if the telephone had rung. */
    IMMDevice* v = NULL; HRESULT r = IMMDeviceEnumerator_GetDevice(s_devs, d->id, &v); if (FAILED(r)) return r;
    r = IMMDevice_Activate(v, &ID_ICLIENT, CLSCTX_ALL, NULL, (void**)&d->c); IMMDevice_Release(v); if (FAILED(r)) return r;
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, VC_RATE, VC_RATE * 2, 2, 16, 0 }, *own = NULL; DWORD how = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST; d->channels = 1; d->whole = 1;
    if (!ourselves) how |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    else {
        if (FAILED(r = IAudioClient_GetMixFormat(d->c, &own))) return r;
        const DWORD kind = own->wFormatTag == WAVE_FORMAT_EXTENSIBLE && own->cbSize >= 22 ? ((const WAVEFORMATEXTENSIBLE*)own)->SubFormat.Data1 : own->wFormatTag; d->channels = own->nChannels; d->whole = kind == WAVE_FORMAT_PCM && own->wBitsPerSample == 16;
        if ((!d->whole && !(kind == WAVE_FORMAT_IEEE_FLOAT && own->wBitsPerSample == 32)) || !own->nChannels || own->nSamplesPerSec < 8000 || own->nSamplesPerSec > 192000 || !(d->rate = (voice_rate*)malloc(sizeof *d->rate))) { CoTaskMemFree(own); return AUDCLNT_E_UNSUPPORTED_FORMAT; }
        d->step = own->nSamplesPerSec / 16000.0; voice_rate_start(d->rate, VR_TAPS, d->step > 1 ? 0.465 / d->step : 0.465); }
    r = IAudioClient_Initialize(d->c, AUDCLNT_SHAREMODE_SHARED, how, 2000000, 0, own ? own : &f, NULL); if (own) CoTaskMemFree(own);
    if (SUCCEEDED(r)) { d->tick = CreateEventW(NULL, FALSE, FALSE, NULL); r = IAudioClient_SetEventHandle(d->c, d->tick); }
    if (SUCCEEDED(r)) r = IAudioClient_GetService(d->c, &ID_ICAPTURE, (void**)&d->r);
    return SUCCEEDED(r) ? IAudioClient_Start(d->c) : r;
}
static int mic_open(mic_dev* d, const char* wants)      /* VOICE_MIC_... */
{
    for (int i = 0; i < 2; i++) {      /* first Windows shall make 16 kHz of it, then we */
        memset(d, 0, sizeof *d); if (!mic_which(wants, d->id, &d->own)) return VOICE_MIC_NONE;
        if (SUCCEEDED(s_why = mic_try(d, i))) return VOICE_MIC_ON;
        const HRESULT why = s_why; mic_shut(d); s_why = why; if (why == E_ACCESSDENIED) return VOICE_MIC_REFUSED; }
    return VOICE_MIC_FAILED;
}
static int mic_read(mic_dev* d, float* out, int most)      /* < 0: it is gone */
{
    int n = 0; UINT32 more = 0;
    while (SUCCEEDED(s_why = IAudioCaptureClient_GetNextPacketSize(d->r, &more)) && more && (d->rate || n + (int)more <= most)) {
        BYTE* p; UINT32 k; DWORD flags; if (FAILED(s_why = IAudioCaptureClient_GetBuffer(d->r, &p, &k, &flags, NULL, NULL))) return -1;
        const int ch = d->channels, use = ch > 2 ? 2 : ch;      /* an array of microphones: its first two */
        for (UINT32 i = 0; i < k; i++) {
            float v = 0; if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) for (int c = 0; c < use; c++) v += d->whole ? ((const short*)p)[i * (UINT32)ch + (UINT32)c] / 32768.0f : ((const float*)p)[i * (UINT32)ch + (UINT32)c]; v /= (float)use;
            if (d->rate) voice_rate_put(d->rate, &v, 1); else out[n + (int)i] = v; }
        if (d->rate) n += voice_rate_get(d->rate, out + n, most - n, d->step); else n += (int)k;
        IAudioCaptureClient_ReleaseBuffer(d->r, k); }
    return FAILED(s_why) ? -1 : n;
}

/* The tests' microphone. A game that is steered by a file (PAD_FILE, cellPad.c: every automatic run) never gets a real one. */
typedef struct { short* s; int n, at; double from; int64_t gone; } mic_file;
static const char* test_mic(void) { static const char* e; static int asked; if (!asked) { e = getenv("VOICE_MIC"); const char* pad = getenv("PAD_FILE"); if (!(e && *e) && pad && *pad) e = "none"; asked = 1; } return e && *e ? e : NULL; }
static int file_open(mic_file* m, const char* path)
{
    if (!m->s) {
        FILE* f = strcmp(path, "none") ? fopen(path, "rb") : NULL; if (!f) return VOICE_MIC_NONE;
        fseek(f, 0, SEEK_END); const long n = ftell(f) - 44; fseek(f, 44, SEEK_SET); if (n > 0 && (m->s = (short*)malloc((size_t)n))) m->n = (int)(fread(m->s, 2, (size_t)n / 2, f)); fclose(f); }
    m->from = now_ms(); m->gone = 0; m->at = 0; return m->n ? VOICE_MIC_ON : VOICE_MIC_NONE;
}
static int file_read(mic_file* m, float* out, int most)
{
    int64_t due = (int64_t)((now_ms() - m->from) * 16) - m->gone; if (due > 16000) { m->gone += due - 1600; due = 1600; } if (due > most) due = most;
    for (int i = 0; i < (int)due; i++) { out[i] = m->s[m->at] / 32768.0f; m->at = (m->at + 1) % m->n; }
    m->gone += due; return (int)due;
}

/* Two ways to say the same: 2 frames, some 20 kbit/s; and 3 frames in a packet, some 13, for a line that has little to give, and when there are many to say it to. */
typedef struct { vc_enc enc; float pcm[VC_PACK * VC_FRAME]; int have, frames, most, fine; uint32_t at; } way_out;
static struct { uint32_t packets, bytes; } s_sent;
static void send_to(way_out* w, int end, uint32_t frame, const voice_player* to, int n)
{
    uint8_t b[VL_HEAD + VC_BYTES]; const int l = vc_encode(&w->enc, w->pcm, w->frames, b + VL_HEAD, w->most, w->fine); if (l < 1) return;
    b[0] = 'V'; b[1] = (uint8_t)(end != 0); b[2] = (uint8_t)(frame >> 8); b[3] = (uint8_t)frame; int k = VL_HEAD + l; while (k < 6) b[k++] = 0;
    for (int i = 0; i < n; i++) if (np_vlan_side(to[i].ip, b, (uint32_t)k)) { s_sent.packets++; s_sent.bytes += (uint32_t)k; }
}
static int s_poor[VOICE_PLAYERS];
/* Who gets it now, the good lines and the others apart. A line that loses a lot has no room for voices: the match first. */
static int who(voice_player good[VOICE_PLAYERS], int* ngood, voice_player poor[VOICE_PLAYERS], int* npoor)      /* how many hear it, as far as we know */
{
    voice_player p[VOICE_PLAYERS]; double deaf[VOICE_PLAYERS]; AcquireSRWLockShared(&s_mx); const int n = s_players; memcpy(p, s_player, sizeof p); memcpy(deaf, s_deaf, sizeof deaf); ReleaseSRWLockShared(&s_mx); int all = 0, hear = 0; const double t = now_ms(); *ngood = *npoor = 0;
    for (int i = 0; i < n; i++) { if (t < deaf[p[i].id & 31]) p[i].say = 0; all += p[i].say; }
    for (int i = 0; i < n; i++) if (p[i].say) {
        np_vlan_quality_t q; if (!np_vlan_quality(p[i].ip, &q) || (q.state != 2 && q.state != 3)) continue;
        int* const bad = &s_poor[p[i].id & 31]; *bad = q.loss_pm > (*bad == 2 ? 80 : 150) ? 2 : q.state == 3 || q.loss_pm > (*bad ? 15 : 30) || all > 4; if (*bad == 2) continue;
        if (*bad) poor[(*npoor)++] = p[i]; else good[(*ngood)++] = p[i];
        hear += t >= deaf[p[i].id & 31] + 1000; }      /* asked again just now: his answer is on its way */
    return hear;
}
static void tell_them(void)
{
    const uint32_t w = (uint32_t)InterlockedExchange(&s_tell, 0) | (uint32_t)InterlockedExchange(&s_tell_good, 0); if (!w) return;
    voice_player p[VOICE_PLAYERS]; AcquireSRWLockShared(&s_mx); const int n = s_players; memcpy(p, s_player, sizeof p); ReleaseSRWLockShared(&s_mx);
    for (int i = 0; i < n; i++) if (w >> (p[i].id & 31) & 1) { const uint8_t b[6] = { 'V', (uint8_t)(p[i].hear ? 3 : 2) }; np_vlan_side(p[i].ip, b, sizeof b); }
}

static DWORD WINAPI mic_thread(LPVOID unused)
{
    (void)unused; _mm_setcsr(_mm_getcsr() | 0x8040); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    voice_in* const in = (voice_in*)malloc(sizeof *in); heard_t* const played = (heard_t*)calloc(1, sizeof *played); way_out* const way = (way_out*)calloc(2, sizeof *way); if (!in || !played || !way) return 0;
    way[0].frames = 2; way[0].most = 160; way[0].fine = 5; way[1].frames = 3; way[1].most = 135; way[1].fine = 4;
    mic_dev dev = { 0 }; mic_file file = { 0 }; int open = 0, asked = 0 /* he has pressed the button in this room */, device = 0, was = 0 /* he spoke with the last block */, pressed = 0 /* and held the button */; LONG room_no = -1; double again = 0, looked = 0, lines = 0; uint32_t frame = 0;      /* the number of the next one, from the first microphone on */
    float raw[VC_RATE / 4 + VI_BLOCK]; char wants[128] = { 0 }; int have = 0; voice_player good[VOICE_PLAYERS], poor[VOICE_PLAYERS]; int ngood = 0, npoor = 0; double frame_from = 0;
    for (;;) {
        const int mode = s_mode, room = s_room; if (!room) asked = 0; else tell_them();
        const int held = room && mode != VOICE_OFF && voice_chat_held && voice_chat_held(); InterlockedExchange(&s_held, held); if (held) asked = 1;
        const int want = room && ((mode == VOICE_OPEN && !s_mute) || (mode == VOICE_BUTTON && asked)); const double t = now_ms();
        if (open && (!want || device != s_device_no)) {
            if (test_mic()) say("the microphone (a file) is shut"); else { mic_shut(&dev); say("the microphone is shut"); }
            open = 0; have = 0; was = 0; InterlockedExchange(&s_ref_on, 0); InterlockedExchange(&s_says, 0); if (!want) InterlockedExchange(&s_mic, VOICE_MIC_SHUT); again = 0; }
        if (!room && s_sent.packets) { say("sent in this room: %u packets, %u bytes", s_sent.packets, s_sent.bytes); memset(&s_sent, 0, sizeof s_sent); }
        if (!want) { if (s_mic != VOICE_MIC_SHUT) InterlockedExchange(&s_mic, VOICE_MIC_SHUT); WaitForSingleObject(s_wake_mic, room && mode == VOICE_BUTTON ? 10 : INFINITE); continue; }
        if (!open) {
            if (t < again) { WaitForSingleObject(s_wake_mic, 10); continue; }
            AcquireSRWLockShared(&s_mx); memcpy(wants, s_device, sizeof wants); ReleaseSRWLockShared(&s_mx); device = s_device_no;
            const int r = test_mic() ? file_open(&file, test_mic()) : mic_open(&dev, wants); if (InterlockedExchange(&s_mic, r) != r || r == VOICE_MIC_ON) say(r == VOICE_MIC_ON ? test_mic() ? "the microphone (a file) is open" : "the microphone is open" : r == VOICE_MIC_NONE ? "there is no microphone" :
                r == VOICE_MIC_REFUSED ? "Windows does not let this program use the microphone" : "the microphone cannot be opened (%08lx)", (unsigned long)s_why);
            if (r != VOICE_MIC_ON) { again = t + 3000; continue; }
            open = 1; have = 0; was = pressed = 0; voice_in_start(in); played->on = 0; InterlockedExchange(&s_ref_on, 1); looked = now_ms(); if (!frame_from) frame_from = looked - 20;
            for (int k = 0; k < 2; k++) way[k].have = 0; }
        if (test_mic()) WaitForSingleObject(s_wake_mic, 10); else { const HANDLE h[2] = { dev.tick, s_wake_mic }; WaitForMultipleObjects(2, h, FALSE, 40); }
        const int got = test_mic() ? file_read(&file, raw + have, (int)(sizeof raw / sizeof *raw) - have) : mic_read(&dev, raw + have, (int)(sizeof raw / sizeof *raw) - have);
        if (got < 0) { say("the microphone is gone (%08lx)", (unsigned long)s_why); mic_shut(&dev); open = 0; again = now_ms() + 1000; InterlockedExchange(&s_ref_on, 0); InterlockedExchange(&s_says, 0); continue; }
        if (!test_mic() && dev.own && now_ms() > looked + 5000) { looked = now_ms(); wchar_t id[200]; int own; if (mic_which(wants, id, &own) && wcscmp(id, dev.id)) { device--; continue; } }      /* the one he has chosen is there again; or he has plugged in another one, and Windows has taken it */
        have += got; int used = 0;
        for (; have - used >= VI_BLOCK; used += VI_BLOCK) {
            const int now = mode == VOICE_OPEN || (voice_chat_held && voice_chat_held()); const int others = s_heard != 0;
            float far_[2][VI_BLOCK], out[VI_BLOCK]; const int plays = played_block(played, far_); const float* const f[2] = { far_[0], far_[1] }; int speaks = 0;
            if (!now) {      /* thrown away. Only: how his loudspeakers sound in his room, that has to be learnt once, and stays here */
                if (in->plays < 600) voice_in_block(in, raw + used, plays ? f : NULL, others, 0, out);
            } else {
                if (!pressed && mode == VOICE_BUTTON) { memset(in->last, 0, sizeof in->last); memset(in->over, 0, sizeof in->over); in->hang = 0; }      /* nothing from before the button */
                speaks = voice_in_block(in, raw + used, plays ? f : NULL, others, mode == VOICE_OPEN, out); s_level = in->level * in->gain; if (!(in->level < 1e3f)) { voice_in_start(in); speaks = 0; } }      /* no number any more: nobody would ever hear him again */
            pressed = now;
            const double at = now_ms(); if (at > lines + 500 || room_no != s_room_no) { lines = at; room_no = s_room_no; InterlockedExchange(&s_to, who(good, &ngood, poor, &npoor)); }
            if (speaks && !was) {      /* a new sentence begins at the frame it is now */
                const uint32_t due = (uint32_t)((at - frame_from) / 20); if ((int32_t)(due - frame) > 0) frame = due;
                for (int k = 0; k < 2; k++) { vc_enc_start(&way[k].enc); way[k].have = 0; way[k].at = frame; } }
            if (speaks || was) for (int k = 0; k < 2; k++) {
                way_out* const w = &way[k]; const voice_player* const to = k ? poor : good; const int n = k ? npoor : ngood, whole = w->frames * VC_FRAME;
                for (int i = 0; i < VI_BLOCK; i++) { w->pcm[w->have++] = speaks ? out[i] : 0; if (w->have == whole) { if (n) send_to(w, 0, w->at, to, n); w->have = 0; w->at += (uint32_t)w->frames; } }
                if (!speaks) { memset(w->pcm + w->have, 0, (size_t)(whole - w->have) * sizeof(float)); if (n) send_to(w, 1, w->at, to, n); w->have = 0; w->at += (uint32_t)w->frames; } }
            if (speaks || was) frame = way[0].at > way[1].at ? way[0].at : way[1].at;
            if (speaks != was) InterlockedExchange(&s_says, speaks); was = speaks; }
        have -= used; memmove(raw, raw + used, (size_t)have * sizeof *raw); }
}

int voice_chat_devices(voice_device* d, int most)
{
    IMMDeviceEnumerator* e = NULL; IMMDeviceCollection* all = NULL; UINT count = 0; int n = 0; const HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(CoCreateInstance(&ID_ENUM, NULL, CLSCTX_ALL, &ID_IENUM, (void**)&e))) {
        if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e, eCapture, DEVICE_STATE_ACTIVE, &all))) {
            IMMDeviceCollection_GetCount(all, &count);
            for (UINT i = 0; i < count && n < most; i++) {
                IMMDevice* v = NULL; LPWSTR id = NULL; IPropertyStore* p = NULL; if (FAILED(IMMDeviceCollection_Item(all, i, &v))) continue;
                if (SUCCEEDED(IMMDevice_GetId(v, &id)) && SUCCEEDED(IMMDevice_OpenPropertyStore(v, STGM_READ, &p))) {
                    PROPVARIANT s; memset(&s, 0, sizeof s);
                    if (SUCCEEDED(IPropertyStore_GetValue(p, &KEY_NAME, &s)) && s.vt == VT_LPWSTR && s.pwszVal && WideCharToMultiByte(CP_UTF8, 0, id, -1, d[n].id, sizeof d[n].id, NULL, NULL)) { wcsncpy(d[n].name, s.pwszVal, 95); d[n].name[95] = 0; n++; }
                    if (s.vt == VT_LPWSTR) CoTaskMemFree(s.pwszVal); }
                if (p) IPropertyStore_Release(p); if (id) CoTaskMemFree(id); IMMDevice_Release(v); }
            IMMDeviceCollection_Release(all); }
        IMMDeviceEnumerator_Release(e); }
    if (SUCCEEDED(com)) CoUninitialize();
    return n;
}

/* ---- the others ------------------------------------------------------------------------------------------------------------------ */

enum { RING = 1 << 13, CHUNK = 240, AHEAD = 1200 /* 25 ms: how much lies ready for the mixer */ }; static float s_out[RING]; static volatile LONG s_out_put, s_out_take, s_plays; static volatile LONG s_goes_on /* somebody is in the middle of a sentence */, s_short /* samples that were not there then when the mixer came */;
void voice_chat_mix(float* x, float* front, int n)
{
    if (!s_plays) return;
    const uint32_t at = (uint32_t)s_out_take; const int have = (int)((uint32_t)s_out_put - at); if (n > have) { if (s_goes_on) s_short += n - have; n = have; }
    for (int i = 0; i < n; i++) { const float v = s_out[(at + (uint32_t)i) & (RING - 1)]; x[2 * i] += v; x[2 * i + 1] += v; if (front) { front[2 * i] += v; front[2 * i + 1] += v; } }
    InterlockedExchange(&s_out_take, (LONG)(at + (uint32_t)n)); if (have - n < AHEAD) SetEvent(s_wake_play);
}
typedef struct { FILE* f; int n; double from; int tried; } out_file;
static void file_put(out_file* o, const float* x, int n)
{
    static const uint8_t head[44] = { 'R','I','F','F',0xF0,0xFF,0xFF,0x7F,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0x80,0xBB,0,0,0,0x77,1,0,2,0,16,0,'d','a','t','a',0xC0,0xFF,0xFF,0x7F };
    if (!o->f) { if (o->tried) return; o->tried = 1; const char* e = getenv("VOICE_OUT"); if (!e || !*e || !(o->f = fopen(e, "wb"))) return; fwrite(head, 1, sizeof head, o->f); }
    short s[CHUNK]; for (int i = 0; i < n; i++) { const float v = x ? x[i] * 32767 : 0; s[i] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); } fwrite(s, 2, (size_t)n, o->f); o->n += n;
}
static DWORD WINAPI play_thread(LPVOID unused)
{
    (void)unused; _mm_setcsr(_mm_getcsr() | 0x8040); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    voice_line* line[VOICE_PLAYERS] = { 0 }; double until[VOICE_PLAYERS] = { 0 }; out_file file = { 0 }; double stuck = 0; uint32_t was_take = 0; int on = 0; uint32_t got = 0; double began = 0;
    for (;;) {
        WaitForSingleObject(s_wake_play, on ? 10 : INFINITE); const int room = s_room; const double t = now_ms(); if (!began) began = t;
        for (;;) {
            packet p; AcquireSRWLockExclusive(&s_mx); const int is = s_take != s_put; if (is) p = s_came[s_take++ & 63]; ReleaseSRWLockExclusive(&s_mx); if (!is) break;
            const int k = p.id & 31; if (!line[k]) { if (!(line[k] = (voice_line*)malloc(sizeof **line))) continue; voice_line_start(line[k]); }
            got++; int talk = 0; for (int i = 0; i < VOICE_PLAYERS; i++) talk += line[i] && line[i]->on && i != k; if (talk < 6) voice_line_packet(line[k], p.ms, p.d, p.len); }      /* six at once: nobody understands more */
        uint32_t bits = 0; int speaks = 0; for (int i = 0; i < VOICE_PLAYERS; i++) speaks += line[i] && line[i]->on;
        uint32_t take = (uint32_t)s_out_take, put = (uint32_t)s_out_put; if (take != was_take || put == take) { was_take = take; stuck = t; }
        if (t > stuck + 200) { InterlockedExchange(&s_plays, 0); InterlockedExchange(&s_out_take, (LONG)put); take = put; stuck = t; }      /* no mixer: the voices go by unheard */
        if (speaks || on) {      /* what is made already is still played after the last word */
            while ((int)(put - take) < AHEAD) {
                float sum[CHUNK] = { 0 }, x[CHUNK]; int any = 0; const float vol = s_volume; const double at = t + (put - take) / 48.0;
                for (int i = 0; i < VOICE_PLAYERS; i++) if (line[i] && line[i]->on && voice_line_take(line[i], at - (AHEAD + CHUNK) / 48, x, CHUNK)) { any = 1;      /* made so much before it is heard: what has not come by now cannot be waited for */
                    until[i] = at + 120; for (int k = 0; k < CHUNK; k++) sum[k] += x[k]; }
                if (!any) { speaks = 0; for (int i = 0; i < VOICE_PLAYERS; i++) speaks += line[i] && line[i]->on; if (!speaks) break; }
                for (int k = 0; k < CHUNK; k++) { float v = sum[k] * vol; if (!(v > -8 && v < 8)) v = 0; v = v > 0.6f ? 0.6f + 0.35f * (1 - 1 / (1 + (v - 0.6f) / 0.35f)) : v < -0.6f ? -0.6f - 0.35f * (1 - 1 / (1 + (-v - 0.6f) / 0.35f)) : v; s_out[(put + (uint32_t)k) & (RING - 1)] = v; sum[k] = v; }
                if (room) { const int due = (int)((at - began) * 48) - file.n; if (due > CHUNK) for (int k = 0; k + CHUNK <= due; k += CHUNK) file_put(&file, NULL, CHUNK); file_put(&file, sum, CHUNK); }
                put += CHUNK; InterlockedExchange(&s_out_put, (LONG)put); InterlockedExchange(&s_plays, 1); InterlockedExchange(&s_goes_on, any); }
            if (!speaks) InterlockedExchange(&s_goes_on, 0); on = speaks || put != (uint32_t)s_out_take; if (!on) InterlockedExchange(&s_plays, 0); }
        for (int i = 0; i < VOICE_PLAYERS; i++) if (until[i] > t) { bits |= 1u << i; on = 1; }
        InterlockedExchange(&s_heard, (LONG)bits);
        if (!room) {
            if (got) { uint32_t g = 0, l = 0, late = 0, bad = 0; for (int i = 0; i < VOICE_PLAYERS; i++) if (line[i]) { g += line[i]->good; l += line[i]->lost; late += line[i]->late; bad += line[i]->bad; }
                say("heard in this room: %u packets, %.1f s of speech, %.1f s of it bridged, %u too late, %u not readable, %u too many; the mixer waited for %.0f ms", got, g / 50.0, l / 50.0, late, bad, s_dropped, s_short / 48.0); s_short = 0; got = 0; s_dropped = 0; }
            for (int i = 0; i < VOICE_PLAYERS; i++) { free(line[i]); line[i] = NULL; until[i] = 0; } InterlockedExchange(&s_heard, 0); if (file.f) fflush(file.f); on = 0; } }
}

#else
void voice_chat_mute(int on) { (void)on; }
void voice_chat_set(int mode, const char* device, float volume) { (void)mode; (void)device; (void)volume; }
void voice_chat_room(const voice_player* p, int n) { (void)p; (void)n; }
void voice_chat_state(voice_state* s) { memset(s, 0, sizeof *s); }
int  voice_chat_devices(voice_device* d, int most) { (void)d; (void)most; return 0; }
void voice_chat_mix(float* stereo, float* front, int n) { (void)stereo; (void)front; (void)n; }
void voice_chat_played(const float* stereo, int n) { (void)stereo; (void)n; }
#endif

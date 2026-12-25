/*
 * H.264 decoding for cellVdec, on the Media Foundation decoder MFT.
 *
 * ps3recomp's cellVdec accepts access units and decodes nothing, so the title
 * opens its intro cinematic, demuxes it and shows a black screen. Decoding it
 * needs an H.264 implementation; Windows ships one (the "Microsoft H264 Video
 * Decoder MFT", a system component since Windows 7), so this uses that rather
 * than pulling in FFmpeg. No new dependency: mfplat/mfuuid/ole32 are part of
 * the OS.
 *
 * The MFT is fed one access unit at a time and produces NV12 frames. It buffers
 * internally -- the first few ProcessInput calls yield nothing while it collects
 * a GOP, and it renegotiates its output type once it has parsed the SPS, which
 * is the MF_E_TRANSFORM_STREAM_CHANGE path below.
 *
 * Frames come out into a small ring so a decode can run ahead of the guest's
 * GetPicture without stalling the demuxer.
 *
 * On Linux (Wine) the decoder is the FFmpeg of the launcher's window, behind calypso_film.dll of the Linux package
 * (tools/linux/film/film.h). Windows never asks for that file.
 *
 * Without a decoder (a Wine without our package; a Windows N) every access unit gives a black
 * picture: the film runs to its end with its sound, and the title goes on. Until 2026-12-24 it waited for a
 * picture that never came. TM_FILMS=black: that way on every PC (tests).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tm_ac3.h"
#include "../../tools/linux/film/film.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mferror.h>
#include <mfobjects.h>
#include <initguid.h>
#include <codecapi.h>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

/* CLSID_CMSH264DecoderMFT -- the stock Microsoft H.264 decoder. */
DEFINE_GUID(TM_CLSID_CMSH264DecoderMFT,
            0x62ce7e72, 0x4c71, 0x4d20, 0xb1, 0x5d, 0x45, 0x28, 0x31, 0xa8, 0x7d, 0x9d);

namespace {

constexpr int MAX_SLOTS = 4;
constexpr int RING      = 8;

struct Frame {
    uint8_t* data;      /* NV12: Y plane then interleaved UV */
    uint32_t cap;
    int      w, h;
    int64_t  pts;       /* the guest's own pts, carried through */
    int      valid;
};

struct Slot {
    int             open;
    IMFTransform*   mft;
    int             w, h;
    int             out_w, out_h;   /* what the MFT actually produces */
    Frame           ring[RING];
    int             head, tail;     /* head = next write, tail = next read */
    long long       fed, produced;
    int             black;          /* no decoder, or one that gives nothing: see the top */
    film_call       film;           /* on Linux: our own way to FFmpeg; film.film is 0 without it */
    uint8_t*        au;    uint32_t au_cap;
    uint8_t*        pic;   uint32_t pic_cap;
};

Slot g_slot[MAX_SLOTS];
bool g_mf_started = false;
/* Windows N comes without it. The program only looks for it here (CMakeLists.txt: /DELAYLOAD), so that it starts there. */
bool there_is_mf() { return LoadLibraryW(L"mfplat.dll") != nullptr; }

/* The MFT reports its stride in the output type; NV12 rows can be padded. */
int frame_bytes(int w, int h) { return w * h * 3 / 2; }

bool push_frame(Slot* s, const uint8_t* src, int stride, int w, int h, int64_t pts)
{
    const int next = (s->head + 1) % RING;
    if (next == s->tail) {
        /* Ring full: drop the oldest rather than block the decoder. */
        s->tail = (s->tail + 1) % RING;
    }
    Frame* f = &s->ring[s->head];
    const uint32_t need = (uint32_t)frame_bytes(w, h);
    if (f->cap < need) {
        free(f->data);
        f->data = (uint8_t*)malloc(need);
        f->cap = f->data ? need : 0;
        if (!f->data) return false;
    }
    /* Copy out of the MFT buffer, un-padding the stride. */
    uint8_t* d = f->data;
    for (int y = 0; y < h; y++) { memcpy(d, src + (size_t)y * stride, (size_t)w); d += w; }
    const uint8_t* uv = src + (size_t)stride * h;
    for (int y = 0; y < h / 2; y++) { memcpy(d, uv + (size_t)y * stride, (size_t)w); d += w; }
    f->w = w; f->h = h; f->pts = pts; f->valid = 1;
    s->head = next;
    return true;
}

IMFSample* make_sample(const uint8_t* data, uint32_t size, int64_t pts_100ns)
{
    IMFSample* sample = nullptr;
    IMFMediaBuffer* buf = nullptr;
    if (FAILED(MFCreateSample(&sample))) return nullptr;
    if (FAILED(MFCreateMemoryBuffer(size, &buf))) { sample->Release(); return nullptr; }
    BYTE* p = nullptr; DWORD maxlen = 0, cur = 0;
    if (SUCCEEDED(buf->Lock(&p, &maxlen, &cur))) {
        memcpy(p, data, size);
        buf->Unlock();
        buf->SetCurrentLength(size);
        sample->AddBuffer(buf);
        sample->SetSampleTime(pts_100ns);
    }
    buf->Release();
    return sample;
}

/* (Re)negotiate the output type. Called at open and again whenever the MFT
 * reports a stream change, which it does once it has seen the SPS and knows the
 * real picture size. */
bool set_output_nv12(Slot* s)
{
    for (DWORD i = 0; ; i++) {
        IMFMediaType* t = nullptr;
        HRESULT hr = s->mft->GetOutputAvailableType(0, i, &t);
        if (hr == MF_E_NO_MORE_TYPES || FAILED(hr)) return false;
        GUID sub{};
        t->GetGUID(MF_MT_SUBTYPE, &sub);
        if (sub == MFVideoFormat_NV12) {
            hr = s->mft->SetOutputType(0, t, 0);
            if (SUCCEEDED(hr)) {
                UINT32 w = 0, h = 0;
                MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &w, &h);
                if (w && h) { s->out_w = (int)w; s->out_h = (int)h; }
                t->Release();
                return true;
            }
        }
        t->Release();
    }
}

/* Pull every frame the MFT is willing to give us right now. */
void drain_output(Slot* s, int64_t pts)
{
    for (;;) {
        MFT_OUTPUT_DATA_BUFFER out{};
        DWORD status = 0;
        MFT_OUTPUT_STREAM_INFO si{};
        s->mft->GetOutputStreamInfo(0, &si);

        IMFSample* sample = nullptr;
        /* When the MFT does not allocate its own samples we must provide one. */
        const bool provides =
            (si.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                           MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        if (!provides) {
            if (FAILED(MFCreateSample(&sample))) return;
            IMFMediaBuffer* b = nullptr;
            if (FAILED(MFCreateAlignedMemoryBuffer(si.cbSize ? si.cbSize : (DWORD)frame_bytes(s->out_w, s->out_h),
                                                   MF_16_BYTE_ALIGNMENT, &b))) {
                sample->Release(); return;
            }
            sample->AddBuffer(b);
            b->Release();
            out.pSample = sample;
        }

        HRESULT hr = s->mft->ProcessOutput(0, 1, &out, &status);
        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) {
            if (out.pSample) out.pSample->Release();
            return;
        }
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
            if (out.pSample) out.pSample->Release();
            if (!set_output_nv12(s)) return;
            continue;                       /* try again with the new type */
        }
        if (FAILED(hr) || !out.pSample) {
            if (out.pSample) out.pSample->Release();
            return;
        }

        IMFMediaBuffer* buf = nullptr;
        if (SUCCEEDED(out.pSample->ConvertToContiguousBuffer(&buf)) && buf) {
            IMF2DBuffer* b2d = nullptr;
            BYTE* scan = nullptr; LONG pitch = 0;
            if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&b2d))) && b2d) {
                if (SUCCEEDED(b2d->Lock2D(&scan, &pitch))) {
                    push_frame(s, scan, (int)pitch, s->out_w, s->out_h, pts);
                    b2d->Unlock2D();
                    s->produced++;
                }
                b2d->Release();
            } else {
                BYTE* p = nullptr; DWORD ml = 0, cl = 0;
                if (SUCCEEDED(buf->Lock(&p, &ml, &cl))) {
                    push_frame(s, p, s->out_w, s->out_w, s->out_h, pts);
                    buf->Unlock();
                    s->produced++;
                }
            }
            buf->Release();
        }
        out.pSample->Release();
        if (out.pEvents) out.pEvents->Release();
    }
}

/* calypso_film.dll; null on Windows and in a Wine without it. */
typedef int (*FilmCall)(int, film_call*);
FilmCall film_lib()
{
    static bool asked = false; static FilmCall f = nullptr;
    if (asked) return f;
    asked = true;
    const HMODULE nt = GetModuleHandleA("ntdll.dll");
    if (!nt || !GetProcAddress(nt, "wine_get_version")) return nullptr;
    const HMODULE l = LoadLibraryA("calypso_film.dll");
    f = l ? (FilmCall)(void*)GetProcAddress(l, "calypso_film") : nullptr;
    if (!f) fprintf(stderr, "[vdec] calypso_film.dll is not here (%lu)\n", GetLastError());
    return f;
}

bool room(uint8_t** p, uint32_t* cap, uint32_t need)
{
    if (*cap >= need) return true;
    free(*p); *p = (uint8_t*)calloc(need, 1); *cap = *p ? need : 0;
    return *p != nullptr;
}

bool film_open(Slot* s)
{
    const FilmCall call = film_lib(); if (!call) return false;
    if (!room(&s->pic, &s->pic_cap, (uint32_t)frame_bytes(s->w, s->h)) || !call(FILM_OPEN, &s->film)) { s->film.film = 0; fprintf(stderr, "[vdec] FFmpeg of the Linux package is not to be had\n"); return false; }
    fprintf(stderr, "[vdec] H.264 by the Linux package's FFmpeg (libavcodec %d.%d), %dx%d\n", s->film.version >> 16, s->film.version >> 8 & 255, s->w, s->h);
    return true;
}

/* One access unit in, every picture out that there is. The title's memory is given out page by page when it is touched, which only
 * Windows code may do here: the other half gets a copy. */
void film_feed(Slot* s, const uint8_t* data, uint32_t size, int64_t pts)
{
    const FilmCall call = film_lib();
    if (!room(&s->au, &s->au_cap, size)) return;
    memcpy(s->au, data, size); s->film.data = s->au; s->film.size = size; call(FILM_FEED, &s->film);
    for (int tries = 0; tries < 32; tries++) {
        s->film.to = s->pic; s->film.room = s->pic_cap;
        if (call(FILM_TAKE, &s->film)) { s->out_w = s->film.w; s->out_h = s->film.h; if (push_frame(s, s->pic, s->film.w, s->film.w, s->film.h, pts)) s->produced++; }
        else if (s->film.w <= 0 || (uint32_t)frame_bytes(s->film.w, s->film.h) <= s->pic_cap || !room(&s->pic, &s->pic_cap, (uint32_t)frame_bytes(s->film.w, s->film.h))) return;
    }
}

/* One black NV12 picture. */
void push_black(Slot* s, int64_t pts)
{
    static uint8_t* px = nullptr; static int have = 0; const int n = frame_bytes(s->w, s->h);
    if (have < n) { free(px); px = (uint8_t*)malloc((size_t)n); have = px ? n : 0; }
    if (!px) return;
    memset(px, 16, (size_t)s->w * s->h); memset(px + (size_t)s->w * s->h, 128, (size_t)(n - s->w * s->h));
    if (push_frame(s, px, s->w, s->w, s->h, pts)) s->produced++;
}

/* The slot works on without a decoder. Returns 0, as an open that failed: who asks whether films can be seen
 * (tm_prepare.cpp) is told the truth. */
int without_decoder(Slot* s)
{
    if (s->mft) { s->mft->Release(); s->mft = nullptr; }
    if (s->film.film) { film_lib()(FILM_CLOSE, &s->film); s->film.film = 0; }
    s->open = s->black = 1; fprintf(stderr, "[vdec] films are black on this PC: only their sound\n"); return 0;
}

}  // namespace

extern "C" int tm_vdec_pending(int slot);
extern "C" int tm_vdec_open(int slot, int width, int height)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    Slot* s = &g_slot[slot];
    if (s->open) return !s->black;

    memset(s, 0, sizeof(*s));
    s->w = width  > 0 ? width  : 1280;
    s->h = height > 0 ? height : 720;
    s->out_w = s->w; s->out_h = s->h;

    const char* films = getenv("TM_FILMS");
    if (films && !strcmp(films, "black")) return without_decoder(s);
    if (film_open(s)) { s->open = 1; return 1; }
    if (!g_mf_started) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (!there_is_mf() || FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
            fprintf(stderr, "[vdec] MFStartup failed -- no H.264 decoder\n");
            return without_decoder(s);
        }
        g_mf_started = true;
    }

    HRESULT hr = CoCreateInstance(TM_CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&s->mft));
    if (FAILED(hr) || !s->mft) {
        fprintf(stderr, "[vdec] no H.264 decoder MFT (hr=0x%08lX)\n", (unsigned long)hr);
        return without_decoder(s);
    }

    /* Low-latency: the title drives playback itself and a reordering delay just
     * shows up as a stall at the start of the movie. */
    IMFAttributes* attr = nullptr;
    if (SUCCEEDED(s->mft->GetAttributes(&attr)) && attr) {
        attr->SetUINT32(MF_LOW_LATENCY, 1);
        attr->Release();
    }

    IMFMediaType* in = nullptr;
    if (FAILED(MFCreateMediaType(&in))) return without_decoder(s);
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    MFSetAttributeSize(in, MF_MT_FRAME_SIZE, (UINT32)s->w, (UINT32)s->h);
    MFSetAttributeRatio(in, MF_MT_FRAME_RATE, 30000, 1001);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    hr = s->mft->SetInputType(0, in, 0);
    in->Release();
    if (FAILED(hr)) {
        fprintf(stderr, "[vdec] SetInputType failed (hr=0x%08lX)\n", (unsigned long)hr);
        return without_decoder(s);
    }

    set_output_nv12(s);
    s->mft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
    s->mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    s->mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    s->open = 1;
    fprintf(stderr, "[vdec] H.264 MFT open, %dx%d\n", s->w, s->h);
    return 1;
}

extern "C" void tm_vdec_close(int slot)
{
    if (slot < 0 || slot >= MAX_SLOTS) return;
    Slot* s = &g_slot[slot];
    if (!s->open) return;
    if (s->mft) {
        s->mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        s->mft->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0);
        s->mft->Release();
    }
    if (s->film.film) film_lib()(FILM_CLOSE, &s->film);
    free(s->au); free(s->pic);
    for (int i = 0; i < RING; i++) free(s->ring[i].data);
    fprintf(stderr, "[vdec] close: fed %lld AUs, produced %lld frames\n", s->fed, s->produced);
    memset(s, 0, sizeof(*s));
}

/* Feed one access unit. Returns the number of frames now waiting. */
extern "C" int tm_vdec_feed(int slot, const uint8_t* data, uint32_t size, int64_t pts)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    Slot* s = &g_slot[slot];
    if (!s->open || !data || !size) return 0;
    if (s->black) { s->fed++; push_black(s, pts); return tm_vdec_pending(slot); }
    if (s->film.film) {
        s->fed++; film_feed(s, data, size, pts);
        if (!s->produced && s->fed >= 60) { fprintf(stderr, "[vdec] FFmpeg gives no pictures\n"); without_decoder(s); push_black(s, pts); }
        return tm_vdec_pending(slot);
    }
    if (!s->mft) return 0;

    IMFSample* sample = make_sample(data, size, pts);
    if (!sample) return 0;
    HRESULT hr = s->mft->ProcessInput(0, sample, 0);
    sample->Release();
    if (hr == MF_E_NOTACCEPTING) {
        drain_output(s, pts);
        sample = make_sample(data, size, pts);
        if (sample) { s->mft->ProcessInput(0, sample, 0); sample->Release(); }
    }
    s->fed++;
    drain_output(s, pts);
    if (!s->produced && s->fed >= 60) {      /* two seconds of film and nothing to see: Wine has the decoder's name, not what it needs behind it */
        fprintf(stderr, "[vdec] the decoder gives no pictures\n"); without_decoder(s); push_black(s, pts);
    }
    return (s->head - s->tail + RING) % RING;
}

/* Hand back the oldest decoded frame without removing it. */
extern "C" int tm_vdec_peek(int slot, const uint8_t** nv12, int* w, int* h, int64_t* pts)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    Slot* s = &g_slot[slot];
    if (!s->open || s->head == s->tail) return 0;
    Frame* f = &s->ring[s->tail];
    if (nv12) *nv12 = f->data;
    if (w) *w = f->w;
    if (h) *h = f->h;
    if (pts) *pts = f->pts;
    return 1;
}

extern "C" void tm_vdec_pop(int slot)
{
    if (slot < 0 || slot >= MAX_SLOTS) return;
    Slot* s = &g_slot[slot];
    if (!s->open || s->head == s->tail) return;
    s->ring[s->tail].valid = 0;
    s->tail = (s->tail + 1) % RING;
}

extern "C" int tm_vdec_pending(int slot)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    Slot* s = &g_slot[slot];
    return s->open ? (s->head - s->tail + RING) % RING : 0;
}

/* ---------------------------------------------------------------------------------------------
 * AC-3 for cellAdec. The title's movies carry three Dolby Digital 5.1 tracks (48 kHz, 448 kbit/s);
 * our own decoder (tm_ac3.cpp) turns each access unit into 1536 samples a channel, on every PC the
 * same. TM_AC3=windows takes Windows' decoder ("Microsoft Dolby Digital Plus Decoder MFT") as until
 * 2026-12-22; new installations of Windows 11 come without it. With no decoder tm_adec_open returns
 * 0 and the caller hands the title silence of the right length, so the movie still plays.
 * ------------------------------------------------------------------------------------------- */
DEFINE_GUID(TM_CLSID_DolbyDigitalPlusDecMFT,
            0x0c0ea61d, 0x74fb, 0x449b, 0x8c, 0xa4, 0x1d, 0xdf, 0x1b, 0xa9, 0xaa, 0x47);
DEFINE_GUID(TM_MFAudioFormat_Dolby_AC3,
            0xe06d802c, 0xdb46, 0x11cf, 0xb4, 0xd1, 0x00, 0x80, 0x5f, 0x6c, 0xbb, 0xea);

namespace {
struct ASlot {
    int           open;
    TmAc3*        own;           /* our decoder; then nothing of the rest is used but the counters */
    unsigned      dropped;       /* access units it could not decode */
    IMFTransform* mft;
    int           ch;            /* channels of the output type */
    int           is_float;
    int           provides;      /* the MFT allocates its own output samples */
    DWORD         out_bytes;
    float*        fifo;          /* decoded, six channels interleaved (L C R Ls Rs LFE, the PS3's order) */
    int           fifo_frames, fifo_cap;
    long long     fed, frames_out;
};
ASlot g_aslot[MAX_SLOTS];

bool adec_pick_output(ASlot* a)
{
    int best = -1, best_score = 0, best_ch = 0, best_float = 0;
    for (DWORD i = 0; ; i++) {
        IMFMediaType* t = nullptr;
        if (FAILED(a->mft->GetOutputAvailableType(0, i, &t)) || !t) break;
        GUID sub = {}; UINT32 ch = 0, bits = 0;
        t->GetGUID(MF_MT_SUBTYPE, &sub);
        t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch);
        t->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        const int fl = IsEqualGUID(sub, MFAudioFormat_Float) ? 1 : 0;
        const int pcm16 = IsEqualGUID(sub, MFAudioFormat_PCM) && bits == 16;
        int score = 0;
        if (fl || pcm16) score = (ch == 6 ? 4 : ch == 2 ? 2 : 1) * 2 + fl;
        if (score > best_score) { best_score = score; best = (int)i; best_ch = (int)ch; best_float = fl; }
        t->Release();
    }
    if (best < 0) return false;
    IMFMediaType* t = nullptr;
    if (FAILED(a->mft->GetOutputAvailableType(0, (DWORD)best, &t)) || !t) return false;
    const HRESULT hr = a->mft->SetOutputType(0, t, 0);
    t->Release();
    if (FAILED(hr)) return false;
    a->ch = best_ch; a->is_float = best_float;
    MFT_OUTPUT_STREAM_INFO info = {};
    a->mft->GetOutputStreamInfo(0, &info);
    a->provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) ? 1 : 0;
    a->out_bytes = info.cbSize ? info.cbSize : 1536u * 8u * 4u;
    return true;
}

void adec_push(ASlot* a, const BYTE* p, DWORD bytes)
{
    const int bps = a->is_float ? 4 : 2;
    const int frames = (int)(bytes / (DWORD)(bps * a->ch));
    if (a->fifo_frames + frames > a->fifo_cap) {
        const int cap = (a->fifo_frames + frames) * 2 + 4096;
        float* n = (float*)realloc(a->fifo, (size_t)cap * 6u * sizeof(float));
        if (!n) return;
        a->fifo = n; a->fifo_cap = cap;
    }
    float* dst = a->fifo + (size_t)a->fifo_frames * 6u;
    for (int f = 0; f < frames; f++, dst += 6) {
        float v[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for (int c = 0; c < a->ch && c < 8; c++) {
            const BYTE* q = p + (size_t)(f * a->ch + c) * (size_t)bps;
            if (a->is_float) memcpy(&v[c], q, 4);
            else { short sv; memcpy(&sv, q, 2); v[c] = (float)sv * (1.0f / 32768.0f); }
        }
        /* Windows gives L R C LFE Ls Rs; the PS3's decoder, and so the title, has L C R Ls Rs LFE. Handed on as it came, the
         * voices (centre) were in the right speaker only (2026-12-22). */
        dst[1] = dst[3] = dst[4] = dst[5] = 0.0f;
        if (a->ch == 1) dst[0] = dst[2] = v[0];
        else { dst[0] = v[0]; dst[2] = v[1]; }
        if (a->ch >= 6) { dst[1] = v[2]; dst[3] = v[4]; dst[4] = v[5]; dst[5] = v[3]; }
    }
    a->fifo_frames += frames;
}
}  // namespace

extern "C" int tm_adec_open(int slot)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    ASlot* a = &g_aslot[slot];
    if (a->open) return 1;
    memset(a, 0, sizeof(*a));
    { const char* e = getenv("TM_AC3");
      if (!(e && (e[0] == 'w' || e[0] == '0')) && (a->own = tm_ac3_new()) != nullptr) {
          a->open = 1;
          fprintf(stderr, "[adec] film sound: our own decoder\n");
          return 1;
      } }
    if (!g_mf_started) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (!there_is_mf() || FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return 0;
        g_mf_started = true;
    }
    HRESULT hr = CoCreateInstance(TM_CLSID_DolbyDigitalPlusDecMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&a->mft));
    if (FAILED(hr) || !a->mft) {
        fprintf(stderr, "[adec] this Windows has no Dolby Digital decoder (hr=0x%08lX): the movies play without sound\n", (unsigned long)hr);
        a->mft = nullptr;
        return 0;
    }
    /* Windows' decoder starts in RF mode, made for old television sets: 11 dB louder than the film and pressed together by a
     * limiter. In line mode every channel comes out as it is on the disc. */
    IMFAttributes* mode = nullptr;
    if (SUCCEEDED(a->mft->GetAttributes(&mode)) && mode) { mode->SetUINT32(CODECAPI_AVDecDDOperationalMode, eAVDecDDOperationalMode_LINE); mode->Release(); }
    IMFMediaType* in = nullptr;
    if (FAILED(MFCreateMediaType(&in))) { a->mft->Release(); a->mft = nullptr; return 0; }
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    in->SetGUID(MF_MT_SUBTYPE, TM_MFAudioFormat_Dolby_AC3);
    in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 6);
    in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000);
    in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 56000);
    hr = a->mft->SetInputType(0, in, 0);
    in->Release();
    if (FAILED(hr) || !adec_pick_output(a)) {
        fprintf(stderr, "[adec] the Dolby Digital decoder did not take AC-3 5.1 at 48 kHz (hr=0x%08lX): the movies play without sound\n", (unsigned long)hr);
        a->mft->Release(); a->mft = nullptr;
        return 0;
    }
    a->mft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
    a->mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    a->mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    a->open = 1;
    fprintf(stderr, "[adec] Dolby Digital decoder open: %d channels out, %s\n", a->ch, a->is_float ? "float" : "16-bit");
    return 1;
}

extern "C" void tm_adec_close(int slot)
{
    if (slot < 0 || slot >= MAX_SLOTS) return;
    ASlot* a = &g_aslot[slot];
    if (a->open) fprintf(stderr, "[adec] close: %lld access units in, %lld sample frames out, %u damaged\n", a->fed, a->frames_out, a->dropped);
    tm_ac3_free(a->own);
    if (a->mft) { a->mft->Release(); a->mft = nullptr; }
    free(a->fifo);
    memset(a, 0, sizeof(*a));
}

/* One access unit in; up to max_frames sample frames out (six floats each). Returns how many
 * were written; fewer than asked (the decoder is still filling its pipeline) are right-aligned by
 * the caller with silence in front. */
extern "C" int tm_adec_decode(int slot, const uint8_t* au, uint32_t size, float* out, int max_frames)
{
    if (slot < 0 || slot >= MAX_SLOTS) return 0;
    ASlot* a = &g_aslot[slot];
    if (a->open && a->own) {
        if (!au || !size || max_frames < TM_AC3_SAMPLES) return 0;
        const int r = tm_ac3_decode(a->own, au, size, out);
        if (r != TM_AC3_GOOD && (a->dropped++ < 8 || !(a->dropped & 255)))
            fprintf(stderr, "[adec] access unit %lld (%u bytes) is %s: 32 ms of silence\n", a->fed, size,
                    r == TM_AC3_OTHER ? "not 48 kHz with 5.1 channels" : r == TM_AC3_NO_SYNC ? "no AC-3" : r == TM_AC3_SHORT ? "too short" : "damaged");
        a->fed++; a->frames_out += TM_AC3_SAMPLES;
        return TM_AC3_SAMPLES;
    }
    if (!a->open || !a->mft) return 0;
    if (au && size) {
        IMFSample* in = make_sample(au, size, (int64_t)a->fed * 320000);
        if (in) {
            const HRESULT hr = a->mft->ProcessInput(0, in, 0);
            in->Release();
            if (SUCCEEDED(hr)) a->fed++;
        }
    }
    for (int guard = 0; guard < 16; guard++) {
        MFT_OUTPUT_DATA_BUFFER ob = {};
        IMFSample* os = nullptr;
        if (!a->provides) {
            IMFMediaBuffer* mb = nullptr;
            if (FAILED(MFCreateSample(&os)) || FAILED(MFCreateMemoryBuffer(a->out_bytes, &mb))) { if (os) os->Release(); break; }
            os->AddBuffer(mb); mb->Release();
            ob.pSample = os;
        }
        DWORD status = 0;
        const HRESULT hr = a->mft->ProcessOutput(0, 1, &ob, &status);
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
            if (ob.pSample) ob.pSample->Release();
            if (!adec_pick_output(a)) break;
            continue;
        }
        if (FAILED(hr)) { if (ob.pSample) ob.pSample->Release(); break; }     /* NEED_MORE_INPUT, mostly */
        IMFMediaBuffer* mb = nullptr;
        if (ob.pSample && SUCCEEDED(ob.pSample->ConvertToContiguousBuffer(&mb)) && mb) {
            BYTE* p = nullptr; DWORD cur = 0;
            if (SUCCEEDED(mb->Lock(&p, nullptr, &cur))) { adec_push(a, p, cur); mb->Unlock(); }
            mb->Release();
        }
        if (ob.pSample) ob.pSample->Release();
        if (ob.pEvents) ob.pEvents->Release();
    }
    int n = a->fifo_frames < max_frames ? a->fifo_frames : max_frames;
    if (n > 0) {
        memcpy(out, a->fifo, (size_t)n * 6u * sizeof(float));
        a->fifo_frames -= n;
        memmove(a->fifo, a->fifo + (size_t)n * 6u, (size_t)a->fifo_frames * 6u * sizeof(float));
        a->frames_out += n;
    }
    return n;
}

#else   /* !_WIN32 */
extern "C" int  tm_adec_open(int) { return 0; }
extern "C" void tm_adec_close(int) {}
extern "C" int  tm_adec_decode(int, const uint8_t*, uint32_t, float*, int) { return 0; }

extern "C" int  tm_vdec_open(int, int, int) { return 0; }
extern "C" void tm_vdec_close(int) {}
extern "C" int  tm_vdec_feed(int, const uint8_t*, uint32_t, int64_t) { return 0; }
extern "C" int  tm_vdec_peek(int, const uint8_t**, int*, int*, int64_t*) { return 0; }
extern "C" void tm_vdec_pop(int) {}
extern "C" int  tm_vdec_pending(int) { return 0; }

#endif

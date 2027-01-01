/*
 * ps3recomp - cellAudio HLE implementation
 *
 * Real audio mixing and output. A background mixing thread reads audio data
 * from each active port's buffer in guest memory, mixes them, and outputs
 * to the host audio device.
 *
 * Backend selection:
 *   - Windows default: WASAPI (via mmdeviceapi)
 *   - Everywhere else / if PS3RECOMP_AUDIO_USE_SDL2 defined: SDL2 audio
 *
 * Define PS3RECOMP_AUDIO_USE_SDL2 to force SDL2 backend on Windows.
 */

#include "../../runtime/memory/vm.h"   /* vm_commit */
#include "cellAudio.h"
#include "voice_chat.h"
#include "audio_pace.h"
#include "audio_ring.h"
#include "audio_chain.h"
#include "audio_trace.h"
#include "../../runtime/ppu/ppu_memory.h"   /* vm_base, vm_read64, vm_write32 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <math.h>
#include "ps3emu/log_first.h"
#include "ps3emu/thread_name.h"

/* Event-queue push/lookup (runtime/syscalls/sys_event.c). Forward-declared
 * rather than including sys_event.h to avoid pulling PPU context/syscall
 * table types into the HLE audio module. */
extern int      sys_event_queue_push_by_id(uint32_t queue_id,
                                            uint64_t source, uint64_t data1,
                                            uint64_t data2,  uint64_t data3);
extern uint32_t sys_event_find_queue_by_key(uint64_t key);
extern uint32_t sys_event_queue_create_direct(uint64_t key, int32_t size);

/* ---------------------------------------------------------------------------
 * Backend selection
 * -----------------------------------------------------------------------*/

#if defined(PS3RECOMP_AUDIO_USE_SDL2)
  #define AUDIO_BACKEND_SDL2    1
  #define AUDIO_BACKEND_WASAPI  0
#elif defined(_WIN32)
  #define AUDIO_BACKEND_SDL2    0
  #define AUDIO_BACKEND_WASAPI  1
#else
  #define AUDIO_BACKEND_SDL2    1
  #define AUDIO_BACKEND_WASAPI  0
#endif

#if AUDIO_BACKEND_WASAPI
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <mmdeviceapi.h>
  #include <audioclient.h>
  #include <process.h>

  /* Define WASAPI COM GUIDs (avoids needing uuid.lib linkage for these) */
  #ifdef __cplusplus
    #define GUID_SECT
  #else
    #define GUID_SECT
  #endif
  #ifndef DEFINE_AUDIO_GUID
    #ifdef INITGUID
      #define DEFINE_AUDIO_GUID(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8) \
              const GUID name = { l, w1, w2, { b1, b2, b3, b4, b5, b6, b7, b8 } }
    #else
      #define DEFINE_AUDIO_GUID(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8) \
              const GUID name = { l, w1, w2, { b1, b2, b3, b4, b5, b6, b7, b8 } }
    #endif
  #endif
  DEFINE_AUDIO_GUID(ps3r_CLSID_MMDeviceEnumerator, 0xBCDE0395,0xE52F,0x467C,0x8E,0x3D,0xC4,0x57,0x92,0x91,0x69,0x2E);
  DEFINE_AUDIO_GUID(ps3r_IID_IMMDeviceEnumerator,  0xA95664D2,0x9614,0x4F35,0xA7,0x46,0xDE,0x8D,0xB6,0x36,0x17,0xE6);
  DEFINE_AUDIO_GUID(ps3r_IID_IAudioClient,         0x1CB9AD4C,0xDBFA,0x4c32,0xB1,0x78,0xC2,0xF5,0x68,0xA7,0x03,0xB2);
  DEFINE_AUDIO_GUID(ps3r_IID_IAudioRenderClient,   0xF294ACFC,0x3146,0x4483,0xA7,0xBF,0xAD,0xDC,0xA7,0xC2,0x60,0xE2);
  DEFINE_AUDIO_GUID(ps3r_IID_IMMNotificationClient,0x7991EEC9,0x7E89,0x4D85,0x83,0x90,0x6C,0x70,0x3C,0xEC,0x60,0xC0);
  DEFINE_AUDIO_GUID(ps3r_IID_IUnknown,             0x00000000,0x0000,0x0000,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46);

  /* Map to the names used in the code */
  #define IID_IMMDeviceEnumerator  ps3r_IID_IMMDeviceEnumerator
  #define CLSID_MMDeviceEnumerator ps3r_CLSID_MMDeviceEnumerator
  #define IID_IAudioClient         ps3r_IID_IAudioClient
  #define IID_IAudioRenderClient   ps3r_IID_IAudioRenderClient
#endif

#if AUDIO_BACKEND_SDL2
  #include <SDL2/SDL.h>
#endif

/* Portable threading */
#ifdef _WIN32
  #include <windows.h>
  typedef HANDLE thread_t;
  typedef CRITICAL_SECTION mutex_t;
  #define mutex_init(m)    InitializeCriticalSection(m)
  #define mutex_destroy(m) DeleteCriticalSection(m)
  #include "../../runtime/platform/ps3_lend.h"
  #define mutex_lock(m)    ps3_cs_enter((m), PS3_WAIT_AUDIO)      /* the reader does not wait for a thread of the game without a processor */
  #define mutex_unlock(m)  ps3_cs_leave(m)
#else
  #include <pthread.h>
  #include <unistd.h>
  #include <time.h>
  #include <errno.h>   /* EINTR from clock_nanosleep */
  typedef pthread_t thread_t;
  typedef pthread_mutex_t mutex_t;
  #define mutex_init(m)    pthread_mutex_init(m, NULL)
  #define mutex_destroy(m) pthread_mutex_destroy(m)
  #define mutex_lock(m)    pthread_mutex_lock(m)
  #define mutex_unlock(m)  pthread_mutex_unlock(m)
#endif

/* ---------------------------------------------------------------------------
 * Internal state
 * -----------------------------------------------------------------------*/

/* Per-port audio buffer allocated on the host side.
 * In a full emulator these would be in guest VM memory; here we allocate
 * host buffers and expose their addresses through portAddr/readIndexAddr. */
#define AUDIO_PORT_BUF_MAX  (CELL_AUDIO_BLOCK_32 * CELL_AUDIO_BLOCK_SAMPLES * CELL_AUDIO_PORT_8CH)

typedef struct {
    int                  in_use;
    int                  running;
    CellAudioPortParam   param;
    float*               buffer;        /* host audio buffer (float samples) */
    u32                  buf_size;       /* buffer size in bytes */
    u64                  read_index;     /* current read position (block index) */
    u64                  write_index;    /* where the game is writing */
    /* For address reporting to guest */
    u64                  port_addr;      /* guest-visible buffer address */
    u64                  read_idx_addr;  /* guest-visible read index address */
    /* the reader's view of the ring (audio_ring.h) */
    audio_ring_state     ring;
    u32                  ahead;          /* written blocks from the place of reading on, at the last look */
    int                  next;           /* AUDIO_NEXT_*: what the next pass does with this port */
    int                  last;           /* AUDIO_LAST_*: what was in the last block */
    u64                  late_since;     /* ns, 0: not waiting for a title that writes just ahead of the reader */
    u32                  missing;        /* blocks played without one of the title's since its last one with sound */
    int                  missing_in;     /* the A/B setting at the first of them */
    audio_conceal        conceal;
    int                  sides;          /* the title uses the side channels of 7.1 (6, 7) */
    audio_conceal        conceal_pair[4]; /* the same for more than two speakers, two channels at a time */
} AudioPortSlot;
enum { AUDIO_NEXT_TAKE, AUDIO_NEXT_HOLD, AUDIO_NEXT_MUTE };
enum { AUDIO_LAST_NOTHING, AUDIO_LAST_SILENCE, AUDIO_LAST_SOUND };   /* nothing: the title had not written it */

static int            s_audio_initialized = 0;
static AudioPortSlot  s_ports[CELL_AUDIO_PORT_MAX];

/* Event queue notification */
typedef struct {
    int  in_use;
    u64  key;
} AudioNotifySlot;
static AudioNotifySlot s_notify_queues[CELL_AUDIO_MAX_NOTIFY_EVENT_QUEUES];

/* Timestamp anchor for cellAudioGetPortTimestamp (microseconds, set at init) */
static u64            s_audio_start_us = 0;

/* Mixing thread */
static unsigned long long g_audio_dropped;   /* frames the device had no room for */
#ifdef _WIN32
static unsigned g_audio_late_waits, g_audio_late_saved; static double g_audio_late_ms;   /* AUDIO_RATE: waits for a block, of them it came, their time */
static unsigned g_audio_gap_hist[4];   /* AUDIO_RATE: ms between consecutive blocks: <1, 1-4, 4-7, 7+ */
#endif
static volatile int  s_mix_thread_running = 0;
static thread_t      s_mix_thread;
#ifndef _WIN32
/* Is s_mix_thread a thread that exists and has not been joined? The Win32
 * branch asks that of the HANDLE itself, which it nulls after closing;
 * pthread_t has no such value, so carry the flag. */
static int           s_mix_thread_live = 0;
#endif
static mutex_t       s_audio_mutex;

/* Output mix buffer (stereo, one block worth) */
static float s_mix_buffer[CELL_AUDIO_BLOCK_SAMPLES * 2];
/* The same block for a device with 6 or 8 speakers, in pairs: front, centre and LFE, back, side. That is the console's order
 * of a 7.1 port and Windows' order of 7.1; on 5.1 the third pair has all of the surround. Only mixed when such a device is
 * open: s_speakers is 6 or 8 then. The recordings and the black box have the stereo mix all the same. */
static float s_mix_pairs[4][CELL_AUDIO_BLOCK_SAMPLES * 2];
static int   s_speakers = 2;

/* The title's A/B setting (TM_AB): a switch that says "ab" is on in setting 1. */
static int audio_ab_setting(void)
{
#ifdef _WIN32
    extern int (*g_spu_ab_phase)(void);
    return g_spu_ab_phase && g_spu_ab_phase() ? 1 : 0;
#else
    return 0;
#endif
}
#ifdef _WIN32
/* Something that is on unless <name>=0. */
typedef struct { const char* name; int mode; } audio_switch;   /* mode 0: not read yet, 1 off, 2 on, 3 ab */
static int audio_switch_on(audio_switch* s)
{
    if (!s->mode) { const char* e = getenv(s->name); s->mode = !e ? 2 : !strcmp(e, "ab") ? 3 : atoi(e) ? 2 : 1; }
    return s->mode == 3 ? audio_ab_setting() : s->mode == 2;
}

static u64 audio_now_ns(void)
{
    static LARGE_INTEGER f; LARGE_INTEGER n;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    return (u64)((double)n.QuadPart * 1e9 / (double)f.QuadPart);
}

/* The mix thread does not write to a file or to the log itself: a busy disk can hold a write for longer than the 60 ms
 * the device has (the thread once stood still for 208 ms, probably in one). Its lines go through Windows' thread pool,
 * its files through audio_files_thread. */
static int s_leaving;   /* the program ends: nobody else will write it any more */
static DWORD WINAPI audio_say_it(void* line) { fputs((const char*)line, stderr); free(line); return 0; }
static void audio_say(const char* form, ...)
{
    char line[512]; va_list a;
    va_start(a, form); vsnprintf(line, sizeof line, form, a); va_end(a);
    char* const c = s_leaving ? NULL : _strdup(line);
    if (!c) fputs(line, stderr);
    else if (!QueueUserWorkItem(audio_say_it, c, WT_EXECUTEDEFAULT)) audio_say_it(c);
}
#else
#define audio_say(...) fprintf(stderr, __VA_ARGS__)
#endif

int g_audio_trace;   /* audio_trace.h */
#ifdef _WIN32
#define AT_RING 65536u
static audio_trace_rec* s_at; static volatile LONG64 s_at_put; static LONG64 s_at_got; static FILE* s_at_file;
static unsigned s_at_queued;   /* frames in the device before the block being taken */
void audio_trace_put(int kind, uint32_t a, uint32_t b)
{
    audio_trace_rec* r = &s_at[(uint64_t)(InterlockedIncrement64(&s_at_put) - 1) & (AT_RING - 1u)];
    LARGE_INTEGER q; ULONG64 c = 0;
    QueryPerformanceCounter(&q); QueryThreadCycleTime(GetCurrentThread(), &c);
    r->qpc = q.QuadPart; r->tsc = __rdtsc(); r->cycles = c; r->tid = GetCurrentThreadId();
    r->a = a; r->b = b; r->cpu = (uint16_t)GetCurrentProcessorNumber();
    MemoryBarrier();
    r->kind = (uint16_t)kind;
}
static void audio_trace_open(void)
{
    const char* e = getenv("AUDIO_TRACE"); LARGE_INTEGER f;
    if (!e || !*e || !(s_at = (audio_trace_rec*)calloc(AT_RING, sizeof *s_at)) || !(s_at_file = fopen(e, "wb"))) return;
    QueryPerformanceFrequency(&f);
    fwrite(&f.QuadPart, 8, 1, s_at_file);
    g_audio_trace = 1;
}
/* The mix thread, once a block: how busy the processors were. */
static void audio_trace_busy(void)
{
    static ULONGLONG t_busy; static FILETIME last[3]; static int setting;
    const ULONGLONG now = GetTickCount64(); const int ab = audio_ab_setting();
    if (now - t_busy >= 100 || ab != setting) {
        FILETIME t[3];
        setting = ab;
        if (GetSystemTimes(&t[0], &t[1], &t[2])) {
            #define AT_FT(x) (((ULONGLONG)(x).dwHighDateTime << 32) | (x).dwLowDateTime)
            const ULONGLONG idle = AT_FT(t[0]) - AT_FT(last[0]), all = AT_FT(t[1]) - AT_FT(last[1]) + AT_FT(t[2]) - AT_FT(last[2]);
            if (t_busy) audio_trace_put(AT_BUSY, (uint32_t)(all ? 1000u - idle * 1000u / all : 1000u), (uint32_t)ab);
            #undef AT_FT
            memcpy(last, t, sizeof last);
        }
        t_busy = now;
    }
}
static void audio_trace_write(void)
{
    for (; s_at_got < s_at_put; s_at_got++) {
        audio_trace_rec* r = &s_at[(uint64_t)s_at_got & (AT_RING - 1u)];
        if (!r->kind) break;
        fwrite(r, sizeof *r, 1, s_at_file);
        r->kind = 0;
    }
}

/* AUDIO_WAV=<file>: the final mix as raw f32le stereo 48 kHz (ffmpeg -f f32le -ar 48000 -ac 2 -i <file>). */
#define WAV_RING 2048u   /* blocks: 11 s */
static float* s_wav; static FILE* s_wav_file; static volatile LONG64 s_wav_put, s_wav_got;
static SRWLOCK s_files_lock = SRWLOCK_INIT;
static void audio_files_write(void)
{
    static int done;
    AcquireSRWLockExclusive(&s_files_lock);
    if (!done) {
        if (s_at_file) audio_trace_write();
        for (; s_wav_file && s_wav_got < s_wav_put; s_wav_got++)
            fwrite(s_wav + (size_t)(s_wav_got % WAV_RING) * CELL_AUDIO_BLOCK_SAMPLES * 2, sizeof(float), CELL_AUDIO_BLOCK_SAMPLES * 2, s_wav_file);
        done = s_leaving;
    }
    ReleaseSRWLockExclusive(&s_files_lock);
}
static unsigned __stdcall audio_files_thread(void* arg) { (void)arg; for (;;) { Sleep(50); audio_files_write(); } }
static void audio_files_open(void)
{
    const char* e = getenv("AUDIO_WAV"); HANDLE h;
    if (e && (s_wav = (float*)malloc((size_t)WAV_RING * CELL_AUDIO_BLOCK_SAMPLES * 2 * sizeof(float)))) s_wav_file = fopen(e, "wb");
    audio_trace_open();
    if ((s_wav_file || s_at_file) && (h = (HANDLE)_beginthreadex(NULL, 0, audio_files_thread, NULL, 0, NULL))) CloseHandle(h);
}
#endif

/* ---------------------------------------------------------------------------
 * Host audio output backend
 * -----------------------------------------------------------------------*/

#if AUDIO_BACKEND_SDL2

static SDL_AudioDeviceID s_sdl_audio_dev = 0;

static int audio_backend_init(void)
{
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
            printf("[cellAudio] SDL audio init failed: %s\n", SDL_GetError());
            return -1;
        }
    }

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq     = CELL_AUDIO_SAMPLE_RATE;
    want.format   = AUDIO_F32SYS;
    want.channels = 2;
    want.samples  = CELL_AUDIO_BLOCK_SAMPLES;
    want.callback = NULL; /* We'll use SDL_QueueAudio */

    s_sdl_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (s_sdl_audio_dev == 0) {
        printf("[cellAudio] SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        return -1;
    }

    SDL_PauseAudioDevice(s_sdl_audio_dev, 0); /* Start playback */
    return 0;
}

static void audio_backend_shutdown(void)
{
    if (s_sdl_audio_dev) {
        SDL_CloseAudioDevice(s_sdl_audio_dev);
        s_sdl_audio_dev = 0;
    }
}

static void audio_backend_submit(const float* stereo_samples, u32 num_samples)
{
    if (s_sdl_audio_dev) {
        SDL_QueueAudio(s_sdl_audio_dev, stereo_samples,
                       num_samples * 2 * sizeof(float));
    }
}

/* SDL queues without bound: keep about four blocks ahead of the device. */
static int audio_backend_room(void)
{
    if (!s_sdl_audio_dev) return -1;
    return SDL_GetQueuedAudioSize(s_sdl_audio_dev) / (2 * sizeof(float)) <
           CELL_AUDIO_BLOCK_SAMPLES * 4 ? CELL_AUDIO_BLOCK_SAMPLES : 0;
}

static void audio_backend_wait(void) { SDL_Delay(1); }

static u32 audio_backend_queued_samples(void)
{
    if (s_sdl_audio_dev) {
        return SDL_GetQueuedAudioSize(s_sdl_audio_dev) / (2 * sizeof(float));
    }
    return 0;
}

void cellAudio_open_early(void) {}

#endif /* AUDIO_BACKEND_SDL2 */

#if AUDIO_BACKEND_WASAPI

static IAudioClient*        s_wasapi_client = NULL;
static IAudioRenderClient*  s_wasapi_render = NULL;
static HANDLE               s_wasapi_event  = NULL;
static UINT32               s_wasapi_buf_frames = 0;
static IMMDeviceEnumerator* s_wasapi_devices = NULL;   /* stays: it carries the notification */
static volatile LONG        s_wasapi_moved = 0;        /* Windows has named a default device since the opener looked last */
static ULONGLONG            s_wasapi_next = 0;         /* not asked again before this time */
static unsigned             s_wasapi_tries = 0;        /* since a device played for a second */
static HRESULT              s_wasapi_error = S_OK;     /* the last one in the log */
static UINT32               s_wasapi_period = 480;     /* frames the device takes at a time */
static UINT32               s_wasapi_level = 0;        /* what it had left at the last look, and what it was given since */
static u64                  s_wasapi_took = 0;         /* when it was last seen to have taken something (ns) */
static u64                  s_wasapi_soonest = 0;      /* the shortest time between two of these lately (ns) */
static u64                  s_wasapi_end;              /* when it will have played what it was given (ns) */
static u64                  s_dry_ns;                  /* it had nothing left before the last block came, for so long at least */

/* Windows can take half a minute to open a device while the PC has no processor to spare, 10 s for a headset that was asleep, and all
 * that time the title would hear nothing of its clock. So a thread of its own opens and closes them; the mixing thread asks, and takes
 * what is ready. */
typedef struct { IAudioClient* client; IAudioRenderClient* render; HANDLE event; UINT32 frames, period; int speakers; HRESULT hr; const char* what; ULONGLONG took; WCHAR id[96]; } wasapi_dev;
enum { OPENER_IDLE, OPENER_BUSY, OPENER_READY };
enum { ASK_OPEN,         /* no device plays: close s_old, open Windows' default one */
       ASK_MOVE,         /* one plays: open the default one beside it, if that is another one (s_new.hr is S_FALSE if not) */
       ASK_CLOSE };      /* s_old has been replaced: let it play what it still has, close it */
static volatile LONG        s_opener = OPENER_IDLE;    /* IDLE, READY: s_new, s_old and s_ask belong to who asks, BUSY: to the thread */
static int                  s_ask;
static HANDLE               s_opener_go = NULL, s_opener_done = NULL;
static wasapi_dev           s_new, s_old;              /* what it opened; what it closes */
static wasapi_dev           s_gone;                    /* let go; the next s_old */
static WCHAR                s_wasapi_id[96];           /* the device that plays */

/* Windows tells when its default device changes, sometimes more than once and late; audio_backend_room() then has the opener look. */
static HRESULT STDMETHODCALLTYPE notify_query(IMMNotificationClient* t, REFIID iid, void** out)
{
    const int mine = !memcmp(iid, &ps3r_IID_IMMNotificationClient, sizeof(IID)) || !memcmp(iid, &ps3r_IID_IUnknown, sizeof(IID));
    *out = mine ? t : NULL;
    return mine ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE notify_ref(IMMNotificationClient* t) { (void)t; return 1; }
static HRESULT STDMETHODCALLTYPE notify_state(IMMNotificationClient* t, LPCWSTR id, DWORD state) { (void)t; (void)id; (void)state; return S_OK; }
static HRESULT STDMETHODCALLTYPE notify_device(IMMNotificationClient* t, LPCWSTR id) { (void)t; (void)id; return S_OK; }
static HRESULT STDMETHODCALLTYPE notify_default(IMMNotificationClient* t, EDataFlow flow, ERole role, LPCWSTR id)
{
    (void)t; (void)id;
    if (flow == eRender && role == eConsole) InterlockedExchange(&s_wasapi_moved, 1);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE notify_property(IMMNotificationClient* t, LPCWSTR id, const PROPERTYKEY key) { (void)t; (void)id; (void)key; return S_OK; }
static IMMNotificationClientVtbl s_notify_vtbl = { notify_query, notify_ref, notify_ref, notify_state, notify_device, notify_device, notify_default, notify_property };
static IMMNotificationClient     s_notify = { &s_notify_vtbl };

static void wasapi_close(wasapi_dev* d)
{
    if (d->client) d->client->lpVtbl->Stop(d->client);
    if (d->render) d->render->lpVtbl->Release(d->render);
    if (d->client) d->client->lpVtbl->Release(d->client);
    if (d->event)  CloseHandle(d->event);
    memset(d, 0, sizeof *d);
}

static void wasapi_failed(wasapi_dev* d, const char* what, HRESULT hr) { wasapi_close(d); d->what = what; d->hr = hr; }

#define NO_DEVICE ((HRESULT)0x80070490L)      /* HRESULT_FROM_WIN32(ERROR_NOT_FOUND) */

/* Anything but "there is no device": Windows' sound service may have been started anew, and tells an old enumerator nothing any more. */
static void wasapi_forget_devices(HRESULT hr)
{
    if (hr == NO_DEVICE || !s_wasapi_devices) return;
    s_wasapi_devices->lpVtbl->UnregisterEndpointNotificationCallback(s_wasapi_devices, &s_notify);
    s_wasapi_devices->lpVtbl->Release(s_wasapi_devices);
    s_wasapi_devices = NULL;
}

/* So many frames at least in the queue of a device that is new: silence. An empty one would pull the next 60 ms out of the title in
 * one go, before it has mixed them. */
static HRESULT wasapi_fill(IAudioClient* client, IAudioRenderClient* render, UINT32 frames)
{
    UINT32 padding = 0; BYTE* silence = NULL;
    HRESULT hr = client->lpVtbl->GetCurrentPadding(client, &padding);
    if (FAILED(hr) || padding >= frames) return hr;
    hr = render->lpVtbl->GetBuffer(render, frames - padding, &silence);
    return FAILED(hr) ? hr : render->lpVtbl->ReleaseBuffer(render, frames - padding, AUDCLNT_BUFFERFLAGS_SILENT);
}

/* Windows' default device; S_FALSE and nothing opened if that is the one called `playing`. */
static void wasapi_open(wasapi_dev* d, const WCHAR* playing)      /* the opener's thread only */
{
    HRESULT hr;
    memset(d, 0, sizeof *d);

    if (!s_wasapi_devices) {
        hr = CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL,
                              &IID_IMMDeviceEnumerator, (void**)&s_wasapi_devices);
        if (FAILED(hr)) { s_wasapi_devices = NULL; wasapi_failed(d, "device enumerator", hr); return; }
        s_wasapi_devices->lpVtbl->RegisterEndpointNotificationCallback(s_wasapi_devices, &s_notify);
    }

    IMMDevice* device = NULL;
    hr = s_wasapi_devices->lpVtbl->GetDefaultAudioEndpoint(s_wasapi_devices, eRender,
                                                      eConsole, &device);
    if (FAILED(hr)) { wasapi_forget_devices(hr); wasapi_failed(d, "no default device", hr); return; }
    { LPWSTR id = NULL;
      if (SUCCEEDED(device->lpVtbl->GetId(device, &id)) && id) { lstrcpynW(d->id, id, (int)(sizeof d->id / sizeof *d->id)); CoTaskMemFree(id); } }
    if (playing && d->id[0] && !lstrcmpW(d->id, playing)) { device->lpVtbl->Release(device); d->hr = S_FALSE; return; }

    hr = device->lpVtbl->Activate(device, &IID_IAudioClient, CLSCTX_ALL,
                                   NULL, (void**)&d->client);
    device->lpVtbl->Release(device);
    if (FAILED(hr)) { d->client = NULL; wasapi_forget_devices(hr); wasapi_failed(d, "Activate", hr); return; }

    /* As many speakers as the device has: 5.1 and 7.1 get the title's channels as they are, everything else the stereo
     * mix. AUDIO_SPEAKERS=2 (6, 8): that many whatever the device has; Windows converts. */
    WAVEFORMATEXTENSIBLE format;
    #define wfx (format.Format)
    int speakers = 2; DWORD mask = 0x3F;                     /* 5.1 with its surround behind; 0x60F: at the sides */
    { WAVEFORMATEX* own = NULL;
      if (SUCCEEDED(d->client->lpVtbl->GetMixFormat(d->client, &own)) && own) {
          speakers = own->nChannels >= 8 ? 8 : own->nChannels >= 6 ? 6 : 2;
          if (own->wFormatTag == WAVE_FORMAT_EXTENSIBLE && own->cbSize >= 22 && (((WAVEFORMATEXTENSIBLE*)own)->dwChannelMask & 0x600)) mask = 0x60F;
          CoTaskMemFree(own);
      }
      const char* e = getenv("AUDIO_SPEAKERS"); const int n = e ? atoi(e) : 0; if (n == 2 || n == 6 || n == 8) speakers = n; }
speakers_again:
    memset(&format, 0, sizeof format);
    wfx.wFormatTag      = speakers > 2 ? WAVE_FORMAT_EXTENSIBLE : WAVE_FORMAT_IEEE_FLOAT;
    wfx.nChannels       = (WORD)speakers;
    wfx.nSamplesPerSec  = CELL_AUDIO_SAMPLE_RATE;
    wfx.wBitsPerSample  = 32;
    wfx.nBlockAlign     = wfx.nChannels * (wfx.wBitsPerSample / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize          = speakers > 2 ? 22 : 0;
    if (speakers > 2) {
        static const GUID ieee_float = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
        format.Samples.wValidBitsPerSample = 32; format.dwChannelMask = speakers == 8 ? 0x63F : mask; format.SubFormat = ieee_float;
    }

    /* Event-driven, 60 ms by default (PS3_AUDIO_BUF_MS). The old 20 ms ran
     * dry whenever the mixing thread lost the CPU for a moment -- with every
     * core busy running SPU/PPU code that was often, and each time is an
     * audible stutter (Bink cutscenes most of all). */
    REFERENCE_TIME buf_duration = 600000; /* 60 ms in 100 ns units */
    { const char* e = getenv("PS3_AUDIO_BUF_MS"); const int ms = e ? atoi(e) : 0;
      if (ms >= 10 && ms <= 500) buf_duration = (REFERENCE_TIME)ms * 10000; }
    REFERENCE_TIME period = 0;   /* 10 ms nearly everywhere. A queue of less than three of them has nothing to spare when one is taken. */
    if (FAILED(d->client->lpVtbl->GetDevicePeriod(d->client, &period, NULL)) || period <= 0) period = 100000;
    if (buf_duration < 3 * period) buf_duration = 3 * period;
    if (!d->event) d->event = CreateEventW(NULL, FALSE, FALSE, NULL);

    /* Shared mode only takes the device's own mix format unless the stream
     * asks the audio engine to convert: on a device not running 48 kHz stereo
     * float (a 44.1 kHz or 5.1 output) Initialize failed with
     * AUDCLNT_E_UNSUPPORTED_FORMAT and every title ran silent. */
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM      0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif
    const DWORD convert = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    hr = d->client->lpVtbl->Initialize(
        d->client,
        AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK | convert,
        buf_duration, 0, &wfx, NULL);

    if (FAILED(hr)) {
        /* Fallback: try without event callback */
        hr = d->client->lpVtbl->Initialize(
            d->client,
            AUDCLNT_SHAREMODE_SHARED,
            convert, buf_duration, 0, &wfx, NULL);
        if (FAILED(hr) && speakers > 2) { speakers = 2; goto speakers_again; }
        if (FAILED(hr)) { wasapi_failed(d, "Initialize", hr); return; }
        CloseHandle(d->event);
        d->event = NULL;
    } else {
        d->client->lpVtbl->SetEventHandle(d->client, d->event);
    }
    #undef wfx
    d->speakers = speakers;

    d->client->lpVtbl->GetBufferSize(d->client, &d->frames);
    d->period = (UINT32)(period * CELL_AUDIO_SAMPLE_RATE / 10000000);
    if (d->period > d->frames / 2) d->period = d->frames / 2;

    hr = d->client->lpVtbl->GetService(
        d->client, &IID_IAudioRenderClient, (void**)&d->render);
    if (FAILED(hr)) { d->render = NULL; wasapi_failed(d, "render client", hr); return; }

    wasapi_fill(d->client, d->render, d->frames);
    d->client->lpVtbl->Start(d->client);
}

/* A device that was replaced still has the last 60 ms: they are heard while the new one plays the silence it starts with. */
static void wasapi_play_out(wasapi_dev* d)
{
    UINT32 padding = 0;
    for (int i = 0; d->client && i < 30 && SUCCEEDED(d->client->lpVtbl->GetCurrentPadding(d->client, &padding)) && padding; i++) Sleep(10);
    if (d->client) Sleep(d->period * 1000 / CELL_AUDIO_SAMPLE_RATE + 1);      /* what it took last */
    wasapi_close(d);
}

static unsigned __stdcall wasapi_opener(void* arg)      /* stays as long as the program: what it opened lives in its COM apartment */
{
    (void)arg;
    ps3_thread_name("audio device");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    for (;;) {
        WaitForSingleObject(s_opener_go, INFINITE);
        const ULONGLONG from = GetTickCount64();
        const int close = s_ask == ASK_CLOSE;
        if (close) wasapi_play_out(&s_old);
        else {
            wasapi_close(&s_old);
            if (FAILED(com) && com != RPC_E_CHANGED_MODE) wasapi_failed(&s_new, "CoInitializeEx", com);
            else wasapi_open(&s_new, s_ask == ASK_MOVE ? s_wasapi_id : NULL);
            s_new.took = GetTickCount64() - from;
        }
        InterlockedExchange(&s_opener, close ? OPENER_IDLE : OPENER_READY);
        SetEvent(s_opener_done);
    }
}

/* This device gets nothing any more. The opener closes it the next time it is asked for something. */
static void audio_backend_let_go(void)
{
    if (!s_wasapi_client) return;      /* so s_gone is empty: it was handed on when this one was taken */
    s_gone.client = s_wasapi_client; s_gone.render = s_wasapi_render; s_gone.event = s_wasapi_event; s_gone.period = s_wasapi_period;
    s_wasapi_client = NULL; s_wasapi_render = NULL; s_wasapi_event = NULL;
}

/* A task for the opener, which is idle. 0: there is no such thread. */
static int audio_backend_ask(int what)
{
    if (!s_opener_go) {
        if (!s_opener_done) s_opener_done = CreateEventW(NULL, FALSE, FALSE, NULL);
        const HANDLE go = CreateEventW(NULL, FALSE, FALSE, NULL);
        s_opener_go = go;
        const HANDLE thread = go && s_opener_done ? (HANDLE)_beginthreadex(NULL, 0, wasapi_opener, NULL, 0, NULL) : NULL;
        if (!thread) {
            if (go) CloseHandle(go);
            s_opener_go = NULL;
            return 0;
        }
        CloseHandle(thread);
    }
    s_ask = what;
    s_old = s_gone; memset(&s_gone, 0, sizeof s_gone);
    if (what != ASK_CLOSE) InterlockedExchange(&s_wasapi_moved, 0);
    ResetEvent(s_opener_done);
    InterlockedExchange(&s_opener, OPENER_BUSY);
    SetEvent(s_opener_go);
    return 1;
}

/* The log gets each reason once, not every second. */
static int audio_backend_failed(const char* what, HRESULT hr)
{
    if (hr != s_wasapi_error)
        audio_say("[cellAudio] no sound: %s 0x%08lX; tried again until there is a device\n", what, (unsigned long)hr);
    s_wasapi_error = hr;
    if (s_wasapi_client && s_wasapi_tries < 20) s_wasapi_next = 0;      /* it played: the next one at once */
    audio_backend_let_go();
    return -1;
}

/* What the opener has ready plays from here on: 0 = open, silence in its queue; 1 = nothing new, the device that plays goes on;
 * -1 = it failed and none plays. */
static int audio_backend_take(void)
{
    const int moves = s_wasapi_client != NULL;
    InterlockedExchange(&s_opener, OPENER_IDLE);
    if (s_new.hr == S_FALSE) return moves ? 1 : -1;                      /* the default one is the one that plays (or has just gone) */
    if (moves && FAILED(s_new.hr)) {                                     /* it stays where it is; tried again in a second */
        static HRESULT said; if (said != s_new.hr) audio_say("[cellAudio] Windows' new default device cannot be opened: %s 0x%08lX\n", s_new.what, (unsigned long)s_new.hr);
        said = s_new.hr;
        InterlockedExchange(&s_wasapi_moved, 1);
        return 1;
    }
    if (FAILED(s_new.hr)) return audio_backend_failed(s_new.what, s_new.hr);
    UINT32 left = s_new.frames;      /* so much silence before the first sound: as long as the device before it still plays */
    if (moves && (FAILED(s_wasapi_client->lpVtbl->GetCurrentPadding(s_wasapi_client, &left)) || left > s_new.frames)) left = s_new.frames;
    audio_backend_let_go();
    s_wasapi_event = s_new.event; s_wasapi_render = s_new.render; s_wasapi_buf_frames = s_new.frames; s_wasapi_period = s_new.period;
    s_wasapi_client = s_new.client; memcpy(s_wasapi_id, s_new.id, sizeof s_wasapi_id);
    s_wasapi_level = 0; s_wasapi_took = audio_now_ns(); s_wasapi_soonest = s_wasapi_period * 1000000000ull / CELL_AUDIO_SAMPLE_RATE;
    if (s_new.speakers != s_speakers)
        audio_say("[cellAudio] %d speakers: %s\n", s_new.speakers, s_new.speakers > 2 ? "every channel of the game goes to its own" : "the stereo mix");
    memset(s_mix_pairs, 0, sizeof s_mix_pairs);
    s_speakers = s_new.speakers;      /* here, by the thread that mixes: a block is mixed for as many as it is played on */
    if (moves) { audio_say("[cellAudio] Windows has another default device: the sound moves there\n"); s_wasapi_end = 0; }
    if (FAILED(s_wasapi_error)) audio_say("[cellAudio] sound again\n");
    if (s_new.took >= 1000) audio_say("[cellAudio] Windows took %.1f s to open the sound device\n", (double)s_new.took / 1000.0);
    s_wasapi_error = S_OK; s_wasapi_next = GetTickCount64() + 1000;
    if (s_gone.client) audio_backend_ask(ASK_CLOSE);
    const HRESULT hr = wasapi_fill(s_wasapi_client, s_wasapi_render, left);      /* it may have waited for a while (cellAudio_open_early) */
    return FAILED(hr) ? audio_backend_failed("the device", hr) : 0;
}

/* No device plays. Asks for Windows' default one, or takes it when it is ready: 0 = open, its queue full; -1 = not yet, or it failed. Ten
 * tries a second at first, one a second after 20 of them, and one at once when Windows names another device. */
static int audio_backend_open(void)
{
    if (s_opener == OPENER_BUSY) return -1;
    if (s_opener == OPENER_READY) return audio_backend_take();
    const ULONGLONG now = GetTickCount64();
    if (now < s_wasapi_next && !s_wasapi_moved) return -1;
    s_wasapi_next = now + (s_wasapi_tries < 20 ? 100 : 1000);
    if (s_wasapi_tries < 1000) s_wasapi_tries++;
    return audio_backend_ask(ASK_OPEN) ? -1 : audio_backend_failed("no thread for the device", E_OUTOFMEMORY);
}

/* At the title's cellAudioInit: normally the device is there at once. One that takes longer comes later, the title does not wait for it. */
static int audio_backend_init(void)
{
    s_wasapi_next = 0; s_wasapi_tries = 0;
    if (s_opener == OPENER_IDLE) audio_backend_open();
    if (s_opener == OPENER_BUSY) WaitForSingleObject(s_opener_done, 300);
    return audio_backend_open();
}

static void audio_backend_shutdown(void)      /* the mixing thread is gone. A device that is still being opened is the next cellAudioInit's */
{
    audio_backend_let_go();
    if (s_opener == OPENER_BUSY) WaitForSingleObject(s_opener_done, 300);
    if (s_opener == OPENER_BUSY) return;
    if (s_opener == OPENER_READY) { wasapi_close(&s_new); InterlockedExchange(&s_opener, OPENER_IDLE); }
    wasapi_close(&s_gone);
}

/* The program starts: the device is opened now, long before the title has loaded and asks for it. */
void cellAudio_open_early(void)
{
    if (!getenv("PS3_NO_AUDIO") && s_opener == OPENER_IDLE && !s_wasapi_client) audio_backend_open();
}

/* A look at what the device has left (padding): did it take something since the last one? */
static void audio_backend_looked(UINT32 padding, u64 now)
{
    if (padding < s_wasapi_level) {
        const u64 since = now - s_wasapi_took;
        s_wasapi_took = now;
        s_wasapi_soonest = since < s_wasapi_soonest ? since : s_wasapi_soonest + (since - s_wasapi_soonest) / 1000u;
    }
    s_wasapi_level = padding;
}

static void audio_backend_submit(const float* stereo_samples, u32 num_samples)
{
    if (!s_wasapi_render) return;

    UINT32 padding = 0;
    s_wasapi_client->lpVtbl->GetCurrentPadding(s_wasapi_client, &padding);

    UINT32 available = s_wasapi_buf_frames - padding;
    if (num_samples > available) {
        g_audio_dropped += num_samples - available;
        num_samples = available;
    }
    if (num_samples == 0) return;

    BYTE* buf = NULL;
    HRESULT hr = s_wasapi_render->lpVtbl->GetBuffer(s_wasapi_render, num_samples, &buf);
    if (FAILED(hr)) audio_backend_failed("GetBuffer", hr);
    else if (buf) {
        /* PS3_MUTE=1: silence at the device, nothing else changes -- the
         * title still gets a working cellAudio and the device still paces
         * it, unlike PS3_NO_AUDIO, which sends the title down its no-audio
         * path. For unattended runs. */
        static int mute = -1;
        if (mute < 0) mute = getenv("PS3_MUTE") ? 1 : 0;
        if (s_speakers > 2) {
            float* to = (float*)buf; const int pairs = s_speakers / 2;
            for (u32 i = 0; i < num_samples; i++) for (int k = 0; k < pairs; k++) { *to++ = s_mix_pairs[k][i * 2]; *to++ = s_mix_pairs[k][i * 2 + 1]; }
        } else
        memcpy(buf, stereo_samples, num_samples * 2 * sizeof(float));
        s_wasapi_render->lpVtbl->ReleaseBuffer(s_wasapi_render, num_samples,
                                               mute ? AUDCLNT_BUFFERFLAGS_SILENT : 0);
        /* What it takes last it still plays for a period. */
        const u64 now = audio_now_ns(), last = s_wasapi_end + s_wasapi_period * 1000000000ull / CELL_AUDIO_SAMPLE_RATE;
        if (s_wasapi_end && now > last) s_dry_ns = now - last;
        s_wasapi_end = now + (u64)(padding + num_samples) * 1000000000ull / CELL_AUDIO_SAMPLE_RATE;
        audio_backend_looked(padding, now);
        s_wasapi_level += num_samples;
    } else s_wasapi_end = 0;
}

/* A block of the title is late: can the device do without it for another moment? It takes a period at a time. With that in the queue it
 * can, and also with less as long as it does not come for it within the next three milliseconds. A device that has skipped a period
 * (virtual ones as FxSound's and Voicemod's do, every now and then) takes them all at once the next time. */
static int audio_backend_can_wait(UINT32 queued, u64 now)
{
    if (!s_wasapi_client) return 0;
    const u64 period = s_wasapi_period * 1000000000ull / CELL_AUDIO_SAMPLE_RATE, since = now > s_wasapi_took ? now - s_wasapi_took : 0;
    const UINT32 next = (UINT32)(1u + (since > period ? (since - period / 5u) / period : 0u)) * s_wasapi_period, most = s_wasapi_buf_frames - 2u * CELL_AUDIO_BLOCK_SAMPLES;
    return queued >= (next < 240u ? 240u : next < most ? next : most) || since + 3000000u < s_wasapi_soonest;
}

/* Frames the device can take right now; -1 with no device open: the mixing thread then keeps the title's time on the clock.
 * A device that is gone (unplugged, the PC slept) or takes nothing for a second is let go and Windows' default one opened. When Windows
 * has another default one, that is opened while this one plays on, and the sound changes over without a hole. */
static int audio_backend_room(void)
{
    static ULONGLONG full = 0;   /* since when it takes nothing */
    const ULONGLONG now = GetTickCount64();
    if (s_wasapi_client && s_opener == OPENER_READY && audio_backend_take() == 0) { full = 0; return 0; }
    if (s_wasapi_client && s_wasapi_moved && s_opener == OPENER_IDLE && now >= s_wasapi_next) {
        s_wasapi_next = now + 1000;
        audio_backend_ask(ASK_MOVE);
    }
    if (s_wasapi_client) {
        UINT32 padding = 0;
        HRESULT hr = s_wasapi_client->lpVtbl->GetCurrentPadding(s_wasapi_client, &padding);
        const int room = (int)(s_wasapi_buf_frames - padding);
        { static int every = -1; static ULONGLONG lose;   /* AUDIO_TEST_LOSE=<s>: every <s> seconds the device is gone */
          if (every < 0) { const char* e = getenv("AUDIO_TEST_LOSE"); every = e ? atoi(e) : 0; lose = now + (ULONGLONG)every * 1000; }
          if (every > 0 && now >= lose) { lose = now + (ULONGLONG)every * 1000; hr = AUDCLNT_E_DEVICE_INVALIDATED; } }
        audio_backend_looked(padding, audio_now_ns());
        if (s_wasapi_tries && now >= s_wasapi_next) s_wasapi_tries = 0;
        if (FAILED(hr)) audio_backend_failed("GetCurrentPadding", hr);
        else if (room >= CELL_AUDIO_BLOCK_SAMPLES) { full = 0; return room; }
        else if (!full) full = now;
        else if (now - full > 1000) audio_backend_failed("the device takes nothing", E_FAIL);
        if (s_wasapi_client) return room;
    }
    full = 0;
    return audio_backend_open();   /* 0: open, its queue full */
}

/* Block until the device has consumed some of its buffer. */
static void audio_backend_wait(void)
{
    if (s_wasapi_event) WaitForSingleObject(s_wasapi_event, 10);
    else Sleep(1);
}


#endif /* AUDIO_BACKEND_WASAPI */

/* ---------------------------------------------------------------------------
 * Mixing
 * -----------------------------------------------------------------------*/

/* Guest PCM is BIG-ENDIAN float32; the port buffer is a raw vm_base view, so
 * every sample must be byte-swapped before use. Reading it as a host float
 * turned the whole mix into denormal noise -- silence after clipping (LBP
 * had a verified end-to-end pipeline with no audible output). */
static inline float ld_be_f32(const float* p)
{
    u32 v;
    memcpy(&v, p, 4);
    v = (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

/* Any sound among n big-endian samples, or only zeros of either sign? Looks at every step-th. */
static int audio_has_sound(const float* src, u32 n, u32 step)
{
    for (u32 i = 0; i < n; i += step) { u32 v; memcpy(&v, &src[i], 4); if (v & ~0x80u) return 1; }
    return 0;
}

/* What is heard of blocks that come too late: a gap is what is played without a block of the title's between two of
 * them, the first with sound. After a second of that the title has stopped, a film at its end for one. */
#define AUDIO_STOPPED (CELL_AUDIO_SAMPLE_RATE / CELL_AUDIO_BLOCK_SAMPLES)
typedef struct {
    unsigned gaps, blocks, longest;   /* the last two in blocks of 5.33 ms */
    unsigned dry;                     /* so many of the gaps because this thread came too late itself */
    unsigned stops;
    unsigned passes, looks;
    double   sum; float least;        /* ms of sound still to play when a block was due, ring and device together */
} audio_gaps;
#define AUDIO_BLOCK_MS (1000.0 * CELL_AUDIO_BLOCK_SAMPLES / CELL_AUDIO_SAMPLE_RATE)
static audio_gaps s_gaps[2] = { { .least = 1e9f }, { .least = 1e9f } };   /* by A/B setting, since the title's last new world (cellAudio_report) */
static audio_gaps s_gaps_now;                                            /* in the last seconds */
static unsigned   s_gaps_ever;

static void audio_gap_over(u32 blocks, int setting)
{
    audio_gaps* const to[2] = { &s_gaps[setting], &s_gaps_now };
    for (int i = 0; i < 2; i++) { to[i]->gaps++; to[i]->blocks += blocks; if (blocks > to[i]->longest) to[i]->longest = blocks; }
    s_gaps_ever++;
}

/* A block was played for this port: one of the title's, or none (last: what the port's last one was). A gap belongs to
 * the A/B setting it began in. */
static void audio_port_played(AudioPortSlot* port, int there, int last)
{
    if (there) {
        if (port->missing && port->missing <= AUDIO_STOPPED) audio_gap_over(port->missing, port->missing_in);
        port->missing = 0;
    } else if (port->missing || last == AUDIO_LAST_SOUND) {
        if (!port->missing++) port->missing_in = audio_ab_setting();
        if (port->missing == AUDIO_STOPPED + 1) { s_gaps[port->missing_in].stops++; s_gaps_now.stops++; }
    }
}

/* What stands behind and beside the player on two speakers: as loud as the centre (.707, as the standards for a stereo mix
 * have it; Simon SAR's port too). AUDIO_REAR=0: the .5 behind and .3 beside as until 2026-12-22, 3 dB and more too quiet. */
static int audio_rear_full(void)
{
#ifdef _WIN32
    static audio_switch rear = { "AUDIO_REAR", 0 }; return audio_switch_on(&rear);
#else
    return 1;
#endif
}

/* A block of a port for 6 or 8 speakers (s_mix_pairs). */
static void audio_take_pairs(AudioPortSlot* port, const float* src, u32 nch, float level, float out[4][CELL_AUDIO_BLOCK_SAMPLES * 2])
{
    memset(out, 0, 4 * sizeof out[0]);
    if (nch == 8 && !port->sides)
        for (u32 s = 0; s < CELL_AUDIO_BLOCK_SAMPLES && !port->sides; s++) if (ld_be_f32(&src[s * 8 + 6]) != 0.0f || ld_be_f32(&src[s * 8 + 7]) != 0.0f) port->sides = 1;
    for (u32 s = 0; s < CELL_AUDIO_BLOCK_SAMPLES; s++) for (u32 ch = 0; ch < 2; ch++) {
        const u32 to = s * 2 + ch;
        if (nch != 8) { out[0][to] = ld_be_f32(&src[nch >= 2 ? s * nch + ch : s]) * level; continue; }
        const float* const f = &src[s * 8]; const float back = ld_be_f32(&f[4 + ch]) * level, side = ld_be_f32(&f[6 + ch]) * level;
        out[0][to] = ld_be_f32(&f[ch]) * level;
        out[1][to] = ld_be_f32(&f[2 + ch]) * level;
        if (port->sides) { out[2][to] = s_speakers == 8 ? back : back + side * 0.707f; out[3][to] = side; }     /* 7.1 */
        else if (s_speakers == 8) out[2][to] = out[3][to] = back * 0.707f;                                      /* 5.1 on 7.1: behind and beside, as loud together */
        else out[2][to] = back;
    }
}

/* A port's next block in stereo; its place in the ring is the title's again. pairs: the same for more speakers, or NULL. */
static void audio_take_block(AudioPortSlot* port, int p, float* out, float (*pairs)[CELL_AUDIO_BLOCK_SAMPLES * 2])
{
    const u32 nch    = (u32)port->param.nChannel;
    const u32 nblock = (u32)port->param.nBlock;
    const u32 bytes  = CELL_AUDIO_BLOCK_SAMPLES * nch * (u32)sizeof(float);
    float level = port->param.level;
    if (level <= 0.0f) level = 1.0f;
    if (level > 1.0f) level = 1.0f;

    /* Read one block at the current read_index */
    const u32 block_idx = (u32)(port->read_index % nblock);
    float* const src = port->buffer + block_idx * CELL_AUDIO_BLOCK_SAMPLES * nch;

    /* AUDIO_PEAK diag: which blocks of this port's WHOLE ring are written,
     * vs which block the read cursor is on -- distinguishes "writer never
     * writes" from "writer and reader cycle out of phase". */
    { static int s_pk = -1; if (s_pk < 0) s_pk = getenv("AUDIO_PEAK") ? 1 : 0;
      if (s_pk) { static _Thread_local unsigned _c;
        if ((++_c % 400) == 0) {
            char map[36]; u32 b;
            for (b = 0; b < nblock && b < 32; b++) {
                map[b] = audio_ring_written(port->buffer + b * CELL_AUDIO_BLOCK_SAMPLES * nch, CELL_AUDIO_BLOCK_SAMPLES * nch * 4u) ? '#' : '.';
            }
            map[b] = 0;
            audio_say("[audio-ring] port %d ridx=%llu blk=%u ring=[%s]\n",
                    p, (unsigned long long)port->read_index, block_idx, map);
        } } }

    if (pairs) audio_take_pairs(port, src, nch, level, pairs);
    const int full = audio_rear_full(); const float behind = full ? 0.707f : 0.5f, beside = full ? 0.707f : 0.3f;
    for (u32 s = 0; s < CELL_AUDIO_BLOCK_SAMPLES; s++) {
        float left, right;
        if (nch >= 2) {
            left  = ld_be_f32(&src[s * nch + 0]) * level;
            right = ld_be_f32(&src[s * nch + 1]) * level;
        } else {
            /* Mono: duplicate to both channels */
            left = right = ld_be_f32(&src[s]) * level;
        }

        /* If 7.1, mix center and other channels into stereo */
        if (nch == 8) {
            float center = ld_be_f32(&src[s * 8 + 2]) * level * 0.707f;
            float lfe    = ld_be_f32(&src[s * 8 + 3]) * level * 0.5f;
            float rl     = ld_be_f32(&src[s * 8 + 4]) * level * behind;
            float rr     = ld_be_f32(&src[s * 8 + 5]) * level * behind;
            float sl     = ld_be_f32(&src[s * 8 + 6]) * level * beside;
            float sr     = ld_be_f32(&src[s * 8 + 7]) * level * beside;
            left  += center + lfe + rl + sl;
            right += center + lfe + rr + sr;
        }

        out[s * 2 + 0] = left;
        out[s * 2 + 1] = right;
    }

    int now = !audio_ring_written(src, bytes) ? AUDIO_LAST_NOTHING
            : audio_has_sound(src, CELL_AUDIO_BLOCK_SAMPLES * nch, 2) ? AUDIO_LAST_SOUND : AUDIO_LAST_SILENCE;
    AUDIO_TRACE(AT_TAKE, block_idx | (u32)p << 8 | (u32)now << 16 | port->ahead << 20, s_at_queued);
    /* The block that waited for another one until the title was given up: not a second late into the silence. */
    if (port->next == AUDIO_NEXT_MUTE) {
        memset(out, 0, CELL_AUDIO_BLOCK_SAMPLES * 2 * sizeof(float)); now = AUDIO_LAST_NOTHING;
        if (pairs) memset(pairs, 0, 4 * sizeof pairs[0]);
    }
    /* Nothing there although the title wrote the last one (a film's mixer too late, a film that is skipped): what was playing fades out
     * instead of breaking off, and the next block fades in. */
    if (now == AUDIO_LAST_NOTHING && (port->last != AUDIO_LAST_NOTHING || port->conceal.gap)) {
        audio_conceal_fill(&port->conceal, out, CELL_AUDIO_BLOCK_SAMPLES);
        if (pairs) for (int k = 0; k < 4; k++) audio_conceal_fill(&port->conceal_pair[k], pairs[k], CELL_AUDIO_BLOCK_SAMPLES);
    } else {
        audio_conceal_block(&port->conceal, out, CELL_AUDIO_BLOCK_SAMPLES);
        if (pairs) for (int k = 0; k < 4; k++) audio_conceal_block(&port->conceal_pair[k], pairs[k], CELL_AUDIO_BLOCK_SAMPLES);
    }
    audio_port_played(port, now != AUDIO_LAST_NOTHING, port->last);
    port->last = now;
    audio_ring_taken(&port->ring, port->ahead, nblock);

    /* Firmware clears a ring-buffer block after consuming it. Besides
     * preventing stale PCM from replaying when a producer stalls, the
     * cleared block is an observable consumption signal for producers.
     * (Ours are zeros the reader knows again: audio_ring.h.) */
    audio_ring_clear(src, bytes);

    /* Keep the monotonic counter for tags/timestamps, but publish the
     * ring slot to the guest. SurMixer multiplies this value by the block
     * size directly; an unbounded counter walks beyond the audio buffer. */
    port->read_index++;
    if (port->read_idx_addr)
        vm_write64((u32)port->read_idx_addr, port->read_index % nblock);
}

static void (* volatile s_beside)(float*, float*, unsigned);
void cellAudio_beside(void (*mix)(float* stereo, float* front, unsigned frames)) { s_beside = mix; }
static void (* volatile s_weather)(float*, float (*)[512], unsigned);
void cellAudio_weather(void (*mix)(float* stereo, float (*pairs)[512], unsigned frames)) { s_weather = mix; }
static void (* volatile s_beat)(float*, float (*)[512], unsigned);
void cellAudio_beat(void (*mix)(float* stereo, float (*pairs)[512], unsigned frames)) { s_beat = mix; }      /* before the weather, the songs and the voices: it takes the title's own sounds down under it, not those */

/* Mix one block from all active ports into s_mix_buffer (stereo float) */
static void audio_mix_one_block(void)
{
    const int more = s_speakers > 2;
    float pairs[4][CELL_AUDIO_BLOCK_SAMPLES * 2];
    memset(s_mix_buffer, 0, sizeof(s_mix_buffer));
    if (more) memset(s_mix_pairs, 0, sizeof s_mix_pairs);

    mutex_lock(&s_audio_mutex);

    for (int p = 0; p < CELL_AUDIO_PORT_MAX; p++) {
        AudioPortSlot* port = &s_ports[p];
        /* Diagnostic: a port that HOLDS PCM but was never started is inaudible
         * by design -- flag it once so "no PortStart" vs "no data" is decidable
         * from the log (LBP's Bink movie audio port sat exactly there). */
        if (port->in_use && !port->running && port->buffer) {
            static u8 warned[CELL_AUDIO_PORT_MAX];
            if (!warned[p] && audio_has_sound(port->buffer, (u32)(port->param.nBlock * CELL_AUDIO_BLOCK_SAMPLES * port->param.nChannel), 64)) {
                warned[p] = 1;
                audio_say("[cellAudio] port %d HAS DATA but never started"
                        " -- game withheld PortStart\n", p);
            }
        }
        if (!port->in_use || !port->running || !port->buffer)
            continue;

        float block[CELL_AUDIO_BLOCK_SAMPLES * 2];
        if (port->next == AUDIO_NEXT_HOLD) {
            AUDIO_TRACE(AT_FILL, p, s_at_queued);
            audio_conceal_fill(&port->conceal, block, CELL_AUDIO_BLOCK_SAMPLES);
            if (more) for (int k = 0; k < 4; k++) audio_conceal_fill(&port->conceal_pair[k], pairs[k], CELL_AUDIO_BLOCK_SAMPLES);
            audio_port_played(port, 0, port->last);
        } else audio_take_block(port, p, block, more ? pairs : NULL);
        for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) s_mix_buffer[i] += block[i];
        if (more) for (int k = 0; k < 4; k++) for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) s_mix_pairs[k][i] += pairs[k][i];
    }

    mutex_unlock(&s_audio_mutex);
    if (s_beat) s_beat(s_mix_buffer, more ? s_mix_pairs : NULL, CELL_AUDIO_BLOCK_SAMPLES);
    if (s_weather) s_weather(s_mix_buffer, more ? s_mix_pairs : NULL, CELL_AUDIO_BLOCK_SAMPLES);
    if (s_beside) s_beside(s_mix_buffer, more ? s_mix_pairs[0] : NULL, CELL_AUDIO_BLOCK_SAMPLES);      /* the player's own songs; before the voices, so that the voice chat takes them out of his microphone like the game */
    voice_chat_mix(s_mix_buffer, more ? s_mix_pairs[0] : NULL, CELL_AUDIO_BLOCK_SAMPLES);      /* the other players' voices */

    /* Clip to [-1.0, 1.0] */
    for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) {
        if (s_mix_buffer[i] > 1.0f) s_mix_buffer[i] = 1.0f;
        if (s_mix_buffer[i] < -1.0f) s_mix_buffer[i] = -1.0f;
    }
    if (more) for (int k = 0; k < 4; k++) for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) {
        if (s_mix_pairs[k][i] > 1.0f) s_mix_pairs[k][i] = 1.0f;
        if (s_mix_pairs[k][i] < -1.0f) s_mix_pairs[k][i] = -1.0f;
    }
    voice_chat_played(s_mix_buffer, CELL_AUDIO_BLOCK_SAMPLES);
}

/* ---------------------------------------------------------------------------
 * Mixing thread
 * -----------------------------------------------------------------------*/

static void audio_notify_event_queues(void)
{
    /* Push the audio-period event (data1 = CELL_AUDIO_EVENT_MIX = 0) to each
     * registered notify queue, so the game's audio loop (blocked on
     * sys_event_queue_receive) wakes once per block and writes the next one.
     * Resolve the queue by its ipc_key (set via cellAudioSetNotifyEventQueue). */
    for (int i = 0; i < CELL_AUDIO_MAX_NOTIFY_EVENT_QUEUES; i++) {
        if (!s_notify_queues[i].in_use) continue;
        uint32_t qid = sys_event_find_queue_by_key(s_notify_queues[i].key);
        if (qid)
            sys_event_queue_push_by_id(qid, s_notify_queues[i].key,
                                       0 /*CELL_AUDIO_EVENT_MIX*/, 0, 0);
    }
}

/* The loudest sample of the block just mixed (AUDIO_PEAK). */
static float audio_mix_peak(void)
{
    float pk = 0.0f;
    for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) {
        const float a = s_mix_buffer[i] < 0 ? -s_mix_buffer[i] : s_mix_buffer[i];
        if (a > pk) pk = a;
    }
    return pk;
}

/* Audio black box (AUDIO_BLACKBOX=0 turns it off): the last 30 s of the final mix are kept in memory and
 * saved, with the reason, as audio_blackbox_<n>.raw (same raw f32le stereo 48 kHz blocks as AUDIO_WAV;
 * tools/audio_gaps.py reads it) in the run folder when
 *   - blocks of the title came too late (a gap: audio_port_played),
 *   - one to three silent blocks with sound around them (the title's mixer itself gave silence),
 *   - the device buffer runs dry (an underrun),
 *   - the player presses F10 (anything that sounded wrong, e.g. one sound cutting out).
 * A user heard the sound cutting out (2026-12-21) that no recording reproduced; this catches the moment.
 * The file is written on its own thread, 2 s after the trigger so the moment is in the middle of it.
 * A developer's tool: only with TM_TOOLS=1, a player's F10 writes nothing. */
#ifdef _WIN32
#define BB_BLOCKS 5625u   /* 30 s at 187.5 blocks/s */
static float* s_bb; static unsigned s_bb_pos, s_bb_fill;
typedef struct { float* data; unsigned nfl; int k; char why[96]; } bb_job;
static unsigned __stdcall bb_write(void* a)
{
    bb_job* j = (bb_job*)a; char path[64];
    snprintf(path, sizeof path, "audio_blackbox_%d.raw", j->k);
    FILE* f = fopen(path, "wb");
    if (f) { fwrite(j->data, sizeof(float), j->nfl, f); fclose(f); }
    fprintf(stderr, "[audio] black box #%d: %s -> %s (%.1f s of sound)\n", j->k, j->why, f ? path : "could not write",
            (double)j->nfl / (2.0 * 48000.0));
    free(j->data); free(j);
    return 0;
}
static unsigned long long g_audio_underruns;
static int bb_on(void) { static int on = -1; if (on < 0) { const char* e = getenv("AUDIO_BLACKBOX"), * t = getenv("TM_TOOLS"); on = t && t[0] == '1' && !(e && e[0] == '0'); } return on; }
int cellAudio_key_taken(int key) { return key == VK_F10 && bb_on(); }      /* 1 = this key is ours: nobody else may use it */
static void bb_note(void)
{
    if (!bb_on()) return;
    const unsigned B = CELL_AUDIO_BLOCK_SAMPLES * 2;
    if (!s_bb) { s_bb = (float*)malloc((size_t)BB_BLOCKS * B * sizeof(float)); if (!s_bb) return; }
    memcpy(s_bb + (size_t)s_bb_pos * B, s_mix_buffer, B * sizeof(float));
    s_bb_pos = (s_bb_pos + 1) % BB_BLOCKS; if (s_bb_fill < BB_BLOCKS) s_bb_fill++;
    /* triggers */
    static float rms3[3]; static int silent_between; static unsigned gaps0; static unsigned long long under0; static unsigned tick;
    static int pending = -1, ndump; static char why[96]; static unsigned long long cool;
    float e2 = 0; for (unsigned i = 0; i < B; i++) e2 += s_mix_buffer[i] * s_mix_buffer[i];
    const float rms = (float)sqrt(e2 / B);
    const char* t = NULL;
    if (rms < 1e-4f && rms3[1] > 0.01f && rms3[2] > 0.01f) silent_between = 3;          /* silent after sound: watch */
    else if (silent_between > 0) { if (rms > 0.01f) t = "dropout (silent block inside sound)"; silent_between--; }
    if (s_gaps_ever != gaps0) { gaps0 = s_gaps_ever; t = "a gap in the sound"; }
    if (g_audio_underruns != under0) { under0 = g_audio_underruns; t = "device underrun"; }
    if ((++tick % 20u) == 0 && (GetAsyncKeyState(VK_F10) & 0x8000)) t = "F10 pressed";
    { static long tsec = -2; if (tsec == -2) { const char* e = getenv("AUDIO_BB_TEST"); tsec = e ? atol(e) : -1; }   /* TEST: as if F10 at <s> */
      if (tsec >= 0 && tick == (unsigned)(tsec * 187.5)) t = "AUDIO_BB_TEST"; }
    rms3[0] = rms3[1]; rms3[1] = rms3[2]; rms3[2] = rms;
    if (t && pending < 0 && ndump < 8 && tick >= cool) { pending = 375; snprintf(why, sizeof why, "%s", t);
        audio_say("[audio] black box: %s; saving the last 30 s in 2 s\n", t); }
    if (pending > 0 && --pending == 0) {
        pending = -1; cool = tick + 1875u;   /* not again for 10 s */
        bb_job* j = (bb_job*)malloc(sizeof *j);
        if (j && (j->data = (float*)malloc((size_t)s_bb_fill * B * sizeof(float)))) {
            const unsigned first = s_bb_fill < BB_BLOCKS ? 0 : s_bb_pos;
            for (unsigned k = 0; k < s_bb_fill; k++)
                memcpy(j->data + (size_t)k * B, s_bb + (size_t)((first + k) % BB_BLOCKS) * B, B * sizeof(float));
            j->nfl = s_bb_fill * B; j->k = ndump++; snprintf(j->why, sizeof j->why, "%s", why);
            HANDLE h = (HANDLE)_beginthreadex(NULL, 0, bb_write, j, 0, NULL);
            if (h) CloseHandle(h); else { free(j->data); free(j); }
        } else free(j);
    }
}
#endif
static void audio_dump_mix(void)
{
#ifdef _WIN32
    static int late;
    if (s_wav_file && s_wav_put - s_wav_got < WAV_RING) {
        memcpy(s_wav + (size_t)(s_wav_put % WAV_RING) * CELL_AUDIO_BLOCK_SAMPLES * 2, s_mix_buffer, sizeof s_mix_buffer);
        MemoryBarrier();
        s_wav_put++;
    } else if (s_wav_file && !late++) audio_say("[audio] AUDIO_WAV: the disk is 11 s behind, blocks are missing in the recording from here on\n");
    bb_note();
#else
    static FILE* wf = (FILE*)-1;
    if (wf == (FILE*)-1) { const char* e = getenv("AUDIO_WAV"); wf = e ? fopen(e, "wb") : NULL; }
    if (wf) fwrite(s_mix_buffer, sizeof(float), CELL_AUDIO_BLOCK_SAMPLES * 2, wf);
#endif
}

#ifdef _WIN32
/* ---------------------------------------------------------------------------
 * The threads before this one (audio_chain.h)
 * -----------------------------------------------------------------------*/
static audio_switch s_chain_prio = { "AUDIO_CHAIN_PRIO", 0 };
enum { AUDIO_CHAIN = 32 };      /* Twisted Metal: 21 (its driver and client, the timer, Sony's mixer 3, SPURS 7, ours 5 and more) and the 9 that read its songs */
static struct { HANDLE thread; int own; } s_chain[AUDIO_CHAIN];   /* own: the priority it had when it joined */
static SRWLOCK s_chain_lock = SRWLOCK_INIT;

void audio_chain_join(void* thread)
{
    HANDLE h = NULL; int at = 0;
    if (!DuplicateHandle(GetCurrentProcess(), thread ? (HANDLE)thread : GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS)) return;
    AcquireSRWLockExclusive(&s_chain_lock);
    while (at < AUDIO_CHAIN && s_chain[at].thread && WaitForSingleObject(s_chain[at].thread, 0) != WAIT_OBJECT_0) at++;   /* a free place, or one whose thread has ended */
    if (at < AUDIO_CHAIN) {
        if (s_chain[at].thread) CloseHandle(s_chain[at].thread);
        s_chain[at].thread = h;
        s_chain[at].own = GetThreadPriority(h);
        if (audio_switch_on(&s_chain_prio)) SetThreadPriority(h, THREAD_PRIORITY_TIME_CRITICAL);
    } else CloseHandle(h);
    ReleaseSRWLockExclusive(&s_chain_lock);
}

/* The mix thread, once a block: AUDIO_CHAIN_PRIO=ab changes with the setting. */
static void audio_chain_follow(void)
{
    static int is = -1; const int want = audio_switch_on(&s_chain_prio);
    if (want == is) return;
    is = want;
    AcquireSRWLockExclusive(&s_chain_lock);
    for (int i = 0; i < AUDIO_CHAIN; i++) if (s_chain[i].thread) SetThreadPriority(s_chain[i].thread, want ? THREAD_PRIORITY_TIME_CRITICAL : s_chain[i].own);
    ReleaseSRWLockExclusive(&s_chain_lock);
}

/* ---------------------------------------------------------------------------
 * How the sound was: one line for each match, and one for every 5 seconds with a gap in them
 * -----------------------------------------------------------------------*/
static const char* s_part = "start"; static void* volatile s_part_next;
void cellAudio_report(const char* next) { InterlockedExchangePointer(&s_part_next, (void*)next); }

/* This thread came too late: Windows had nothing left to play. The title's ring stayed full meanwhile. */
static void audio_ran_dry(void)
{
    const double blocks = (double)s_dry_ns / 1e6 / AUDIO_BLOCK_MS; const int ab = audio_ab_setting();
    g_audio_underruns++;
    AUDIO_TRACE(AT_DRY, s_dry_ns / 1000u, 0);
    s_dry_ns = 0;
    for (int p = 0; p < CELL_AUDIO_PORT_MAX; p++) {
        if (!s_ports[p].in_use || !s_ports[p].running || s_ports[p].last != AUDIO_LAST_SOUND) continue;
        if (blocks > AUDIO_STOPPED) { s_gaps[ab].stops++; s_gaps_now.stops++; return; }   /* the PC slept, the device was unplugged */
        audio_gap_over(blocks < 1.0 ? 1u : (u32)(blocks + 0.5), ab);
        s_gaps[ab].dry++; s_gaps_now.dry++;
        return;
    }
}

static void audio_gaps_text(const audio_gaps* g, char* to, size_t n)
{
    char stops[64] = "", dry[64] = "";
    if (g->stops) snprintf(stops, sizeof stops, "; stopped for more than a second: %u time%s", g->stops, g->stops > 1 ? "s" : "");
    if (g->dry) snprintf(dry, sizeof dry, " (the device ran dry: %u)", g->dry);
    if (g->gaps) snprintf(to, n, "%u gap%s, %.0f ms in all, the longest %.0f ms%s%s", g->gaps, g->gaps > 1 ? "s" : "", g->blocks * AUDIO_BLOCK_MS, g->longest * AUDIO_BLOCK_MS, dry, stops);
    else snprintf(to, n, "no gap%s", stops);
}
/* The longest wait for a lock of the threads of the sound, "" if there was none worth a word. */
static void audio_waits_text(char* to, size_t n)
{
    static const char* const name[PS3_WAITS] = PS3_WAIT_NAMES; int k = 0;
    for (int i = 1; i < PS3_WAITS; i++) if (g_ps3_waits[i].us > g_ps3_waits[k].us) k = i;
    if (g_ps3_waits[k].us >= 3000) snprintf(to, n, "; waited %.0f ms for %s, thread %lu had it (%ls)", g_ps3_waits[k].us / 1000.0, name[k], (unsigned long)g_ps3_waits[k].holder, g_ps3_waits[k].who[0] ? g_ps3_waits[k].who : L"no name");
    for (int i = 0; i < PS3_WAITS; i++) g_ps3_waits[i].us = 0;
}
static void audio_report_part(void)
{
    char waits[128] = ""; audio_waits_text(waits, sizeof waits);
    for (int k = 0; k < 2; k++) {
        const audio_gaps* const g = &s_gaps[k]; char text[200], ab[24] = "", left[96] = "";
        if (g->passes * AUDIO_BLOCK_MS < 1000.0) continue;
        audio_gaps_text(g, text, sizeof text);
        if (s_gaps[1].passes) snprintf(ab, sizeof ab, " (setting %d)", k);
        if (g->looks) snprintf(left, sizeof left, "; %.0f ms of sound were left at the closest moment, %.0f on average", g->least, g->sum / g->looks);
        audio_say("[sound] %s%s, %.0f s: %s%s%s\n", s_part, ab, g->passes * AUDIO_BLOCK_MS / 1000.0, text, left, waits);
    }
}
static void audio_leave(void)           /* the program ends: the line about the match in which the player leaves, the rest of the files */
{
    s_leaving = 1;
    audio_report_part();
    audio_files_write();
}
static void audio_report(u64 now)       /* the mix thread, once a block */
{
    static u64 since; static LONG waits;
    if (waits != g_ps3_waits_n) {
        if (g_ps3_waits_n - waits > PS3_WAIT_LOG) waits = g_ps3_waits_n - PS3_WAIT_LOG;
        for (; waits != g_ps3_waits_n; waits++) { const ps3_wait_rec* const w = &g_ps3_wait_log[(DWORD)waits % PS3_WAIT_LOG]; AUDIO_TRACE(AT_WAIT, (u32)w->what | w->holder << 8, w->us); (void)w; }
    }
    if (now - since >= 5000000000ull) {
        if (s_gaps_now.gaps || s_gaps_now.stops) {
            char text[200]; audio_gaps_text(&s_gaps_now, text, sizeof text);
            audio_say("[sound] %s, second %.0f: %s\n", s_part, (s_gaps[0].passes + s_gaps[1].passes) * AUDIO_BLOCK_MS / 1000.0, text);
            memset(&s_gaps_now, 0, sizeof s_gaps_now);
        }
        since = now;
    }
    const char* const next = (const char*)InterlockedExchangePointer(&s_part_next, NULL);
    if (!next) return;
    audio_report_part();
    memset(s_gaps, 0, sizeof s_gaps); s_gaps[0].least = s_gaps[1].least = 1e9f;
    s_part = next;
}

/* ---------------------------------------------------------------------------
 * The reader
 * -----------------------------------------------------------------------*/
/* AUDIO_HOLD (default 1): a ring the title keeps filled is never emptied, its last block waits for the next one
 * (audio_ring.h). 0: every block is taken when it is due, whatever is in it, as until 2026-12-22. */
static audio_switch s_hold = { "AUDIO_HOLD", 0 };
static float s_left;      /* ms of sound still to play of the port that has the least, ring and device together; below 0: no port of that kind */

/* What the next pass does with each port. 0: every block is there; 1: one is missing and the device, with `queued`
 * frames, can wait for it; 2: it cannot. */
static int audio_ports_look(u32 queued, u64 now)
{
    static int patience = -1; if (patience < 0) { const char* e = getenv("AUDIO_LATE_WAIT_MS"); patience = e ? atoi(e) : 300; }
    const int hold = audio_switch_on(&s_hold);
    int missing = 0;
    s_left = -1.0f;
    mutex_lock(&s_audio_mutex);
    for (int p = 0; p < CELL_AUDIO_PORT_MAX; p++) {
        AudioPortSlot* port = &s_ports[p];
        port->next = AUDIO_NEXT_TAKE;
        if (!port->in_use || !port->running || !port->buffer) continue;
        const u32 nblock = (u32)port->param.nBlock;
        const audio_ring_view v = audio_ring_look(port->buffer, CELL_AUDIO_BLOCK_SAMPLES * (u32)port->param.nChannel * 4u, nblock, (u32)(port->read_index % nblock));
        const audio_ring_action act = audio_ring_decide(&port->ring, v, now, 1000000000ull);
        port->ahead = v.ahead;
        if (port->ring.deep) {
            const float left = (float)(queued + (v.ahead ? v.ahead - 1u : 0u) * CELL_AUDIO_BLOCK_SAMPLES) * 1000.0f / CELL_AUDIO_SAMPLE_RATE;
            if (s_left < 0.0f || left < s_left) s_left = left;
        }
        if (hold && act == AUDIO_RING_HOLD) {      /* silence goes on without a wait: a film's port has to play meanwhile */
            port->next = AUDIO_NEXT_HOLD;
            if (port->last == AUDIO_LAST_SOUND) missing = 1;
            continue;
        }
        if (hold && act == AUDIO_RING_LET_GO) port->next = AUDIO_NEXT_MUTE;
        /* A title that writes just ahead of the reader, as a film's mixer does: a block that is missing right after a written
         * one is waited for. While the device has something to play nothing is taken, afterwards only what it needs, so a late
         * block costs what it is late beyond the queue; and each of the title's events stands for one block. After
         * AUDIO_LATE_WAIT_MS the title has stopped, as a film at its end: silence, as on the console. */
        if (v.ahead || (hold && port->ring.deep)) port->late_since = 0;
        else if (port->late_since || port->last != AUDIO_LAST_NOTHING) {
            if (!port->late_since) port->late_since = now;
            if (now - port->late_since < (u64)patience * 1000000u) missing = 1;
            else if (port->last == AUDIO_LAST_NOTHING) port->late_since = 0;
        }
    }
    mutex_unlock(&s_audio_mutex);
    audio_gaps* const g = &s_gaps[audio_ab_setting()];
    if (s_left >= 0.0f && s_left < g->least) g->least = s_left;
    return !missing ? 0 : (hold ? audio_backend_can_wait(queued, now) : queued >= 288u) ? 1 : 2;
}

static void audio_nap(HANDLE timer)     /* a millisecond, whatever Windows' own clock is set to */
{
    LARGE_INTEGER at; at.QuadPart = -10000;
    if (timer && SetWaitableTimer(timer, &at, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, 20);
    else Sleep(1);
}

static unsigned __stdcall audio_mix_thread_func(void* arg)
{
    (void)arg;
    ps3_thread_name("audio mix");
    printf("[cellAudio] Mixing thread started\n");

    /* The device deadline is every few ms and the guest threads keep every
     * core busy: run this one ahead of them (MMCSS "Pro Audio" when the
     * service is there, the highest normal priority anyway). avrt.dll is
     * loaded by hand so the runtime does not need avrt.lib to link. */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    { HMODULE avrt = LoadLibraryW(L"avrt.dll");
      typedef HANDLE (WINAPI *set_mm_fn)(LPCWSTR, LPDWORD);
      set_mm_fn set_mm = avrt ? (set_mm_fn)(void*)GetProcAddress(avrt, "AvSetMmThreadCharacteristicsW") : NULL;
      DWORD task = 0;
      if (set_mm && !set_mm(L"Pro Audio", &task))
          fprintf(stderr, "[cellAudio] MMCSS Pro Audio unavailable (%lu)%c", (unsigned long)GetLastError(), 10); }

    /* Pace to the device clock. The PS3 consumes one block every 5.33 ms;
     * the old Sleep(2)/Sleep(5) loop keyed on a queue depth the 1056-frame
     * WASAPI buffer can never reach, so it mixed ~225 blocks/s and the device
     * dropped the surplus: 20% of the audio thrown away, and a guest mixer
     * (GH3's FMOD) that could not keep ahead of the read index played gaps.
     * With no device, pace on the performance counter instead. */
    LARGE_INTEGER qf, q0; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0);
    unsigned long long blocks = 0;
    /* AUDIO_STEADY=1 (default 0): one block per PS3 audio period (5.333 ms) on the host clock,
     * as the console's audio hardware takes them, the device's queue only correcting the drift
     * between its clock and ours (audio_pace.h, as the Linux/macOS loop does). Paced on the
     * device instead (=0, the old loop), the WASAPI engine's 10 ms period pulled the blocks in
     * PAIRS: the title's audio engine, which keeps one block ready, missed the second of a pair
     * -- a gap of silence, many a second in a busy match. */
    static int steady = -1; if (steady < 0) { const char* e = getenv("AUDIO_STEADY"); steady = e && e[0] == '1'; }
    audio_pace_state pacer; audio_pace_init(&pacer, 0);
    typedef HANDLE (WINAPI *cwte_fn)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
    const cwte_fn cwte = (cwte_fn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW");
    HANDLE htimer = cwte ? cwte(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS) : NULL;
    if (!htimer && cwte) htimer = cwte(NULL, NULL, 0, TIMER_ALL_ACCESS);
    if (steady) {
        LARGE_INTEGER qn; QueryPerformanceCounter(&qn);
        audio_pace_init(&pacer, (uint64_t)((double)qn.QuadPart * 1e9 / (double)qf.QuadPart));
        fprintf(stderr, "[cellAudio] steady pacing: one block every 5.333 ms (%s timer)%c", htimer ? "waitable" : "sleep", 10);
    }
    LARGE_INTEGER q_last = {0};
    int on_clock = 0;      /* no device: the time goes by the clock, from the moment it went */
    u64 round_from = 0; unsigned round = 0;      /* blocks taken since then */
    while (s_mix_thread_running) {
        const int room = audio_backend_room();
        if (steady && room >= 0) {
            LARGE_INTEGER qn; QueryPerformanceCounter(&qn);
            const uint64_t now_ns = (uint64_t)((double)qn.QuadPart * 1e9 / (double)qf.QuadPart);
            const u32 queued = (u32)((s_wasapi_buf_frames - (UINT32)room) / CELL_AUDIO_BLOCK_SAMPLES);
            /* the shared-mode engine pulls 10 ms at a time: keep 4..8 blocks (21-43 ms) queued
             * rather than the 2..6 of a device that pulls one block at a time */
            const u32 eff = queued > 2u ? queued - 2u : 0u;
            const audio_pace_decision dec = audio_pace_decide(&pacer, now_ns, eff, true);
            if (dec.action == AUDIO_PACE_ACTION_SLEEP) {
                if (htimer) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(dec.sleep_ns / 100u); if (due.QuadPart > -1) due.QuadPart = -1;
                              SetWaitableTimer(htimer, &due, 0, NULL, NULL, FALSE); WaitForSingleObject(htimer, 20); }
                else Sleep(dec.sleep_ns >= 1500000u ? 1 : 0);
                continue;
            }
            if (dec.action == AUDIO_PACE_ACTION_SKIP) continue;
            if (room < CELL_AUDIO_BLOCK_SAMPLES) { audio_backend_wait(); continue; }   /* device full: never overrun it */
        } else
        if (room >= 0 && room < CELL_AUDIO_BLOCK_SAMPLES) { audio_backend_wait(); continue; }
        if (room >= 0) on_clock = 0;
        if (room < 0) {
            LARGE_INTEGER now; QueryPerformanceCounter(&now);
            const long long due = q0.QuadPart +
                (long long)(blocks * CELL_AUDIO_BLOCK_SAMPLES * qf.QuadPart / CELL_AUDIO_SAMPLE_RATE);
            if (on_clock && now.QuadPart < due) { audio_nap(htimer); continue; }
            /* More than 50 ms behind (device just went away, a debugger
             * stop): drop the backlog instead of mixing it in a burst. */
            if (!on_clock || now.QuadPart - due > qf.QuadPart / 20)
                q0.QuadPart = now.QuadPart -
                    (long long)(blocks * CELL_AUDIO_BLOCK_SAMPLES * qf.QuadPart / CELL_AUDIO_SAMPLE_RATE);
            on_clock = 1;
        }
        /* No more than half a ring in one period of the title's. Its driver looks at the read index once in 5.333 ms and mixes up to
         * there: a whole ring of eight at once (a device that takes 40 ms at a time) looks to it as if nothing had been taken. */
        if (room >= 0) {
            const u64 now = audio_now_ns();
            if (now - round_from >= 5333333u) { round_from = now; round = 0; }
            if (round == 4) { audio_nap(htimer); continue; }
            round++;
        }
        /* The title a few milliseconds late with a block (its driver and its mixer share the host's processors with
         * everything else): as long as the device has something to play, wait for it. */
        int left = room; u64 from = 0, now_ns;
        u32 queued;
        for (;;) {
            now_ns = audio_now_ns();
            queued = left >= 0 ? s_wasapi_buf_frames - (UINT32)left : 0u;
            const int look = audio_ports_look(queued, now_ns);
            if (look != 1) {
                if (from) {
                    g_audio_late_waits++; g_audio_late_saved += look == 0; g_audio_late_ms += (double)(now_ns - from) / 1e6;
                    AUDIO_TRACE(AT_HOLD_END, look == 0, queued);
                }
                break;
            }
            if (!from) { from = now_ns; AUDIO_TRACE(AT_HOLD, 0, queued); }
            audio_nap(htimer);
            left = audio_backend_room();
        }
        if (left >= 0 && left < CELL_AUDIO_BLOCK_SAMPLES) continue;      /* another device meanwhile, its queue is full */
        {   audio_gaps* const g = &s_gaps[audio_ab_setting()];
            g->passes++; if (s_left >= 0.0f) { g->sum += s_left; g->looks++; } }
        audio_chain_follow();
        audio_report(now_ns);
        {   /* AUDIO_RATE: the time between consecutive blocks (a pair shows as < 1 ms) */
            LARGE_INTEGER qn; QueryPerformanceCounter(&qn);
            if (q_last.QuadPart) {
                const double ms = (double)(qn.QuadPart - q_last.QuadPart) * 1000.0 / (double)qf.QuadPart;
                g_audio_gap_hist[ms < 1.0 ? 0 : ms < 4.0 ? 1 : ms < 7.0 ? 2 : 3]++;
            }
            q_last = qn;
        }
        blocks++;
        if (g_audio_trace) { s_at_queued = queued; audio_trace_busy(); }
        /* Mix and submit one block */
        audio_mix_one_block();
        /* AUDIO_PEAK=1: report the mixed block's peak amplitude periodically so
         * "is any port producing sound" is answerable (LBP Bink movie audio). */
        { static int _ap = -1; if (_ap < 0) _ap = getenv("AUDIO_PEAK") ? 1 : 0;
          if (_ap) { static unsigned _n = 0; const float pk = audio_mix_peak();
            if ((++_n % 200) == 0 || (pk > 0.001f && _n < 40))
                audio_say("[audio-peak] block#%u peak=%.4f\n", _n, pk); } }
        audio_dump_mix();
        audio_backend_submit(s_mix_buffer, CELL_AUDIO_BLOCK_SAMPLES);
        if (s_dry_ns) audio_ran_dry();
        /* AUDIO_RATE=1: blocks mixed vs real time, and frames dropped. */
        { static int on = -1; if (on < 0) on = getenv("AUDIO_RATE") ? 1 : 0;
          if (on) { static ULONGLONG t0; static unsigned n, z, g0; static unsigned long long d0, u0;
            ULONGLONG now = GetTickCount64(); if (!t0) t0 = now; n++;
            { int nz = 0; for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2; i++) if (s_mix_buffer[i] != 0.0f) { nz = 1; break; }
              if (!nz) z++; }
            if (now - t0 >= 5000) {
                audio_say("[audio-rate] %.1f blocks/s (real time 187.5), silent %.1f%%, dropped %.0f frames/s, underruns %llu, device buf %u, holes %u%c",
                        n * 1000.0 / (now - t0), n ? 100.0 * z / n : 0.0, (g_audio_dropped - d0) * 1000.0 / (now - t0),
                        g_audio_underruns - u0,
                        (unsigned)s_wasapi_buf_frames, s_gaps_ever - g0, 10);
                if (g_audio_late_waits)
                    audio_say("[audio-rate] late blocks waited for: %u (%u arrived, %.1f ms waited in all)%c",
                            g_audio_late_waits, g_audio_late_saved, g_audio_late_ms, 10);
                audio_say("[audio-rate] time between blocks: <1 ms %u, 1-4 ms %u, 4-7 ms %u, 7+ ms %u%c",
                        g_audio_gap_hist[0], g_audio_gap_hist[1], g_audio_gap_hist[2], g_audio_gap_hist[3], 10);
                memset(g_audio_gap_hist, 0, sizeof g_audio_gap_hist);
                g_audio_late_waits = g_audio_late_saved = 0; g_audio_late_ms = 0.0;
                g0 = s_gaps_ever;
                n = z = 0; d0 = g_audio_dropped; u0 = g_audio_underruns; t0 = now; } } }

        /* Notify event queues */
        audio_notify_event_queues();
    }

    if (htimer) CloseHandle(htimer);
    printf("[cellAudio] Mixing thread stopped\n");
    return 0;
}
#else
void cellAudio_report(const char* next) { (void)next; }

static void* audio_mix_thread_func(void* arg)
{
    (void)arg;
    printf("[cellAudio] Mixing thread started\n");

    /* One block per guest audio period on the monotonic clock, the device's
     * queue only guarding against the drift between its clock and ours
     * (audio_pace.h). A fixed sleep after each block left the rate to the
     * sleep's overshoot (197 blocks/s on Linux against the PS3's 187.5);
     * pacing on the queue alone turned the guest's events into pairs on a
     * device that pulls two blocks at once. */
    const uint64_t ns_per_second = 1000000000ull;
    struct timespec clock;
    clock_gettime(CLOCK_MONOTONIC, &clock);
    uint64_t now_ns = (uint64_t)clock.tv_sec * ns_per_second + (uint64_t)clock.tv_nsec;

    audio_pace_state pacer;
    audio_pace_init(&pacer, now_ns);

    unsigned long blocks = 0; float peak = 0.0f;
    while (s_mix_thread_running) {
        clock_gettime(CLOCK_MONOTONIC, &clock);
        now_ns = (uint64_t)clock.tv_sec * ns_per_second + (uint64_t)clock.tv_nsec;

        /* room() answers -1 while no device is open; the queue only guards the
         * drift of a device that is. */
        const int has_device = audio_backend_room() >= 0;
        const u32 queued_blocks = has_device
            ? audio_backend_queued_samples() / CELL_AUDIO_BLOCK_SAMPLES : 0;

        const audio_pace_decision dec = audio_pace_decide(&pacer, now_ns, queued_blocks, has_device != 0);

        if (dec.action == AUDIO_PACE_ACTION_SLEEP) {
#if defined(__linux__)
            const struct timespec deadline = { (time_t)(dec.deadline_ns / ns_per_second),
                                               (long)(dec.deadline_ns % ns_per_second) };
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL) == EINTR) {}
#else
            /* macOS has no clock_nanosleep and coalesces its timers, so this
             * sleeps the remaining time; the cadence is held by the deadline
             * arithmetic, not by the sleep's precision. */
            const struct timespec remain = { (time_t)(dec.sleep_ns / ns_per_second),
                                             (long)(dec.sleep_ns % ns_per_second) };
            nanosleep(&remain, NULL);
#endif
            continue;
        }
        if (dec.action == AUDIO_PACE_ACTION_SKIP) continue;   /* the queue is at HI */

        audio_mix_one_block();
        audio_dump_mix();
        audio_backend_submit(s_mix_buffer, CELL_AUDIO_BLOCK_SAMPLES);
        audio_notify_event_queues();
        /* AUDIO_PEAK=1: the loudest sample of every second of mixed output (187.5 blocks of 256). */
        { static int pk_on = -1; if (pk_on < 0) pk_on = getenv("AUDIO_PEAK") ? 1 : 0;
          if (pk_on) {
              const float pk = audio_mix_peak(); if (pk > peak) peak = pk;
              if (++blocks % 188 == 0) { fprintf(stderr, "[audio-peak] %lu s: peak %.4f\n", blocks / 188, peak); peak = 0.0f; }
          } }
    }

    printf("[cellAudio] Mixing thread stopped\n");
    return NULL;
}
#endif

static int audio_start_mix_thread(void)
{
    s_mix_thread_running = 1;

#ifdef _WIN32
    { static int once; if (!once) { once = 1; audio_files_open(); { extern void ps3_at_leave(void (*)(void)); ps3_at_leave(audio_leave); } } }
    s_mix_thread = (HANDLE)_beginthreadex(NULL, 0, audio_mix_thread_func,
                                           NULL, 0, NULL);
    if (!s_mix_thread) {
        s_mix_thread_running = 0;
        return -1;
    }
#else
    if (pthread_create(&s_mix_thread, NULL, audio_mix_thread_func, NULL) != 0) {
        s_mix_thread_running = 0;
        return -1;
    }
    s_mix_thread_live = 1;
#endif
    return 0;
}

static void audio_stop_mix_thread(void)
{
    s_mix_thread_running = 0;
#ifdef _WIN32
    if (s_mix_thread) {
        WaitForSingleObject(s_mix_thread, 2000);
        CloseHandle(s_mix_thread);
        s_mix_thread = NULL;
    }
#else
    /* Same guard. Init leaves s_audio_initialized set even when the mixing
     * thread failed to start ("continuing silently" -- a title without audio
     * still runs), so Quit reaches here with s_mix_thread never assigned.
     * pthread_t has no null value to test, and joining an unset one, or
     * joining the same one twice, is undefined rather than an error the way
     * WaitForSingleObject on a null HANDLE is. */
    if (s_mix_thread_live) {
        pthread_join(s_mix_thread, NULL);
        s_mix_thread_live = 0;
    }
#endif
}

/* ---------------------------------------------------------------------------
 * API implementations
 * -----------------------------------------------------------------------*/

s32 cellAudioInit(void)
{
    /* PS3_NO_AUDIO=1: report that the audio library is unavailable. Middleware
     * that drives its mixer through SPU jobs will otherwise block the whole boot
     * waiting on work we cannot yet complete; failing here lets a title take its
     * silent path and keep going. Diagnostic first, workaround second. */
    if (getenv("PS3_NO_AUDIO")) {
        printf("[cellAudio] PS3_NO_AUDIO -- reporting audio unavailable\n");
        return (s32)CELL_AUDIO_ERROR_NOT_INIT;
    }
    printf("[cellAudio] Init()\n");

    if (s_audio_initialized)
        return CELL_AUDIO_ERROR_ALREADY_INIT;

    memset(s_ports, 0, sizeof(s_ports));
    memset(s_notify_queues, 0, sizeof(s_notify_queues));
    mutex_init(&s_audio_mutex);

    if (audio_backend_init() < 0) {
        printf("[cellAudio] no sound device yet, the title goes on without it\n");
        /* Don't fail -- games should still run without audio */
    }


#ifdef _WIN32
    { LARGE_INTEGER f, c;
      QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
      s_audio_start_us = (u64)(c.QuadPart / f.QuadPart) * 1000000ULL +
          (u64)(c.QuadPart % f.QuadPart) * 1000000ULL / (u64)f.QuadPart; }
#else
    { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
      s_audio_start_us = (u64)ts.tv_sec * 1000000ULL + (u64)ts.tv_nsec / 1000ULL; }
#endif
    if (audio_start_mix_thread() < 0) {
        printf("[cellAudio] WARNING: Could not start mixing thread\n");
    }

    s_audio_initialized = 1;
    return CELL_OK;
}

s32 cellAudioQuit(void)
{
    printf("[cellAudio] Quit()\n");

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    audio_stop_mix_thread();
    audio_backend_shutdown();

    /* Port buffers live in the guest vm_base arena (bump-allocated, not host
     * malloc) -- just drop the references; never free() them. */
    for (int i = 0; i < CELL_AUDIO_PORT_MAX; i++) {
        s_ports[i].buffer = NULL;
        s_ports[i].in_use = 0;
        s_ports[i].running = 0;
    }

    mutex_destroy(&s_audio_mutex);
    s_audio_initialized = 0;
    return CELL_OK;
}

s32 cellAudioPortOpen(const CellAudioPortParam* param, u32* portNum)
{
    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    /* param / portNum are GUEST addresses; translate, and read the BE u64 param
     * fields via vm_read64 (a raw param->nChannel faults / is host-endian). */
    uint32_t param_ea   = (uint32_t)(uintptr_t)param;
    uint32_t portNum_ea = (uint32_t)(uintptr_t)portNum;
    if (!param_ea || !portNum_ea)
        return CELL_AUDIO_ERROR_PARAM;

    u64 nch  = vm_read64(param_ea + 0);   /* nChannel */
    u64 nblk = vm_read64(param_ea + 8);   /* nBlock   */
    printf("[cellAudio] PortOpen(nChannel=%llu, nBlock=%llu)\n",
           (unsigned long long)nch, (unsigned long long)nblk);

    if (nch != CELL_AUDIO_PORT_2CH && nch != CELL_AUDIO_PORT_8CH)
        return CELL_AUDIO_ERROR_PARAM;
    if (nblk != CELL_AUDIO_BLOCK_8 && nblk != CELL_AUDIO_BLOCK_16 && nblk != CELL_AUDIO_BLOCK_32)
        return CELL_AUDIO_ERROR_PARAM;

    mutex_lock(&s_audio_mutex);

    /* Find a free port slot */
    s32 found = -1;
    for (u32 i = 0; i < CELL_AUDIO_PORT_MAX; i++) {
        if (!s_ports[i].in_use) {
            found = (s32)i;
            break;
        }
    }

    if (found < 0) {
        mutex_unlock(&s_audio_mutex);
        return CELL_AUDIO_ERROR_PORT_FULL;
    }

    AudioPortSlot* port = &s_ports[found];
    port->in_use  = 1;
    port->running = 0;
    /* Store the decoded (host-endian) param values, not the raw BE guest bytes. */
    memset(&port->param, 0, sizeof(port->param));
    port->param.nChannel = nch;
    port->param.nBlock   = nblk;
    port->read_index  = 0;
    port->write_index = 0;

    /* Allocate the audio buffer in GUEST memory so portAddr/readIndexAddr are
     * real guest addresses (the game's mixer -- FMOD here -- writes PCM there
     * and validates them as 1 MB-aligned guest pointers; a host pointer trips
     * its "invalid parameter" check). Bump from a free main-memory window; the
     * host-side `buffer` is just the vm_base view of the same bytes. */
    u32 buf_samples = (u32)(nblk * CELL_AUDIO_BLOCK_SAMPLES * nch);
    port->buf_size = buf_samples * (u32)sizeof(float);

    /* Each port reuses its own two pages in the runtime-owned audio window. */
    _Static_assert(CELL_AUDIO_PORT_MAX * VM_AUDIO_PORT_SIZE <= VM_AUDIO_SIZE,
                   "Audio port storage exceeds its reserved VM window");
    u32 guest_buf = VM_AUDIO_BASE + (u32)found * VM_AUDIO_PORT_SIZE;
    u32 guest_ridx = guest_buf + 0x100000u;
    if (vm_commit(guest_buf, VM_AUDIO_PORT_SIZE) != CELL_OK) {
        port->in_use = 0;
        mutex_unlock(&s_audio_mutex);
        return CELL_AUDIO_ERROR_AUDIOSYSTEM;
    }

    port->buffer = (float*)(vm_base + guest_buf);     /* host view of guest buffer */
    audio_ring_clear(port->buffer, port->buf_size);
    vm_write64(guest_ridx, 0);                        /* read index counter (u64, see below) */

    port->port_addr     = guest_buf;
    port->read_idx_addr = guest_ridx;

    vm_write32(portNum_ea, (u32)found);   /* guest out-param */

    mutex_unlock(&s_audio_mutex);
    return CELL_OK;
}

s32 cellAudioPortClose(u32 portNum)
{
    printf("[cellAudio] PortClose(port=%u)\n", portNum);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    if (portNum >= CELL_AUDIO_PORT_MAX)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;

    mutex_lock(&s_audio_mutex);

    if (!s_ports[portNum].in_use) {
        mutex_unlock(&s_audio_mutex);
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;
    }

    /* buffer points INTO the guest vm_base arena (reserved per port in PortOpen),
     * not a host malloc -- do NOT free() it (that corrupts the host heap).
     * The guest window is reclaimed wholesale when vm_base is released. */
    s_ports[portNum].buffer = NULL;

    s_ports[portNum].in_use  = 0;
    s_ports[portNum].running = 0;

    mutex_unlock(&s_audio_mutex);
    return CELL_OK;
}

s32 cellAudioPortStart(u32 portNum)
{
    printf("[cellAudio] PortStart(port=%u)\n", portNum);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    if (portNum >= CELL_AUDIO_PORT_MAX || !s_ports[portNum].in_use)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;

    if (s_ports[portNum].running)
        return CELL_AUDIO_ERROR_PORT_ALREADY_RUN;

    mutex_lock(&s_audio_mutex);
    AudioPortSlot* const port = &s_ports[portNum];
    memset(&port->ring, 0, sizeof *port - offsetof(AudioPortSlot, ring));   /* the reader has seen nothing of it yet */
    port->running = 1;
    mutex_unlock(&s_audio_mutex);

    return CELL_OK;
}

s32 cellAudioPortStop(u32 portNum)
{
    printf("[cellAudio] PortStop(port=%u)\n", portNum);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    if (portNum >= CELL_AUDIO_PORT_MAX || !s_ports[portNum].in_use)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;

    if (!s_ports[portNum].running)
        return CELL_AUDIO_ERROR_PORT_NOT_RUN;

    mutex_lock(&s_audio_mutex);
    s_ports[portNum].running = 0;
    mutex_unlock(&s_audio_mutex);

    return CELL_OK;
}

s32 cellAudioGetPortBlockTag(u32 portNum, u64 blockNo, u64* tag)
{
    uint32_t tag_ea = (uint32_t)(uintptr_t)tag;
    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;
    if (portNum >= CELL_AUDIO_PORT_MAX)
        return CELL_AUDIO_ERROR_PARAM;
    if (!s_ports[portNum].in_use)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;
    if (!tag_ea)
        return CELL_AUDIO_ERROR_PARAM;

    mutex_lock(&s_audio_mutex);
    AudioPortSlot* port = &s_ports[portNum];
    u64 nblk = port->param.nBlock ? port->param.nBlock : 1;
    if (blockNo >= nblk) {
        mutex_unlock(&s_audio_mutex);
        return CELL_AUDIO_ERROR_PARAM;
    }
    u64 t = port->read_index + blockNo - (port->read_index % nblk);
    if (blockNo < port->read_index % nblk) t += nblk;
    mutex_unlock(&s_audio_mutex);

    vm_write64(tag_ea, t);
    return CELL_OK;
}

s32 cellAudioGetPortTimestamp(u32 portNum, u64 tag, u64* stamp)
{
    uint32_t stamp_ea = (uint32_t)(uintptr_t)stamp;
    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;
    if (portNum >= CELL_AUDIO_PORT_MAX)
        return CELL_AUDIO_ERROR_PARAM;
    if (!s_ports[portNum].in_use)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;
    if (!stamp_ea)
        return CELL_AUDIO_ERROR_PARAM;

    mutex_lock(&s_audio_mutex);
    u64 global_counter = s_ports[portNum].read_index;
    mutex_unlock(&s_audio_mutex);
    if (tag > global_counter)
        return CELL_AUDIO_ERROR_TAG_NOT_FOUND;

    u64 t = s_audio_start_us + tag * 256000000ULL / 48000ULL;
    vm_write64(stamp_ea, t);
    return CELL_OK;
}

/* cellAudioCreateNotifyEventQueue(sys_event_queue_t* id, u64* key)
 *
 * Creates the queue the game will block on for audio-period events, and
 * registers it for notification in one step -- the game never calls
 * SetNotifyEventQueue for this one.
 *
 * This was missing entirely. YDKJ imports it, got the unimplemented-NID path,
 * and then blocked on an id nothing had created: sys_event_queue_receive
 * answered CELL_ESRCH every time and the title logged 1.7 MILLION
 * "ERROR - LIBAUDIO DROPOUT" lines in a 60 s run.
 *
 * Both params are GUEST addresses and both are big-endian out-values; the id
 * is 32-bit and the key 64-bit, so they cannot be written with a plain store. */
s32 cellAudioCreateNotifyEventQueue(u32* id, u64* key)
{
    uint32_t id_ea  = (uint32_t)(uintptr_t)id;
    uint32_t key_ea = (uint32_t)(uintptr_t)key;

    printf("[cellAudio] CreateNotifyEventQueue(id_ea=0x%08X key_ea=0x%08X)\n",
           id_ea, key_ea);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;
    if (!id_ea || !key_ea)
        return CELL_AUDIO_ERROR_PARAM;

    /* A distinct key per queue: the notify path resolves queues BY KEY, and the
     * game creates its other queues with key 0, so reusing 0 here would make
     * find_queue_by_key ambiguous and post audio events to whichever matched. */
    static uint64_t s_next_key = 0x8000000000000001ull;
    uint64_t k = s_next_key++;

    uint32_t qid = sys_event_queue_create_direct(k, 8);
    if (!qid)
        return CELL_AUDIO_ERROR_EVENT_QUEUE;

    mutex_lock(&s_audio_mutex);
    int slot = -1;
    for (int i = 0; i < CELL_AUDIO_MAX_NOTIFY_EVENT_QUEUES; i++) {
        if (!s_notify_queues[i].in_use) { slot = i; break; }
    }
    if (slot < 0) { mutex_unlock(&s_audio_mutex); return CELL_AUDIO_ERROR_PARAM; }
    s_notify_queues[slot].in_use = 1;
    s_notify_queues[slot].key    = k;
    mutex_unlock(&s_audio_mutex);

    vm_write32(id_ea, qid);
    vm_write64(key_ea, k);
    printf("[cellAudio] CreateNotifyEventQueue -> id=%u key=0x%llX\n",
           qid, (unsigned long long)k);
    return CELL_OK;
}

s32 cellAudioSetNotifyEventQueue(u64 key)
{
    printf("[cellAudio] SetNotifyEventQueue(key=0x%llX)\n",
           (unsigned long long)key);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    mutex_lock(&s_audio_mutex);

    for (int i = 0; i < CELL_AUDIO_MAX_NOTIFY_EVENT_QUEUES; i++) {
        if (!s_notify_queues[i].in_use) {
            s_notify_queues[i].in_use = 1;
            s_notify_queues[i].key = key;
            mutex_unlock(&s_audio_mutex);
            return CELL_OK;
        }
    }

    mutex_unlock(&s_audio_mutex);
    return CELL_AUDIO_ERROR_PARAM; /* no free slots */
}

s32 cellAudioRemoveNotifyEventQueue(u64 key)
{
    printf("[cellAudio] RemoveNotifyEventQueue(key=0x%llX)\n",
           (unsigned long long)key);

    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    mutex_lock(&s_audio_mutex);

    for (int i = 0; i < CELL_AUDIO_MAX_NOTIFY_EVENT_QUEUES; i++) {
        if (s_notify_queues[i].in_use && s_notify_queues[i].key == key) {
            s_notify_queues[i].in_use = 0;
            mutex_unlock(&s_audio_mutex);
            return CELL_OK;
        }
    }

    mutex_unlock(&s_audio_mutex);
    return CELL_AUDIO_ERROR_PARAM;
}

s32 cellAudioGetPortConfig(u32 portNum, CellAudioPortConfig* config)
{
    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    if (portNum >= CELL_AUDIO_PORT_MAX || !s_ports[portNum].in_use)
        return CELL_AUDIO_ERROR_PORT_NOT_OPEN;

    if (!config)
        return CELL_AUDIO_ERROR_PARAM;

    /* `config` is a GUEST address; write the BE struct field-by-field at its
     * guest offsets (8-byte aligned u64s). */
    uint32_t cfg = (uint32_t)(uintptr_t)config;
    if (!cfg)
        return CELL_AUDIO_ERROR_PARAM;

    mutex_lock(&s_audio_mutex);
    AudioPortSlot* port = &s_ports[portNum];

    /* CellAudioPortConfig (cell/audio.h). sys_addr_t is uintptr_t, which on the
     * 32-bit PPU ABI is FOUR bytes -- not eight. Writing the two sys_addr_t
     * fields as u64 shifted every field past it and left the game reading the
     * high (zero) half of readIndexAddr as its pointer:
     *   sys_addr_t readIndexAddr;  u32 @  0
     *   uint32_t   status;         u32 @  4
     *   uint64_t   nChannel;       u64 @  8
     *   uint64_t   nBlock;         u64 @ 16
     *   uint32_t   portSize;       u32 @ 24
     *   sys_addr_t portAddr;       u32 @ 28      -> 32 bytes */
    vm_write32(cfg +  0, (u32)port->read_idx_addr);                          /* readIndexAddr */
    vm_write32(cfg +  4, port->running ? CELL_AUDIO_STATUS_RUN
                                       : CELL_AUDIO_STATUS_READY);           /* status */
    vm_write64(cfg +  8, port->param.nChannel);                             /* nChannel */
    vm_write64(cfg + 16, port->param.nBlock);                               /* nBlock */
    vm_write32(cfg + 24, port->buf_size);                                   /* portSize */
    vm_write32(cfg + 28, (u32)port->port_addr);                             /* portAddr */

    { static int _n = 0; if (PS3_LOG_FIRST(_n, 24))
        audio_say("[cellAudio] GetPortConfig(port=%u) status=%s bufEA=0x%08X ridxEA=0x%08X\n",
                portNum, port->running ? "RUN" : "READY",
                (u32)port->port_addr, (u32)port->read_idx_addr); }

    mutex_unlock(&s_audio_mutex);
    return CELL_OK;
}

s32 cellAudioPortGetStatus(u32 portNum, u32* status)
{
    if (!s_audio_initialized)
        return CELL_AUDIO_ERROR_NOT_INIT;

    if (portNum >= CELL_AUDIO_PORT_MAX || !status)
        return CELL_AUDIO_ERROR_PARAM;

    if (!s_ports[portNum].in_use) {
        vm_write32((u32)(uintptr_t)status, CELL_AUDIO_STATUS_CLOSE);
    } else if (s_ports[portNum].running) {
        vm_write32((u32)(uintptr_t)status, CELL_AUDIO_STATUS_RUN);
    } else {
        vm_write32((u32)(uintptr_t)status, CELL_AUDIO_STATUS_READY);
    }

    return CELL_OK;
}

s32 cellAudioSetPersonalDevice(s32 iPersonalStream, s32 iDevice)
{
    (void)iPersonalStream;
    (void)iDevice;
    printf("[cellAudio] SetPersonalDevice(stream=%d, device=%d) - stub\n",
           iPersonalStream, iDevice);
    return CELL_OK;
}

s32 cellAudioUnsetPersonalDevice(s32 iPersonalStream)
{
    (void)iPersonalStream;
    printf("[cellAudio] UnsetPersonalDevice(stream=%d) - stub\n", iPersonalStream);
    return CELL_OK;
}

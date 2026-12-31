// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The sound device goes away, comes back, comes late (cellAudio.c), Windows with a sound device only:
 *   clang-cl /I include libs/audio/tests/test_audio_device.c ole32.lib
 *   test_audio_device.exe [<rounds, 50>]
 * Silent (PS3_MUTE). A small title of its own writes a tone into its port, one block for each event; every round the device
 * answers AUDCLNT_E_DEVICE_INVALIDATED once. Afterwards sound is there again (within 0.2 s on a quiet PC), the title's clock never stood, the
 * number of handles is the same. With every processor taken by other programs Windows needs up to half a minute for each device;
 * the title's clock goes on through that, too. Then Windows takes 3 s to open the device: the title's clock does not notice. */
#include <windows.h>
static volatile LONG s_closed;   /* every closing of the device closes its event */
static BOOL count_close(HANDLE h) { InterlockedIncrement(&s_closed); return CloseHandle(h); }
#define CloseHandle count_close
#ifndef AUDIO_C
#define AUDIO_C "../cellAudio.c"
#endif
#include AUDIO_C
#undef CloseHandle
#include <assert.h>
uint8_t* vm_base; uint32_t ppu_vm_size; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi;
int (*g_spu_ab_phase)(void);
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
uint32_t sys_event_find_queue_by_key(uint64_t key) { return key ? 1u : 0u; }
uint32_t sys_event_queue_create_direct(uint64_t key, int32_t size) { (void)key; (void)size; return 1; }
static HANDLE s_event; static volatile LONG s_events, s_stop, s_silent_blocks;
int sys_event_queue_push_by_id(uint32_t q, uint64_t s, uint64_t a, uint64_t b, uint64_t c)
{
    (void)q; (void)s; (void)a; (void)b; (void)c; int nz = 0;
    for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES * 2 && !nz; i++) nz = s_mix_buffer[i] != 0.0f;
    if (!nz && s_wasapi_client) InterlockedIncrement(&s_silent_blocks);
    InterlockedIncrement(&s_events); ReleaseSemaphore(s_event, 1, NULL); return 0;
}
static int s_bad;
static void check(int ok, const char* what) { printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); if (!ok) s_bad++; }
static double ms_now(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return c.QuadPart * 1000.0 / f.QuadPart; }

/* Windows that takes its time: the enumerator with one function of ours in front */
static volatile LONG s_slow, s_slept; static union { IMMDeviceEnumeratorVtbl f; void* all[64]; /* it has more functions than the header knows, and calls them itself */ } s_slow_vtbl; static HRESULT (STDMETHODCALLTYPE *s_get_default)(IMMDeviceEnumerator*, EDataFlow, ERole, IMMDevice**);
static HRESULT STDMETHODCALLTYPE slow_default(IMMDeviceEnumerator* t, EDataFlow f, ERole r, IMMDevice** d) { if (s_slow) { Sleep((DWORD)s_slow); s_slept = 1; } return s_get_default(t, f, r, d); }

/* keeps one block ready behind the one that is played next */
static unsigned __stdcall title(void* a)
{
    (void)a; u64 n = 0, w = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    while (!s_stop) {
        if (WaitForSingleObject(s_event, 100)) continue;
        AudioPortSlot* p = &s_ports[0]; if (!p->running) continue;
        for (; w <= p->read_index + 1; w++) {
            u8* d = (u8*)(p->buffer + (w % p->param.nBlock) * CELL_AUDIO_BLOCK_SAMPLES * 2);
            for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES; i++, n++) for (int c = 0; c < 2; c++, d += 4) {
                const float f = (float)(0.2 * sin((double)n * 6.283185 * 440.0 / 48000.0)); u32 v; memcpy(&v, &f, 4); d[0] = (u8)(v >> 24); d[1] = (u8)(v >> 16); d[2] = (u8)(v >> 8); d[3] = (u8)v; }
        }
    }
    return 0;
}

int main(int argc, char** argv)
{
    const int rounds = argc > 1 ? atoi(argv[1]) : 50; char line[200];
    setvbuf(stdout, NULL, _IONBF, 0); _putenv("PS3_MUTE=1"); _putenv("AUDIO_TEST_LOSE=1");
    vm_base = (uint8_t*)VirtualAlloc(NULL, 0x100000000ull, MEM_RESERVE, PAGE_NOACCESS); assert(vm_base); vm_commit(0x10000, 0x10000);
    s_event = CreateSemaphoreA(NULL, 0, 64, NULL);
    vm_write64(0x10100, 2); vm_write64(0x10108, 8);
    { const double t = ms_now(); assert(cellAudioInit() == CELL_OK); printf("cellAudioInit took %.0f ms\n", ms_now() - t); }
    for (int i = 0; i < 3000 && !s_wasapi_client && !(s_opener == OPENER_IDLE && FAILED(s_wasapi_error)); i++) Sleep(10);      /* a PC without a processor to spare */
    if (!s_wasapi_client) { puts("no sound device on this PC: nothing to test"); return 2; }
    memcpy(&s_slow_vtbl, s_wasapi_devices->lpVtbl, sizeof s_slow_vtbl); s_get_default = s_slow_vtbl.f.GetDefaultAudioEndpoint; s_slow_vtbl.f.GetDefaultAudioEndpoint = slow_default; s_wasapi_devices->lpVtbl = &s_slow_vtbl.f;
    s_closed = 0;
    assert(cellAudioPortOpen((void*)0x10100, (void*)0x10200) == CELL_OK && cellAudioSetNotifyEventQueue(0x1234) == CELL_OK && cellAudioPortStart(0) == CELL_OK);
    HANDLE t = (HANDLE)_beginthreadex(NULL, 0, title, NULL, 0, NULL);

    double t0 = ms_now(), gone = 0, longest = 0, quiet = 0, last = t0; LONG ev = s_events, ev0 = ev, lost = 0; DWORD h0 = 0, h = 0;
    while (lost < rounds && ms_now() - t0 < rounds * 40000.0) {
        Sleep(1); const double now = ms_now();
        if (s_events != ev) { ev = s_events; if (now - last > quiet) quiet = now - last; last = now; }
        if (s_closed != lost) { lost = s_closed; if (!gone) gone = now; }
        if (s_wasapi_client && gone) { if (now - gone > longest) longest = now - gone; gone = 0; if (!h0 && lost >= 2) GetProcessHandleCount(GetCurrentProcess(), &h0); }
    }
    const double took = ms_now() - t0;
    while (!s_wasapi_client && ms_now() - t0 < took + 30000) Sleep(10); Sleep(300); GetProcessHandleCount(GetCurrentProcess(), &h);
    snprintf(line, sizeof line, "the device went %ld times, the longest time without sound %.0f ms", lost, longest); check(lost >= rounds && longest < 30000 && s_wasapi_client, line);
    const double rate = (ev - ev0) * 1000.0 / took;
    snprintf(line, sizeof line, "the title heard %.1f blocks a second (187.5), the longest pause %.0f ms", rate, quiet); check(fabs(rate - 187.5) < 4.0 && quiet < 300, line);
    snprintf(line, sizeof line, "%ld of %ld blocks were silent", s_silent_blocks, s_events); check(s_silent_blocks < s_events / 50, line);
    snprintf(line, sizeof line, "handles %lu -> %lu", h0, h); check(h <= h0 + 3, line);
    {   s_slow = 3000; while (s_wasapi_client) Sleep(1);
        const double from = ms_now(); LONG e = s_events, e0 = e; double at = from, stood = 0;
        while (!s_slept && ms_now() - from < 8000) { Sleep(1); if (s_events != e) { const double n = ms_now(); e = s_events; if (n - at > stood) stood = n - at; at = n; } }
        const double away = ms_now() - from; s_slow = 0;
        snprintf(line, sizeof line, "Windows takes %.0f ms to open it: the title hears %.1f blocks a second, the longest pause %.0f ms", away, (e - e0) * 1000.0 / away, stood);
        check(away >= 2900 && away < 5000 && fabs((e - e0) * 1000.0 / away - 187.5) < 8.0 && stood < 300, line); }
    /* Windows names a default device: the one that plays, then another one. Each time right after a new one was opened, a second before it goes again. */
    notify_default(&s_notify, eCapture, eConsole, NULL); check(!s_wasapi_moved, "another microphone is none of our business");
    for (int other = 0; other < 2; other++) {
        const LONG before = s_closed; while (s_closed == before) Sleep(1); while (!s_wasapi_client) Sleep(1);
        IAudioClient* const was = s_wasapi_client; const LONG c = s_closed; const double from = ms_now();
        s_wasapi_id[0] ^= (WCHAR)other; s_wasapi_next = 0; notify_default(&s_notify, eRender, eConsole, NULL);
        while ((other ? s_closed == c : s_wasapi_moved || s_opener != OPENER_IDLE) && ms_now() - from < 800) Sleep(1);
        snprintf(line, sizeof line, other ? "another default device: opened while the old one played on, that one closed after its last sound, %.0f ms" : "the same default device named again: it plays on, %.0f ms", ms_now() - from);
        check(!s_wasapi_moved && s_wasapi_client && (other ? s_wasapi_client != was && s_closed == c + 1 : s_wasapi_client == was && s_closed == c), line); }
    s_stop = 1; WaitForSingleObject(t, 2000); check(cellAudioQuit() == CELL_OK && !s_wasapi_client, "quit");
    /* no device at the start: the room question opens it later */
    s_wasapi_next = 0; int first = -1; for (int i = 0; i < 400 && first < 0; i++) { first = audio_backend_room(); if (first < 0) Sleep(5); }
    check(first == 0 && s_wasapi_client, "none at the start: opened as soon as there is one, the queue full of silence");
    int most = 0; for (int i = 0; i < 60 && most <= 1250; i++) { Sleep(50); const int r = audio_backend_room(); if (r > most) most = r; }
    check(most > 1250, "... and it plays"); audio_backend_shutdown();
    printf(s_bad ? "%d FAILED\n" : "all right\n", s_bad); return s_bad != 0;
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Which channel of a port comes out of which speaker (cellAudio.c), on 2, 6 and 8 speakers; and does Windows take 6 and 8
 * (the default device, whatever it has: Windows converts)? Silent. Windows with a sound device only:
 *   clang-cl /I include libs/audio/tests/test_audio_speakers.c ole32.lib */
#include "../cellAudio.c"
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
int sys_event_queue_push_by_id(uint32_t q, uint64_t s, uint64_t a, uint64_t b, uint64_t c) { (void)q; (void)s; (void)a; (void)b; (void)c; return 0; }
static int s_bad;
static float s_ring[8 * CELL_AUDIO_BLOCK_SAMPLES * 8];

/* one block with `v[ch]` in every channel, through the mixer; got: the speakers in Windows' order */
static void mix(int nch, const float* v, int speakers, float* got)
{
    AudioPortSlot* p = &s_ports[0]; memset(p, 0, sizeof *p);
    p->in_use = p->running = 1; p->param.nChannel = (u64)nch; p->param.nBlock = 8; p->param.level = 1.0f; p->buffer = s_ring; s_speakers = speakers;
    for (u32 i = 0; i < CELL_AUDIO_BLOCK_SAMPLES; i++) for (int c = 0; c < nch; c++) {
        u32 w; memcpy(&w, &v[c], 4); w = _byteswap_ulong(w); memcpy(&s_ring[i * nch + c], &w, 4); }
    audio_mix_one_block();
    for (int c = 0; c < speakers; c++) got[c] = speakers == 2 ? s_mix_buffer[200 + c] : s_mix_pairs[c / 2][200 + c % 2];
}
static void check(const char* what, int nch, const float* v, int speakers, const float* want)
{
    float got[8]; int ok = 1; mix(nch, v, speakers, got);
    printf("%-34s", what);
    for (int c = 0; c < speakers; c++) { printf(" %.3f", got[c]); if (fabsf(got[c] - want[c]) > 1e-4f) ok = 0; }
    printf("  %s\n", ok ? "PASS" : "FAIL"); if (!ok) s_bad++;
}
int main(void)
{
    static const float six[8] = { .1f, .2f, .3f, .04f, .05f, .06f, 0, 0 }, eight[8] = { .1f, .2f, .3f, .04f, .05f, .06f, .07f, .08f }, two[2] = { .1f, .2f };
    setvbuf(stdout, NULL, _IONBF, 0); mutex_init(&s_audio_mutex); _putenv("PS3_MUTE=1");
    { const float w[] = { .1f + .3f * .707f + .02f + .05f * .707f, .2f + .3f * .707f + .02f + .06f * .707f }; check("5.1 on stereo", 8, six, 2, w); }
    { const float w[] = { .1f, .2f, .3f, .04f, .05f, .06f }; check("5.1 on 5.1", 8, six, 6, w); }
    { const float w[] = { .1f, .2f, .3f, .04f, .05f * .707f, .06f * .707f, .05f * .707f, .06f * .707f }; check("5.1 on 7.1", 8, six, 8, w); }
    { const float w[] = { .1f, .2f, .3f, .04f, .05f + .07f * .707f, .06f + .08f * .707f }; check("7.1 on 5.1", 8, eight, 6, w); }
    check("7.1 on 7.1", 8, eight, 8, eight);
    { const float w[] = { .1f, .2f, 0, 0, 0, 0 }; check("stereo on 5.1", 2, two, 6, w); }
    s_ports[0].in_use = 0; s_speakers = 2;
    for (int n = 6; n <= 8; n += 2) {
        char e[32]; snprintf(e, sizeof e, "AUDIO_SPEAKERS=%d", n); _putenv(e);
        const int r = audio_backend_init(); int taken = 0;
        for (int i = 0; i < 200; i++) { if (audio_backend_room() >= CELL_AUDIO_BLOCK_SAMPLES) { audio_backend_submit(s_mix_buffer, CELL_AUDIO_BLOCK_SAMPLES); taken++; } else audio_backend_wait(); }
        const int ok = !r && s_speakers == n && taken > 20; printf("Windows takes %d speakers: %d blocks played  %s\n", n, taken, ok ? "PASS" : "FAIL"); if (!ok) s_bad++;
        audio_backend_shutdown();
    }
    printf(s_bad ? "%d wrong\n" : "all right\n", s_bad); return s_bad;
}

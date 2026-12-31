// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_MEMLOG_H
#define RSX_MEMLOG_H
/* LD_MEM_LOG=1: every 600 frames what the renderer's own memory is used for: the most a frame put into each ring, the
 * recording ring, the vertex cache by the age of its spans, the texture heaps, what Windows says about the card's
 * memory and the process. Included once, by rsx_live_draw.c. */
#include <psapi.h>
static IDXGIAdapter3* ld_memlog_adapter(void)
{
    static IDXGIAdapter3* a; static int tried;
    if (tried) return a;
    tried = 1;
    LUID id = {0}; g.dev->lpVtbl->GetAdapterLuid(g.dev, &id);
    IDXGIFactory4* f = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory4, (void**)&f)) || !f) return NULL;
    if (FAILED(f->lpVtbl->EnumAdapterByLuid(f, id, &IID_IDXGIAdapter3, (void**)&a))) a = NULL;
    f->lpVtbl->Release(f);
    return a;
}
static void ld_memlog_tick(void)
{
    if (!ld_mem_log()) return;
    enum { AGES = 6 };
    static const u32 age_of[AGES - 1] = { 2u, 60u, 600u, 3600u, 10800u };
    static u64 bytes[AGES], fill_seen, fill_most, fill_most_ever, rp_seen, rp_most, rp_behind;
    static u32 spans[AGES], largest, last;
    /* a 512th of the spans a frame: the table is 21 MB, reading it at once would be a slow frame of its own */
    if (gc.on == 1)
        for (u32 i = g_ld_frames & 511u; i < GC2_SLOTS; i += 512u) {
            const gc2_entry* e = &gc.e2[i];
            if (e->state != GC_CACHED || !e->vb_len) continue;
            const u32 age = g_ld_frames - e->last_frame;
            u32 k = 0; while (k < AGES - 1u && age > age_of[k]) k++;
            bytes[k] += e->vb_len; spans[k]++; if (e->vb_len > largest) largest = e->vb_len;
        }
    { const u64 f = gc.fill_bytes < fill_seen ? gc.fill_bytes : gc.fill_bytes - fill_seen; fill_seen = gc.fill_bytes;
      if (f > fill_most) fill_most = f; if (f > fill_most_ever) fill_most_ever = f; }
    if (g_rp.on > 0) {
        const u64 made = g_rp.pos - rp_seen, behind = g_rp.pos - (u64)g_rp.r; rp_seen = g_rp.pos;
        if (made > rp_most) rp_most = made; if (behind > rp_behind) rp_behind = behind;
    }
    if (g_ld_frames - last < 512u) return;
    last = g_ld_frames;
    const double mb = 1.0 / 1048576.0;
    fprintf(stderr, "[mem] frame %u, most in a frame (since the last line / ever, frame, of a ring of):", g_ld_frames);
    for (u32 i = 0; i < LR_N; i++) { fprintf(stderr, " %s %.2f / %.2f MB, %u, %.0f;", g_lr_name[i], g_lr.most[i] * mb, g_lr.ever[i] * mb, g_lr.ever_frame[i], g_lr.size[i] * mb); g_lr.most[i] = 0; }
    fprintf(stderr, " recording ring %.2f MB, behind %.2f, full %llu times; converted into the cache %.2f / %.2f MB\n",
            rp_most * mb, rp_behind * mb, g_rp.n_full_waits, fill_most * mb, fill_most_ever * mb);
    rp_most = rp_behind = fill_most = 0;
    for (u32 i = 0; i < LR_N; i++) {
        fprintf(stderr, "[mem] frames by %s, up to 64 KB, 128 KB, ... 64 MB, more:", g_lr_name[i]);
        for (u32 s = 0; s < LR_STEPS; s++) fprintf(stderr, " %u", g_lr.step[i][s]);
        fputc('\n', stderr);
    }
    fprintf(stderr, "[mem] vertex cache %.0f MB in pieces of %u MB together, drawn within 2 frames %.0f MB (%u spans), 60 %.0f (%u), 600 %.0f (%u), 3600 %.0f (%u), 10800 %.0f (%u), older %.0f (%u); "
                    "largest span %.1f MB; free stretches %u, waiting to be free %u\n",
            gc.vb_used * mb, gc.vb_have >> 20, bytes[0] * mb, spans[0], bytes[1] * mb, spans[1], bytes[2] * mb, spans[2], bytes[3] * mb, spans[3],
            bytes[4] * mb, spans[4], bytes[5] * mb, spans[5], largest * mb, g_gcv_n, g_gcv_pt - g_gcv_ph);
    memset(bytes, 0, sizeof bytes); memset(spans, 0, sizeof spans); largest = 0;
    u32 heaps = 0, tex = 0; u64 heap_used = 0, heap_free = 0;
    for (u32 k = 0; k < g_tp.n_heaps; k++) if (g_tp.heap[k]) { heaps++; heap_used += g_tp.used[k]; }
    for (u32 i = 0; i < g_tp.n_free; i++) heap_free += g_tp.free_slots[i].size;
    for (u32 i = 0; i < g.n_textures; i++) tex += g.textures[i].tex != NULL;
    DXGI_QUERY_VIDEO_MEMORY_INFO own = {0}, shared = {0}; IDXGIAdapter3* const a = ld_memlog_adapter();
    if (a) { a->lpVtbl->QueryVideoMemoryInfo(a, 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &own);
             a->lpVtbl->QueryVideoMemoryInfo(a, 0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared); }
    PROCESS_MEMORY_COUNTERS_EX me = { .cb = sizeof me };
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&me, sizeof me))
        fprintf(stderr, "[mem] process: private %.0f MB, in RAM %.0f MB, most ever in RAM %.0f MB, shared GPU memory %.0f MB (frame %u)\n",
                me.PrivateUsage * mb, me.WorkingSetSize * mb, me.PeakWorkingSetSize * mb, shared.CurrentUsage * mb, g_ld_frames);
    fprintf(stderr, "[mem] card: own memory %.0f of %.0f MB, shared %.0f of %.0f MB; textures %u in %u heaps of 64 MB (%.0f MB used, %.0f of it free places), %llu with one of their own; "
                    "%u let go early (%.0f MB), %u of them made again unchanged (%.0f MB); places %u, free %u; %u surfaces, %u depth buffers, %u vertex textures, %u pipelines\n",
            own.CurrentUsage * mb, own.Budget * mb, shared.CurrentUsage * mb, shared.Budget * mb, tex, heaps, heap_used * mb, heap_free * mb, g_tp.committed,
            g_tex_early.n, g_tex_early.bytes * mb, g_tex_early.back, g_tex_early.back_bytes * mb, g.n_textures, g_tex_n_dead,
            g.n_surfaces, g.n_zdepths, g.n_vtex, g.n_psos);
}
#endif

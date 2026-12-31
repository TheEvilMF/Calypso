// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_RINGS_H
#define RSX_RINGS_H
/* The rings of a frame: texture data on its way to the card, vertices, indices, both constant arenas. Included once, by
 * rsx_live_draw.c.
 *
 * The two sets of them were 966 MB, made at every start and sized for the days when every vertex went through them in every
 * frame. Now almost all come from the vertex cache, and the fullest frames are a level's first two, before it knows them:
 * 26 MB of texture data, 33 of vertices, 4 of indices, 26 and 1 of constants (2026-12-22, one player, at most 3,000 draws).
 * They start with about twice that, and one that a frame fills to three quarters gets a buffer twice as large, up to the old
 * size. That buffer is made by a thread of its own (Windows clears new memory, up to 1 ms per MB: too long for a frame) and
 * takes the place of the old one at a present, right after the two sets have changed places: whatever read the set about
 * to be used has been waited for by then. It is not free of charge even so: whatever makes or frees memory on the card while
 * it is made waits for it, and the driver does that inside a submit now and then (two frames of 60 ms at a level's start,
 * 2026-12-22, when the rings began smaller). So a ring that has to grow in play is one that started too small.
 * LD_MEM_LOG=1 prints how full they get (rsx_memlog.h). */
enum { LR_UPLOAD, LR_VB, LR_IB, LR_CB, LR_PSCB, LR_N };
#define LR_STEPS 12u                      /* 64 KB, 128 KB, ... 64 MB, more */
static struct {
    u32 size[LR_N], other[LR_N], want[LR_N];              /* bytes: of the set in use, of the other one, what both should get */
    u32 replaced;                                         /* counts exchanged buffers: addresses looked up before are void */
    u64 before;                                           /* texture data of this frame in arenas already full */
    u32 most[LR_N], ever[LR_N], ever_frame[LR_N], step[LR_N][LR_STEPS];
} g_lr = { .size = { 48u << 20, 64u << 20, 16u << 20, CB_BLOCK_ALIGNED * 8192u, CB_BLOCK_ALIGNED * 1024u } };
static const u32 g_lr_top[LR_N] = { 64u << 20, 256u << 20, 64u << 20, CB_BLOCK_ALIGNED * 8192u, CB_BLOCK_ALIGNED * 4096u };
static const char* const g_lr_name[LR_N] = { "texture data", "vertices", "indices", "vertex constants", "pixel constants" };
#define UPLOAD_SIZE       (g_lr.size[LR_UPLOAD])
#define VERT_BUFFER_SIZE  (g_lr.size[LR_VB])
#define INDEX_BUFFER_SIZE (g_lr.size[LR_IB])
#define CB_RING_BYTES     (g_lr.size[LR_CB])
#define PS_CB_RING_BYTES  (g_lr.size[LR_PSCB])

/* ---- buffers in main memory, made and let go by a thread of their own: one order each for the rings, one for the vertex
 * cache's next piece */
enum { NB_FREE, NB_ASKED, NB_THERE, NB_NONE };
#define NB_GEOM LR_N
#define NB_CARD (LR_N + 1)                /* a piece of the vertex cache once more, in the memory of the card (gcl_*) */
static struct { volatile LONG state; u32 bytes; ID3D12Resource* buf; u8* map; } g_nb[LR_N + 2];
static struct { ID3D12Resource* buf[32]; volatile LONG put, got; } g_nb_old;
static HANDLE g_nb_wake;
static int ld_mem_log(void) { static int on = -1; if (on < 0) { const char* e = getenv("LD_MEM_LOG"); on = e ? atoi(e) != 0 : 0; } return on; }
static void ld_nb_say(const LARGE_INTEGER* t0, const char* what, u32 bytes)      /* t_ns: from and to, on the clock of the [hitch] lines */
{
    LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); const double ns = 1e9 / (double)f.QuadPart, a = (double)t0->QuadPart * ns, b = (double)t.QuadPart * ns;
    if (what) fprintf(stderr, "[mem] a buffer of %u MB made in %.1f ms (%s, frame %u); t_ns %.0f-%.0f\n", bytes >> 20, (b - a) / 1e6, what, g_ld_frames, a, b);
    else fprintf(stderr, "[mem] a buffer let go in %.1f ms (frame %u); t_ns %.0f-%.0f\n", (b - a) / 1e6, g_ld_frames, a, b);
}
static ID3D12Resource* ld_guest_buffer(D3D12_HEAP_TYPE type, UINT64 bytes);
static ID3D12Resource* ld_nb_make(u64 bytes, u8** map)
{
    D3D12_RANGE none = { 0, 0 };
    ID3D12Resource* r = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, bytes);
    if (r && FAILED(r->lpVtbl->Map(r, 0, &none, (void**)map))) { r->lpVtbl->Release(r); r = NULL; }
    return r;
}
static ID3D12Resource* gcl_piece(u64 bytes, u8** map); static ID3D12Resource* gcl_twin(u64 bytes);
static DWORD WINAPI ld_nb_thread(void* unused)
{
    (void)unused;
    LARGE_INTEGER t0;
    for (;;) {
        WaitForSingleObject(g_nb_wake, INFINITE);
        for (u32 i = 0; i <= NB_CARD; i++)
            if (g_nb[i].state == NB_ASKED) {
                QueryPerformanceCounter(&t0);
                g_nb[i].buf = i == NB_CARD ? gcl_twin(g_nb[i].bytes) : i == NB_GEOM ? gcl_piece(g_nb[i].bytes, &g_nb[i].map) : ld_nb_make(g_nb[i].bytes, &g_nb[i].map);
                if (ld_mem_log()) ld_nb_say(&t0, i == NB_CARD ? "vertex cache, on the card" : i == NB_GEOM ? "vertex cache" : g_lr_name[i], g_nb[i].bytes);
                if (!g_nb[i].buf && i != NB_CARD) fprintf(stderr, "[rings] no memory for a buffer of %u MB\n", g_nb[i].bytes >> 20);
                InterlockedExchange(&g_nb[i].state, g_nb[i].buf ? NB_THERE : NB_NONE);
            }
        while (g_nb_old.got != g_nb_old.put) {
            ID3D12Resource* const r = g_nb_old.buf[g_nb_old.got & 31];
            QueryPerformanceCounter(&t0);
            r->lpVtbl->Release(r); InterlockedIncrement(&g_nb_old.got);
            if (ld_mem_log()) ld_nb_say(&t0, NULL, 0);
        }
    }
}
static int ld_nb_awake(void)
{
    if (!g_nb_wake) {
        g_nb_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE t = g_nb_wake ? CreateThread(NULL, 1u << 20, ld_nb_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL) : NULL;
        if (!t) return 0;
        SetThreadDescription(t, L"rsx-buffers"); SetThreadPriority(t, THREAD_PRIORITY_HIGHEST); CloseHandle(t);      /* interrupted in the middle it would make others wait longer */
    }
    SetEvent(g_nb_wake);
    return 1;
}
static void ld_nb_ask(u32 i, u32 bytes) { g_nb[i].bytes = bytes; InterlockedExchange(&g_nb[i].state, NB_ASKED); if (!ld_nb_awake()) g_nb[i].state = NB_NONE; }
/* Nothing on the card may still read it. */
static void ld_nb_let_go(ID3D12Resource* r)
{
    if (g_nb_old.put - g_nb_old.got >= 32) { r->lpVtbl->Release(r); return; }
    g_nb_old.buf[g_nb_old.put & 31] = r; InterlockedIncrement(&g_nb_old.put); ld_nb_awake();
}

/* ---- the rings */
static void ld_ring_want(u32 i, u64 bytes)
{
    if (g_lr.want[i] < g_lr.size[i]) g_lr.want[i] = g_lr.size[i];
    while (g_lr.want[i] < bytes && g_lr.want[i] < g_lr_top[i])
        g_lr.want[i] = g_lr.want[i] > g_lr_top[i] / 2u ? g_lr_top[i] : g_lr.want[i] * 2u;
}
/* Before the rings start again from zero, and at the end of a frame. */
static void ld_ring_note(int frame_end)
{
    const u64 used[LR_N] = { g_lr.before + g.upload_used, g.vb_used, g.ib_used, g.cb_used, g.ps_cb_used };
    for (u32 i = 0; i < LR_N; i++) {
        if (used[i] > g_lr.size[i] / 4u * 3u) ld_ring_want(i, used[i] / 3u * 4u + 1u);
        if (used[i] > g_lr.most[i]) g_lr.most[i] = (u32)used[i];
        if (used[i] > g_lr.ever[i]) { g_lr.ever[i] = (u32)used[i]; g_lr.ever_frame[i] = g_ld_frames; }
        if (frame_end) { u32 s = 0; while (s < LR_STEPS - 1u && used[i] > ((u64)65536u << s)) s++; g_lr.step[i][s]++; }
    }
    g_lr.before = 0;
}
static void ld_ring_replace(u32 i, ID3D12Resource* buf, u8* map, u32 bytes)
{
    ID3D12Resource** const at[LR_N] = { &g.upload, &g.vb, &g.ib, &g.cb, &g.ps_cb };
    u8** const to[LR_N] = { &g.upload_mapped, &g.vb_mapped, (u8**)&g.ib_mapped, &g.cb_mapped, &g.ps_cb_mapped };
    ld_nb_let_go(*at[i]);
    *at[i] = buf; *to[i] = map; g_lr.size[i] = bytes; g_lr.replaced++;
}
/* At a present, when nothing on the card reads the set about to be used any more. */
static void ld_rings_grow(void)
{
    if ((g_ld_frames & 1023u) == 0) for (u32 i = 0; i <= NB_CARD; i++) if (g_nb[i].state == NB_NONE) g_nb[i].state = NB_FREE;      /* refused: there may be memory by now */
    for (u32 i = 0; i < LR_N; i++) {
        if (g_lr.size[i] >= g_lr.want[i]) continue;
        if (g_nb[i].state == NB_FREE) ld_nb_ask(i, g_lr.want[i]);
        else if (g_nb[i].state == NB_THERE) {
            fprintf(stderr, "[rings] %s: %.0f instead of %.0f MB (most in a frame so far %.1f MB; frame %u)\n",
                    g_lr_name[i], g_nb[i].bytes / 1048576.0, g_lr.size[i] / 1048576.0, g_lr.ever[i] / 1048576.0, g_ld_frames);
            ld_ring_replace(i, g_nb[i].buf, g_nb[i].map, g_nb[i].bytes);
            g_nb[i].state = NB_FREE;
        }
    }
}
/* One draw larger than a whole ring: the frame waits for the card and gets a ring it fits into. */
static void ld_rings_fit(u64 vb, u64 ib)
{
    const u64 need[2] = { vb, ib };
    ld_flush(LD_FLUSH_VERTEX_RING);
    g.vb_used = 0; g.ib_used = 0; g.cb_used = 0; g.ps_cb_used = 0;
    g.srv_ring_used = 0; g_srv_ring_epoch++; g.smp_ring_used = 0;
    for (u32 k = 0; k < 2u; k++) {
        const u32 i = k ? LR_IB : LR_VB; u8* map = NULL;
        if (need[k] <= g_lr.size[i] || need[k] > g_lr_top[i]) continue;
        ld_ring_want(i, need[k]);
        ID3D12Resource* const r = ld_nb_make(g_lr.want[i], &map);
        if (r) ld_ring_replace(i, r, map, g_lr.want[i]);
    }
}
static void retire_texture(ID3D12Resource* tex);
/* Room for a texture's data: when the arena is too full for it, this frame goes on in a new one and the old one goes with the
 * frame. (Until 2026-12-22 the mip levels that did not fit were left out and showed what the memory had held before.) */
static int ld_upload_room(u64 bytes)
{
    if (((g.upload_used + 511u) & ~511u) + bytes <= UPLOAD_SIZE) return 1;
    u8* map = NULL; const u32 size = bytes > g_lr.size[LR_UPLOAD] ? (u32)bytes : g_lr.size[LR_UPLOAD];
    ID3D12Resource* const r = ld_nb_make(size, &map);
    if (!r) return 0;
    retire_texture(g.upload);
    g_lr.before += g.upload_used;
    g.upload = r; g.upload_mapped = map; g.upload_used = 0; g_lr.size[LR_UPLOAD] = size;
    return 1;
}
#endif

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Pictures the program draws on before they are shown (rsx_live_draw.h, rsx_sheets): the button symbols on the game's HUD and font
 * sheets. Part of rsx_live_draw.c.
 *
 * Bringing the font strip to 8192x256, painting it and making its mips took the thread that draws the game 39 ms on a quiet PC and
 * 70 to 117 ms on a busy one, in the middle of a match: at the first keyboard, Xbox or Switch symbol, and at every change of
 * controller. A thread of its own does it now, from a copy of the sheet's bytes; the drawing thread only makes the texture and
 * records the copy. Until the picture is ready the sheet stays as it was: with the symbols of the controller before, or the game's.
 * A big sheet (the controller beside the lessons of the training, 1024x1024) keeps the pack's size or its own instead of four times it.
 * LD_SHEET_THREAD=0: on the spot, as before (the same picture, byte for byte). */
#define SHEETS 13
typedef struct { ID3D12Resource* up; u32 w, h, n; } sheet_pic;      /* RGBA8 with n levels, in a buffer to copy from; up NULL = nothing was drawn */
static struct {
    SRWLOCK lock; LONG running;
    struct {
        u8* game;                                   /* the game's sheet (DXT5), once it was bound */
        char file[MAX_PATH * 2]; int from;          /* the pack's (2) or a mod's (1) picture; 0 = none */
        unsigned state; u32 asked; int todo;        /* what it is made for (rsx_sheet_state), that and its source as one number */
        sheet_pic now, next; int ready;             /* what the textures are made from; the newer one, not taken over yet */
    } s[2 * SHEETS];                                /* the second half: the versions for the first view of a split screen (rsx_sheet_state_first); `game` is in the first half only */
} g_sh;
static unsigned g_sheet_own;                        /* the state of the version asked for now, 0 = the ordinary one */

static int sheet_index(u64 hash)
{
    if (rsx_sheets && rsx_sheet_state && rsx_sheet_paint) for (int i = 0; i < SHEETS && rsx_sheets[i].hash; i++) if (rsx_sheets[i].hash == hash) return i;
    return -1;
}
static int sheet_threaded(void) { static int on = -1; if (on < 0) { const char* e = getenv("LD_SHEET_THREAD"); on = e ? atoi(e) != 0 : 1; } return on; }

/* The sheet at *up times the game's size with its mips one after another, drawn on: from the picture in `file` (dx10 BC7 or RGBA8,
 * twice the size, a small sheet's four times: the second pack's) or the game's own blocks. The number of levels, 0 = nothing to draw, or a mod's picture that goes in as it is. */
static u32 sheet_pixels(u64 hash, unsigned state, u32 tw, u32 th, const u8* game, const char* file, int from, u32* up, u8** out)
{
    u8* hd = NULL; long hd_len = 0; u32 n = 0;
    if (from) {
        FILE* f = fopen(file, "rb");
        if (f) { fseek(f, 0, SEEK_END); hd_len = ftell(f); fseek(f, 0, SEEK_SET); hd = hd_len > 148 && hd_len < (8 << 20) ? (u8*)malloc((size_t)hd_len) : NULL;
                 if (hd && (fread(hd, 1, (size_t)hd_len, f) != (size_t)hd_len || memcmp(hd, "DDS ", 4))) { free(hd); hd = NULL; } fclose(f); }
    }
    u32 hh = 0, ww = 0; if (hd) { memcpy(&hh, hd + 12, 4); memcpy(&ww, hd + 16, 4); }
    const int little = tw * th <= 131072u, fits = hd && ((ww == tw * 2u && hh == th * 2u) || (little && ww == tw * 4u && hh == th * 4u));
    *up = little ? 4u : fits ? 2u : 1u; const u32 N = tw * *up, M = th * *up;
    if (from == 1 && !(fits && memcmp(hd + 84, "DXT", 3))) { free(hd); return 0; }     /* another size, or packed another way */
    u8* src = (u8*)malloc((size_t)tw * th * (fits && ww > tw * 2u ? 64u : 16u)); u8* px = (u8*)malloc((size_t)N * M * 4u * 3u / 2u + 256u); u32 sw = tw, sh = th; int ok = 0;
    if (src && px) {
        if (fits) {
            const size_t c = (size_t)ww * hh;
            if (!memcmp(hd + 84, "DX10", 4)) ok = (size_t)hd_len >= 148u + c && sheet_bc7(hd + 148, ww, hh, src);
            else if ((size_t)hd_len >= 128u + c * 4u) { memcpy(src, hd + 128, c * 4u); ok = 1; }
            if (ok) { sw = ww; sh = hh; }
        }
        if (!ok && game) { sheet_bc3(game, tw, th, src); ok = 1; }
    }
    if (ok) {
        const u32 k = N / sw;       /* 1, 2 or 4: between texels as the sampler would */
        for (u32 y = 0; y < M; y++) {
            const int fy = (int)(2 * y + 1) * 128 / (int)k - 128, y0 = fy >> 8, wy = fy & 255; const u8* a = src + (size_t)(y0 < 0 ? 0 : y0) * sw * 4; const u8* b = src + (size_t)(y0 + 1 >= (int)sh ? (int)sh - 1 : y0 + 1) * sw * 4;
            for (u32 x = 0; x < N; x++) {
                const int fx = (int)(2 * x + 1) * 128 / (int)k - 128, x0 = fx >> 8, wx = fx & 255, i0 = (x0 < 0 ? 0 : x0) * 4, i1 = (x0 + 1 >= (int)sw ? (int)sw - 1 : x0 + 1) * 4;
                for (int c = 0; c < 4; c++) px[((size_t)y * N + x) * 4 + c] = (u8)(((a[i0 + c] * (256 - wx) + a[i1 + c] * wx) * (256 - wy) + (b[i0 + c] * (256 - wx) + b[i1 + c] * wx) * wy + 32768) >> 16);
            }
        }
        if (rsx_sheet_paint(hash, state, px, N, M)) {
            u8* at = px;
            for (u32 w = N, h = M;; ) {
                n++; if ((w == 1u && h == 1u) || n == 14u) break;
                u8* const nx = at + (size_t)w * h * 4; const u32 w2 = w > 1u ? w >> 1 : 1u, h2 = h > 1u ? h >> 1 : 1u; const size_t dx = w > 1u ? 4u : 0u, dy = h > 1u ? (size_t)w * 4u : 0u;
                for (u32 y = 0; y < h2; y++) for (u32 x = 0; x < w2; x++) for (u32 c = 0; c < 4; c++) {
                    const u8* q = at + (size_t)y * 2u * dy + (size_t)x * 2u * dx + c; nx[((size_t)y * w2 + x) * 4 + c] = (u8)((q[0] + q[dx] + q[dy] + q[dx + dy] + 2) >> 2); }
                at = nx; w = w2; h = h2;
            }
        }
    }
    free(src); free(hd); if (n) *out = px; else free(px);
    return n;
}
/* Where level m of a picture lies in its buffer: rows of whole 256 bytes, levels at whole 512. */
static UINT64 sheet_level(u32* w, u32* h, u32* pitch, UINT64* end, u32 m)
{
    if (m) { *w = *w > 1u ? *w >> 1 : 1u; *h = *h > 1u ? *h >> 1 : 1u; }
    *pitch = (*w * 4u + 255u) & ~255u; const UINT64 at = (*end + 511u) & ~(UINT64)511u; *end = at + (UINT64)*pitch * *h; return at;
}
static sheet_pic sheet_make(u64 hash, unsigned state, u32 tw, u32 th, const u8* game, const char* file, int from)
{
    u8* px = NULL; u32 up = 4; const u32 levels = sheet_pixels(hash, state, tw, th, game, file, from, &up, &px); sheet_pic p = { NULL, tw * up, th * up, levels };
    if (!p.n) return p;
    u32 w = p.w, h = p.h, pitch; UINT64 end = 0; for (u32 m = 0; m < p.n; m++) sheet_level(&w, &h, &pitch, &end, m);
    p.up = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, end); u8* to = NULL; const D3D12_RANGE none = {0, 0};
    if (p.up && SUCCEEDED(p.up->lpVtbl->Map(p.up, 0, &none, (void**)&to))) {
        const u8* from_px = px; w = p.w; h = p.h; end = 0;
        for (u32 m = 0; m < p.n; m++) { const UINT64 at = sheet_level(&w, &h, &pitch, &end, m); for (u32 y = 0; y < h; y++, from_px += (size_t)w * 4) memcpy(to + at + (size_t)y * pitch, from_px, (size_t)w * 4); }
        p.up->lpVtbl->Unmap(p.up, 0, NULL);
    } else if (p.up) { p.up->lpVtbl->Release(p.up); p.up = NULL; }
    free(px); return p;
}
/* Makes what was asked for until nothing is left. */
static DWORD WINAPI sheet_work(LPVOID own_thread)
{
    if (own_thread) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);      /* the game's threads first */
    for (;;) {
        char file[MAX_PATH * 2]; int i = 0;
        AcquireSRWLockExclusive(&g_sh.lock);
        while (i < 2 * SHEETS && !g_sh.s[i].todo) i++;
        if (i == 2 * SHEETS) { g_sh.running = 0; ReleaseSRWLockExclusive(&g_sh.lock); return 0; }
        g_sh.s[i].todo = 0; const unsigned state = g_sh.s[i].state; const int from = g_sh.s[i].from; memcpy(file, g_sh.s[i].file, sizeof file); const u8* game = g_sh.s[i % SHEETS].game;
        ReleaseSRWLockExclusive(&g_sh.lock);
        const sheet_pic p = sheet_make(rsx_sheets[i % SHEETS].hash, state, rsx_sheets[i % SHEETS].w, rsx_sheets[i % SHEETS].h, game, file, from);
        { static LONG said; if (InterlockedIncrement(&said) <= 48) { fprintf(stderr, "[sheets] %016llX%s for state %X from %s: %u levels%s\n", (unsigned long long)rsx_sheets[i % SHEETS].hash, i >= SHEETS ? " (first view)" : "", state, from ? "the pack" : "the game", p.n, p.up ? "" : ", NOT MADE"); fflush(stderr); } }
        AcquireSRWLockExclusive(&g_sh.lock);
        if (g_sh.s[i].ready && g_sh.s[i].next.up) g_sh.s[i].next.up->lpVtbl->Release(g_sh.s[i].next.up);      /* nobody drew from it yet */
        g_sh.s[i].next = p; g_sh.s[i].ready = 1; if (!p.up && !game) g_sh.s[i].asked = 0;      /* asked for before the game showed it, and the pack's cannot be used: again as soon as its own blocks are there */
        ReleaseSRWLockExclusive(&g_sh.lock);
        if (own_thread) InterlockedOr(&g_sheets_changed, 2);
    }
}
/* Asks for sheet i as `state` wants it. 0 = it is there or on its way. */
static int sheet_ask(int i, unsigned state, const char* file, int from)
{
    u32 k = 2166136261u; for (u32 b = 0; b < 4; b++) k = (k ^ (state >> (8 * b) & 255u)) * 16777619u;
    if (from) for (const char* c = file; *c; c++) k = (k ^ (u8)*c) * 16777619u;
    k |= 1u;
    AcquireSRWLockExclusive(&g_sh.lock);
    const int fresh = g_sh.s[i].asked != k;
    if (fresh) { g_sh.s[i].asked = k; g_sh.s[i].state = state; g_sh.s[i].from = from; snprintf(g_sh.s[i].file, sizeof g_sh.s[i].file, "%s", from ? file : ""); g_sh.s[i].todo = 1; }
    const int start = fresh && !g_sh.running; if (start) g_sh.running = 1;
    ReleaseSRWLockExclusive(&g_sh.lock);
    if (start) { HANDLE th = sheet_threaded() ? CreateThread(NULL, 0, sheet_work, (LPVOID)1, 0, NULL) : NULL; if (th) CloseHandle(th); else sheet_work(NULL); }
    return fresh;
}
/* The texture for a sheet the program draws on, NULL = it is made as any other: nothing to draw, or not ready yet. */
static ID3D12Resource* ld_sheet_texture(int i, const rsx_dsp_texture* t, const char* file, int from)
{
    const u32 tw = t->width, th = t->height; const unsigned state = g_sheet_own ? g_sheet_own : rsx_sheet_state(); ID3D12Resource* r = NULL;
    if (tw != rsx_sheets[i].w || th != rsx_sheets[i].h || (tw & 3u) || (th & 3u) || tw * th > 4194304u || tw > 2048u || th > 2048u || (t->format & 0x9Fu) != TEX_FMT_DXT45) return NULL;
    if (!g_sh.s[i].game) { const u8* g8 = guest_ptr(t->location, t->offset, tw * th); u8* c = g8 ? (u8*)malloc((size_t)tw * th) : NULL; if (c) { memcpy(c, g8, (size_t)tw * th);
        AcquireSRWLockExclusive(&g_sh.lock); g_sh.s[i].game = c; ReleaseSRWLockExclusive(&g_sh.lock); } }
    if (!state) return NULL;
    if (g_sheet_own) i += SHEETS;
    sheet_ask(i, state, file, from);
    AcquireSRWLockExclusive(&g_sh.lock);
    if (g_sh.s[i].ready) { if (g_sh.s[i].now.up) retire_texture(g_sh.s[i].now.up); g_sh.s[i].now = g_sh.s[i].next; g_sh.s[i].ready = 0; }
    ReleaseSRWLockExclusive(&g_sh.lock);
    const sheet_pic p = g_sh.s[i].now; if (!p.up) return NULL;
    D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = p.w; rd.Height = p.h; rd.DepthOrArraySize = 1;
    rd.MipLevels = (u16)p.n; rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; rd.SampleDesc.Count = 1;
    if (FAILED(ld_tp_create(&rd, D3D12_RESOURCE_STATE_COPY_DEST, &r))) return NULL;
    u32 w = p.w, h = p.h, pitch; UINT64 end = 0;
    for (u32 m = 0; m < p.n; m++) {
        D3D12_TEXTURE_COPY_LOCATION src = {0}, dst = {0};
        src.pResource = p.up; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; src.PlacedFootprint.Offset = sheet_level(&w, &h, &pitch, &end, m);
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM; src.PlacedFootprint.Footprint.Width = w; src.PlacedFootprint.Footprint.Height = h;
        src.PlacedFootprint.Footprint.Depth = 1; src.PlacedFootprint.Footprint.RowPitch = pitch;
        dst.pResource = r; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = m;
        g.list->lpVtbl->CopyTextureRegion(g.list, &dst, 0, 0, 0, &src, NULL);
    }
    D3D12_RESOURCE_BARRIER b = {0}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = r; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    return r;
}
/* Another controller or other keys (1), pictures ready (2): which sheets are asked for, and whether their textures are made again. A
 * sheet the pack has is made before the game shows it for the first time. */
static void ld_sheets_tick(void)
{
    const LONG what = InterlockedExchange(&g_sheets_changed, 0); if (!rsx_sheets || !rsx_sheet_state || !rsx_sheet_paint) return;
    int again = (what & 2) != 0; const unsigned state = rsx_sheet_state();
    if ((what & 1) && (!state || !sheet_threaded())) again = 1;
    else if (what & 1) for (int i = 0; i < SHEETS && rsx_sheets[i].hash; i++) {
        char path[MAX_PATH * 2]; rsx_dsp_texture t; memset(&t, 0, sizeof t); t.width = rsx_sheets[i].w; t.height = rsx_sheets[i].h;
        const int from = ld_hd_file(rsx_sheets[i].hash, &t, path, sizeof path);
        if ((g_sh.s[i].game || from) && !sheet_ask(i, state, path, from)) again = 1;
    }
    if (what & 1) for (int i = SHEETS; i < 2 * SHEETS; i++) if (g_sh.s[i].asked) again = 1;
    if (again) for (u32 i = 0; i < g.n_textures; i++) if (sheet_index(g.textures[i].content_hash) >= 0) tp_forget(&g.textures[i]);
}

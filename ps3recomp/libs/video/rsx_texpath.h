// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A texture's way from the game's memory to the card, short for the thread that draws. Part of rsx_live_draw.c.
 *
 * Two of three slow frames of a match stand where the game brings in new textures, 0.36 ms each, and the unpacking was a sixth of
 * that. Every cure has its bit of the optimization mask (LD_OPT_OFF, LD_AB):
 *  14  one or four bytes a texel: the card reads them as they lie, the view puts the channels in order. A new letter in the
 *      interface's 1024x1024 sheet cost 1.7 to 3.6 ms, all of it was unpacked
 *  15  the first and the last page of a texture belong to its neighbours too: when nothing else was written, only its own bytes in
 *      those two are read again, not all of it
 *  16  the hash over all its bytes is made only for those who ask for it: a pack, a mod, the sheets with button symbols
 *  17  a pack's or a mod's picture is read by a thread while a match runs; until then the game's own is shown (rsx_hd.h)
 *  18  64 MB of card memory are kept ready by a thread, and what is empty is given back there */
#ifndef RSX_TEXPATH_H
#define RSX_TEXPATH_H

/* ---- 14 ---- */
/* 0 = unpacked, 1 = one byte a texel, 2 = four: alpha, red, green, blue. What a sampler reads outside of the picture (the border) is
 * not put in order on every card, so a texture with one stays unpacked; so do the ones a debug dump writes from the unpacked form. */
static int tp_has_border(const rsx_dsp_texture* t) { return (t->wrap & 0xFu) == 4u || (t->wrap >> 8 & 0xFu) == 4u; }
static u8 tp_as_it_lies(const rsx_dsp_texture* t)
{
    static int dumps = -1; if (dumps < 0) dumps = getenv("LD_PLANE_DUMP") || getenv("LD_TEXRGBA_DUMP");
    if (!ld_opt(14) || dumps || t->cubemap || tp_has_border(t)) return 0;
    const u32 f = t->format & TEX_FMT_BASE_MASK & ~(u32)TEX_FMT_UNNORM;
    return f == TEX_FMT_B8 ? 1 : f == TEX_FMT_A8R8G8B8 ? 2 : 0;
}
/* The view's channel order for such a texture: what decode_texel makes of the game's order, asked of the card. */
static UINT tp_view_order(u8 raw, u32 remap)
{
    static const u32 comp[4] = { 1, 2, 3, 0 };                                  /* red, green, blue, alpha in the RSX's numbers */
    UINT m = 1u << 12;
    for (u32 o = 0; o < 4; o++) {
        const u32 op = remap >> (8 + comp[o] * 2) & 3u, from = remap >> (comp[o] * 2) & 3u;      /* 0 = zero, 1 = one, else a channel */
        m |= (op == 0 ? 4u : op == 1 ? 5u : raw == 2 ? from : from ? 0u : 5u) << (3 * o);        /* a single byte has no alpha: one */
    }
    return m;
}
/* Swizzled: the bits of x and of y take turns in a texel's number. x and y have their own bits in it, and counting within them is
 * a subtraction: next = (now - bits) & bits. */
static void tp_swizzle(u32 w, u32 h, u32* bx, u32* by)
{
    u32 bit = 1; *bx = *by = 0;
    for (u32 x = log2_u32(w), y = log2_u32(h); x || y; ) { if (x) { *bx |= bit; bit <<= 1; x--; } if (y) { *by |= bit; bit <<= 1; y--; } }
}
static void tp_unswizzle(u8* to, const u8* from, u32 w, u32 h, u32 bytes)
{
    u32 bx, by; tp_swizzle(w, h, &bx, &by);
    if (bytes == 1) { for (u32 y = 0, iy = 0; y < h; y++, iy = (iy - by) & by) for (u32 x = 0, ix = 0; x < w; x++, ix = (ix - bx) & bx) *to++ = from[ix | iy]; }
    else for (u32 y = 0, iy = 0; y < h; y++, iy = (iy - by) & by) for (u32 x = 0, ix = 0; x < w; x++, ix = (ix - bx) & bx, to += 4) memcpy(to, from + (size_t)(ix | iy) * 4u, 4);
}
/* The texture itself. Rows without gaps are copied straight from the game's memory, by the workers (optimization 11). */
static ID3D12Resource* tp_texture(const rsx_dsp_texture* t, u8 raw, const u8* src, u32 levels)
{
    const u32 b = raw == 1 ? 1u : 4u; const DXGI_FORMAT fmt = raw == 1 ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    const int linear = (t->format & TEX_FMT_LINEAR) != 0; const u32 pitch = linear && t->pitch ? t->pitch : t->width * b;
    tex_level_t lv[14]; u32 w = t->width, h = t->height, n = 0;
    if (linear && pitch == w * b) {
        lv[0] = (tex_level_t){ w, h, src, pitch, h };
        g_tex_levels_in_guest = !rsx_film_held(); ID3D12Resource* const r = create_texture_mipped(fmt, lv, 1); g_tex_levels_in_guest = 0;
        return r;
    }
    u8* const px = (u8*)malloc((size_t)w * h * b * 2u + 64u); u8* to = px; if (!px) { g_ld_tex_hr = E_OUTOFMEMORY; return NULL; }      /* all levels: under twice the first, or its rows when it is one texel wide */
    for (; n < levels; n++) {
        if (linear) for (u32 y = 0; y < h; y++) memcpy(to + (size_t)y * w * b, src + (size_t)y * pitch, (size_t)w * b);
        else tp_unswizzle(to, src, w, h, b);
        lv[n] = (tex_level_t){ w, h, to, w * b, h }; to += (size_t)w * h * b; src += (size_t)w * h * b;       /* only the first level can have a pitch, and then it is the only one */
        if (w == 1 && h == 1) { n++; break; }
        w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1;
    }
    ID3D12Resource* const r = create_texture_mipped(fmt, lv, n);
    free(px); return r;
}

/* ---- 15 and 16 ---- */
/* The pages that are the texture's alone. */
static u32 tp_own_pages(u32 ea, u32 len, u32* from)
{
    const u32 a = (ea + 4095u) & ~4095u, z = (ea + len) & ~4095u;
    *from = z > a ? a : ea + len; return z > a ? z - a : 0u;
}
static u64 tp_fnv(u64 h, const u8* p, u32 n)
{
    for (; n >= 8u; n -= 8u, p += 8) { u64 v; memcpy(&v, p, 8); h = (h ^ v) * 1099511628211ull; }
    for (; n; n--, p++) h = (h ^ *p) * 1099511628211ull;
    return h;
}
/* Its bytes in the pages it shares (all of them when it has none of its own); never 0. */
static u64 tp_shared_bytes(u32 ea, u32 len, u32* bytes)
{
    u32 from; const u32 own = tp_own_pages(ea, len, &from); *bytes = len - own;
    return tp_fnv(tp_fnv(1469598103934665603ull, vm_base + ea, from - ea), vm_base + from + own, ea + len - from - own) | 1u;
}
static int tp_hash_wanted(const rsx_dsp_texture* t)
{
    static int tools = -1;
    if (tools < 0) tools = getenv("LD_TEX_CENSUS") || getenv("LD_TEX_DUMP") || getenv("LD_TEX_WATCH_CHECK") || getenv("LD_TEX_RACE") || getenv("LD_FBDBG");
    if (tools || !ld_opt(16)) return 1;
    const u32 f = t->format & TEX_FMT_BASE_MASK;
    if ((f != TEX_FMT_DXT1 && f != TEX_FMT_DXT23 && f != TEX_FMT_DXT45) || t->cubemap) return 0;
    if (rsx_sheets) for (int i = 0; i < SHEETS && rsx_sheets[i].hash; i++) if (rsx_sheets[i].w == t->width && rsx_sheets[i].h == t->height) return 1;
    return hd_possible(t) && !hd_by_thread();
}
/* LD_TEX_WATCH_CHECK=1: a texture nothing was written to is hashed all the same; 1 = it is another one, and that is said. */
static int tp_missed(texcache_t* e, const rsx_dsp_texture* t)
{
    static int check = -1; if (check < 0) check = getenv("LD_TEX_WATCH_CHECK") != NULL;
    int readable = 0; const u64 hash = check ? texture_content_hash(t, &readable) : 0;
    if (!readable || hash == e->content_hash) return 0;
    static u32 said;
    if (said++ < 40) {
        vm_watch_stats_t ws; vm_watch_stats(&ws);
        fprintf(stderr, "[tex-watch] MISSED a write: %u:0x%08X fmt=0x%02X %ux%u ea=0x%08X len=%u epoch=%llu frame %u (faults %llu notes %llu forgotten %llu)\n",
                t->location, t->offset, t->format & 0xFFu, t->width, t->height, e->watch_ea, e->watch_len, (unsigned long long)e->watch_epoch, g_ld_frames,
                (unsigned long long)ws.faults, (unsigned long long)ws.notes, (unsigned long long)ws.forgotten);
    }
    e->watch_epoch = 0; return 1;
}
/* A texture seen for the first time, or one that may have been written since it was made (`was` = its watch then), its watch set again
 * just now. TP_SAME = it is as it was. TP_NEW = it is made (again), and nobody needs to know from what. A texture written in one frame
 * after another may get the same bytes each time: that one is hashed, like all the others (TP_HASH). */
enum { TP_HASH, TP_SAME, TP_NEW };
static int tp_look(texcache_t* e, const rsx_dsp_texture* t, u64 was)
{
    const u64 had = e->shared; e->shared = 0;
    if (!e->watch_epoch) return TP_HASH;
    if (ld_opt(15)) {
        u32 from, bytes; const u32 own = tp_own_pages(e->watch_ea, e->watch_len, &from);
        LT_BEGIN(t0); e->shared = tp_shared_bytes(e->watch_ea, e->watch_len, &bytes); LT_END(LT_HASH, t0);
        const int same = had == e->shared && (!own || (was && vm_clean_since(from, own, was))) && !tp_missed(e, t);
        lt_hashed(bytes, same);
        if (same) {
            if (own >= 65536u && e->watch_strikes) e->watch_strikes--;      /* a neighbour that is written all the time is cheaper to bear than this one's hash */
            return TP_SAME;
        }
    }
    return e->watch_strikes <= 1u && !e->hd && !tp_hash_wanted(t) ? TP_NEW : TP_HASH;
}
/* Whatever it was made from: it is looked at anew and made again (a pack switched on or off, other button symbols). */
static void tp_forget(texcache_t* e) { e->content_hash = 0; e->watch_epoch = 0; e->shared = 0; e->job = 0; }

/* ---- 18 ---- */
static struct { SRWLOCK lock; CONDITION_VARIABLE wake; ID3D12Heap* ready; ID3D12Heap* empty[LD_TP_HEAPS]; u32 n_empty; int thread; } g_th;
static ID3D12Heap* tp_heap_make(void)
{
    D3D12_HEAP_DESC hd = {0}; ID3D12Heap* h = NULL;
    hd.SizeInBytes = LD_TP_HEAP_BYTES; hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Alignment = 65536u; hd.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
    return SUCCEEDED(g.dev->lpVtbl->CreateHeap(g.dev, &hd, &IID_ID3D12Heap, (void**)&h)) ? h : NULL;
}
static DWORD WINAPI tp_heap_work(LPVOID unused)
{
    (void)unused;
    for (;;) {
        AcquireSRWLockExclusive(&g_th.lock);
        while (g_th.ready && !g_th.n_empty) SleepConditionVariableSRW(&g_th.wake, &g_th.lock, INFINITE, 0);
        ID3D12Heap* const give = g_th.n_empty ? g_th.empty[--g_th.n_empty] : NULL;
        ReleaseSRWLockExclusive(&g_th.lock);
        if (give) { give->lpVtbl->Release(give); continue; }
        ID3D12Heap* made = tp_heap_make();
        AcquireSRWLockExclusive(&g_th.lock);
        if (!g_th.ready) { g_th.ready = made; made = NULL; }
        const int none = !g_th.ready;
        ReleaseSRWLockExclusive(&g_th.lock);
        if (made) made->lpVtbl->Release(made);
        if (none) Sleep(1000);                                                 /* the card is full: asked again when something may be free */
    }
}
/* One for new textures: the one that lies ready, else made here. */
static ID3D12Heap* tp_heap_take(void)
{
    if (!ld_opt(18)) return tp_heap_make();
    if (!g_th.thread) { HANDLE th = CreateThread(NULL, 0, tp_heap_work, NULL, 0, NULL); g_th.thread = th ? 1 : -1; if (th) CloseHandle(th); }
    AcquireSRWLockExclusive(&g_th.lock);
    ID3D12Heap* const h = g_th.ready; g_th.ready = NULL;
    ReleaseSRWLockExclusive(&g_th.lock);
    WakeConditionVariable(&g_th.wake);
    return h ? h : tp_heap_make();
}
/* One that nothing lies in any more: the next one to be taken, or given back to the card by the thread (0.4 to 71 ms). */
static void tp_heap_put(ID3D12Heap* h)
{
    if (g_th.thread > 0 && ld_opt(18)) {
        AcquireSRWLockExclusive(&g_th.lock);
        if (!g_th.ready) { g_th.ready = h; h = NULL; } else if (g_th.n_empty < LD_TP_HEAPS) { g_th.empty[g_th.n_empty++] = h; h = NULL; }
        ReleaseSRWLockExclusive(&g_th.lock);
        WakeConditionVariable(&g_th.wake);
    }
    if (h) h->lpVtbl->Release(h);
}
#endif

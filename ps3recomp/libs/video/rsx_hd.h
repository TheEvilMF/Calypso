// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Pictures that stand in for the game's textures: a pack's (LD_EVIL_HD) and those of mods (rsx_live_draw_add_textures). Part of
 * rsx_live_draw.c.
 *
 * Reading one, 1.4 MB for a texture of 512x512, and filling the buffer the card copies it from takes 2 to 15 ms. While a match runs a
 * thread of its own does that, and the game's own texture is shown until it is done (optimization 17). In the menus, while a level is
 * loaded and in a match's first frames it is done on the spot: nobody plays yet, but everybody would see the textures change. */
#ifndef RSX_HD_H
#define RSX_HD_H
static u64 texture_content_hash(const rsx_dsp_texture* t, int* readable);
static void write_texture_srv(u32 index, const texcache_t* entry);

typedef struct {
    ID3D12Resource* up;                           /* all levels, one after another (hd_level); NULL = no picture */
    ID3D12Resource* tex;                          /* the texture itself, when it is too large for the shared heaps and the thread made it */
    tex_level_t lv[14]; u32 n; DXGI_FORMAT fmt; u8 kind;
} hd_picture;
static UINT64 hd_level(const tex_level_t* lv, UINT64* end, u32* pitch)
{
    *pitch = (lv->row_bytes + 255u) & ~255u; const UINT64 at = (*end + 511u) & ~(UINT64)511u; *end = at + (UINT64)*pitch * lv->rows; return at;
}
static D3D12_RESOURCE_DESC hd_desc(const hd_picture* p)
{
    D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = p->lv[0].w; rd.Height = p->lv[0].h; rd.DepthOrArraySize = 1;
    rd.MipLevels = (u16)p->n; rd.Format = p->fmt; rd.SampleDesc.Count = 1; return rd;
}
/* Alpha 0 is 0 again. The pack's BC7 (mode 6, tools/evilhd) has one low bit for all four numbers of an end point: white with alpha 0 was written as 255 255 255 1.
 * That is the whole empty part of the star flash and of the light streaks (D37F7FD6, 9B93203E), whose quads are drawn times a brightness over 1. Found by reading the pack, not
 * by seeing it. An end point whose alpha is 0 but for that bit loses the bit (its colour is 1 of 255 less, where nothing of it is seen). In the players' packs too: nothing is made again. */
static void hd_clear(u8* b, size_t bytes)
{
    for (u8* const e = b + bytes / 16u * 16u; b < e; b += 16) {
        u64 v; memcpy(&v, b, 8); if ((v & 0x7Fu) != 0x40u) continue;
        if (!(v >> 49 & 127u)) { v &= ~(1ull << 63); memcpy(b, &v, 8); }
        if (!(v >> 56 & 127u)) b[8] &= 0xFEu; }
}
/* The file into an upload buffer of its own: with its mips a picture has up to 85 MB, more than the shared ring holds. */
static int hd_read(const char* path, hd_picture* p)
{
    memset(p, 0, sizeof *p);
    char name[MAX_PATH * 2]; snprintf(name, sizeof name, "%s", path); const int sky = sky_hd_cut(name);      /* rsx_sky_hd.h */
    FILE* f = fopen(name, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    u8* buf = len > 128 ? (u8*)malloc((size_t)len) : NULL;
    const int ok = buf && fread(buf, 1, (size_t)len, f) == (size_t)len; fclose(f);
    if (!ok || memcmp(buf, "DDS ", 4)) { free(buf); return 0; }
    if (sky >= 0 && !(buf = sky_hd_make(sky, buf, &len))) return 0;
    u32 hh, ww, mips; memcpy(&hh, buf + 12, 4); memcpy(&ww, buf + 16, 4); memcpy(&mips, buf + 28, 4);
    /* a mod's file can say anything: a picture 16388 wide was made here, but the copy into it spoilt the whole list of the frame (tests/mods/dds_bench.c) */
    if (!ww || !hh || ww > 16384u || hh > 16384u) { free(buf); return 0; }
    if (!mips) mips = 1; if (mips > 14) mips = 14; while (mips > 1 && !((ww | hh) >> (mips - 1u))) mips--;
    /* RGBA8 (Finish.WriteDds) or BC7 behind a DX10 header (tools\evilhd\bc7pack: a quarter of the size) */
    u32 dx10fmt = 0; if (len >= 148 && !memcmp(buf + 84, "DX10", 4)) memcpy(&dx10fmt, buf + 128, 4);
    int blocks = dx10fmt == 98u, bb = 16;      /* what a mod may bring besides (as image programs write them): DXT1, DXT5, BGRA */
    u32 cc, bits, red; memcpy(&cc, buf + 84, 4); memcpy(&bits, buf + 88, 4); memcpy(&red, buf + 92, 4);
    p->fmt = blocks ? DXGI_FORMAT_BC7_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM; p->kind = blocks ? 2u : 1u;
    if (dx10fmt == 83u) { p->fmt = DXGI_FORMAT_BC5_UNORM; blocks = 1; p->kind = 5u; }      /* a normal map of the pack */
    else if (dx10fmt == 71u || !memcmp(buf + 84, "DXT1", 4)) { p->fmt = DXGI_FORMAT_BC1_UNORM; blocks = 1; bb = 8; p->kind = 3u; }
    else if (dx10fmt == 77u || !memcmp(buf + 84, "DXT5", 4)) { p->fmt = DXGI_FORMAT_BC3_UNORM; blocks = 1; p->kind = 4u; }
    else if ((dx10fmt && !blocks && dx10fmt != 28u) || (!dx10fmt && (cc || bits != 32u))) {
        static u32 said; if (said++ < 20) fprintf(stderr, "[evil-hd] %s: not a kind of DDS this can read (BC7, DXT1, DXT5 or 32-bit)\n", path);
        free(buf); return 0; }
    else if (!blocks && !dx10fmt && red == 0x00FF0000u) for (size_t q = 128; q + 3 < (size_t)len; q += 4) { const u8 b0 = buf[q]; buf[q] = buf[q + 2]; buf[q + 2] = b0; }
    if (blocks && ((ww | hh) & 3u)) { free(buf); return 0; }
    size_t off = dx10fmt ? 148u : 128u; UINT64 end = 0; u32 pitch;
    if (dx10fmt == 98u) hd_clear(buf + 148, (size_t)len - 148u);
    for (u32 m = 0; m < mips; m++) {
        const u32 w = ww >> m ? ww >> m : 1u, h = hh >> m ? hh >> m : 1u;
        const tex_level_t l = { w, h, buf + off, blocks ? (w + 3u) / 4u * (u32)bb : w * 4u, blocks ? (h + 3u) / 4u : h };
        if (off + (size_t)l.row_bytes * l.rows > (size_t)len) break;
        p->lv[p->n++] = l; off += (size_t)l.row_bytes * l.rows; hd_level(&l, &end, &pitch);
    }
    u8* px = NULL; const D3D12_RANGE none = {0, 0};
    if (p->n && (p->up = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, end)) != NULL && SUCCEEDED(p->up->lpVtbl->Map(p->up, 0, &none, (void**)&px))) {
        end = 0;
        for (u32 m = 0; m < p->n; m++) { const tex_level_t* l = &p->lv[m]; const UINT64 at = hd_level(l, &end, &pitch);
            for (u32 y = 0; y < l->rows; y++) memcpy(px + at + (size_t)y * pitch, l->data + (size_t)y * l->row_bytes, l->row_bytes); }
        p->up->lpVtbl->Unmap(p->up, 0, NULL);
    } else if (p->up) { p->up->lpVtbl->Release(p->up); p->up = NULL; }
    free(buf);
    if (p->up) { static volatile LONG made; const LONG n = InterlockedIncrement(&made);
        if (n <= 4 || (n & (n - 1)) == 0) fprintf(stderr, "[evil-hd] %ld HD textures made so far (last %ux%u, %s)\n", n, ww, hh, path); }
    return p->up != NULL;
}
/* The texture; the buffer is given back once the card has copied from it. */
static ID3D12Resource* hd_texture(hd_picture* p)
{
    const D3D12_RESOURCE_DESC rd = hd_desc(p); ID3D12Resource* r = p->tex;
    if (r || SUCCEEDED(ld_tp_create(&rd, D3D12_RESOURCE_STATE_COPY_DEST, &r))) {
        const u32 blocks = p->fmt == DXGI_FORMAT_R8G8B8A8_UNORM ? 0u : 3u; UINT64 end = 0; u32 pitch;
        for (u32 m = 0; m < p->n; m++) {
            D3D12_TEXTURE_COPY_LOCATION src = {0}, dst = {0};
            src.pResource = p->up; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; src.PlacedFootprint.Offset = hd_level(&p->lv[m], &end, &pitch);
            /* a block-compressed footprint is whole blocks: its size in texels rounded up to 4 */
            src.PlacedFootprint.Footprint.Format = p->fmt; src.PlacedFootprint.Footprint.Width = (p->lv[m].w + blocks) & ~blocks;
            src.PlacedFootprint.Footprint.Height = (p->lv[m].h + blocks) & ~blocks; src.PlacedFootprint.Footprint.Depth = 1; src.PlacedFootprint.Footprint.RowPitch = pitch;
            dst.pResource = r; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = m;
            g.list->lpVtbl->CopyTextureRegion(g.list, &dst, 0, 0, 0, &src, NULL);
        }
        D3D12_RESOURCE_BARRIER b = {0};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = r;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    } else r = NULL;
    retire_texture(p->up); p->up = p->tex = NULL;
    return r;
}
static int hd_possible(const rsx_dsp_texture* t)       /* only what lies in blocks has a stand-in, and only flat */
{
    const u32 f = t->format & TEX_FMT_BASE_MASK;
    ld_evil_hd_init();
    return (g_add_n || (g_ehd_nkeys && g_evil_hd_on)) && !t->cubemap && (f == TEX_FMT_DXT1 || f == TEX_FMT_DXT23 || f == TEX_FMT_DXT45) && !ld_texture_is_volume(t);
}
/* LD_EVIL_HD_LOG=1: each texture looked up, hit or miss, with its place (which textures a mesh uses -> pack files) */
static int hd_file(u64 hash, const rsx_dsp_texture* t, char* path, size_t cap)
{
    static int lg = -1; static volatile LONG said; if (lg < 0) lg = getenv("LD_EVIL_HD_LOG") ? 1 : 0;
    const int from = ld_hd_file(hash, t, path, cap);
    if (lg && InterlockedIncrement(&said) <= 4000) fprintf(stderr, "[evil-hd] %s %u:%07X %ux%u %016llX_%ux%u\n", !from ? "miss" : "hit ",
                                                           t->location, t->offset, t->width, t->height, (unsigned long long)hash, t->width, t->height);
    return from;
}
/* Beforehand: the pictures for the textures of a model that has just been read into memory and is not to be seen yet (a car's in the menus). A thread of its own looks each texture up and reads its file, and the
 * picture in which the car appears only orders the copies: it took 10 to 80 ms for a dozen files. What is not there yet is read on the spot, as ever; what is just in work is waited for. */
enum { AHEAD = 192, AH_FREE = 0, AH_ASKED, AH_WORK, AH_DONE };
static struct { SRWLOCK lock; CONDITION_VARIABLE wake, done; int thread; struct { char path[MAX_PATH * 2]; int state, drop; u32 who, number; rsx_dsp_texture t; hd_picture pic; } e[AHEAD]; u32 number; } g_ah;
static void hd_large(hd_picture* p)               /* too large for the shared heaps: the texture itself is made here, too */
{
    const D3D12_RESOURCE_DESC rd = hd_desc(p); D3D12_RESOURCE_ALLOCATION_INFO ai = {0}; const D3D12_HEAP_PROPERTIES hp = { D3D12_HEAP_TYPE_DEFAULT };
    g.dev->lpVtbl->GetResourceAllocationInfo(g.dev, &ai, 0, 1, &rd);
    if (ai.SizeInBytes > LD_TP_HEAP_BYTES / 4u && FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&p->tex))) p->tex = NULL;
}
static void ahead_free(u32 k) { hd_picture* p = &g_ah.e[k].pic; if (p->up) p->up->lpVtbl->Release(p->up); if (p->tex) p->tex->lpVtbl->Release(p->tex); memset(p, 0, sizeof *p); g_ah.e[k].state = AH_FREE; g_ah.e[k].path[0] = 0; }
static int ahead_named(const char* path, u32 but)      /* the entry with this file, not a dropped one; AHEAD: none */
{
    for (u32 k = 0; k < AHEAD; k++) if (k != but && (g_ah.e[k].state == AH_WORK || g_ah.e[k].state == AH_DONE) && !g_ah.e[k].drop && !_stricmp(g_ah.e[k].path, path)) return (int)k;
    return AHEAD;
}
static DWORD WINAPI ahead_work(LPVOID unused)
{
    (void)unused; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    AcquireSRWLockExclusive(&g_ah.lock);
    for (;;) {
        u32 k = AHEAD; for (u32 i = 0; i < AHEAD; i++) if (g_ah.e[i].state == AH_ASKED && (k == AHEAD || g_ah.e[i].number < g_ah.e[k].number)) k = i;
        if (k == AHEAD) { SleepConditionVariableSRW(&g_ah.wake, &g_ah.lock, INFINITE, 0); continue; }
        g_ah.e[k].state = AH_WORK; const rsx_dsp_texture t = g_ah.e[k].t; ReleaseSRWLockExclusive(&g_ah.lock);
        char path[MAX_PATH * 2]; int readable = 1; const u64 hash = texture_content_hash(&t, &readable); const int file = readable && hd_file(hash, &t, path, sizeof path);
        AcquireSRWLockExclusive(&g_ah.lock);
        if (file && !g_ah.e[k].drop && ahead_named(path, k) == AHEAD) {
            memcpy(g_ah.e[k].path, path, sizeof path); ReleaseSRWLockExclusive(&g_ah.lock);
            hd_picture p; if (hd_read(path, &p)) hd_large(&p);
            AcquireSRWLockExclusive(&g_ah.lock); g_ah.e[k].pic = p; g_ah.e[k].state = AH_DONE; if (g_ah.e[k].drop) ahead_free(k); }
        else ahead_free(k);
        WakeAllConditionVariable(&g_ah.done);
    }
}
static int ahead_take(const char* path, hd_picture* p)      /* 1: it was there, p is it (p->up NULL: the file is no picture) */
{
    if (!g_ah.thread) return 0;
    AcquireSRWLockExclusive(&g_ah.lock); const u32 k = (u32)ahead_named(path, AHEAD); int is = 0;
    if (k < AHEAD) { while (g_ah.e[k].state == AH_WORK) SleepConditionVariableSRW(&g_ah.done, &g_ah.lock, INFINITE, 0);
        if (g_ah.e[k].state == AH_DONE && !_stricmp(g_ah.e[k].path, path)) { *p = g_ah.e[k].pic; memset(&g_ah.e[k].pic, 0, sizeof *p); ahead_free(k); is = 1; } }
    ReleaseSRWLockExclusive(&g_ah.lock); return is;
}
/* who: whoever asks, by number. n textures in the card's memory are wanted soon; n = 0: what has not been fetched of his is thrown away. From any thread, returns at once. */
void rsx_live_draw_textures_ahead(u32 who, const rsx_ahead_texture* t, int n)
{
    if (!g.dev) return;
    AcquireSRWLockExclusive(&g_ah.lock);
    if (n <= 0) { for (u32 k = 0; k < AHEAD; k++) if (g_ah.e[k].state != AH_FREE && g_ah.e[k].who == who) { if (g_ah.e[k].state == AH_WORK) g_ah.e[k].drop = 1; else ahead_free(k); } }
    else if (g_add_n || (g_ehd_nkeys && g_evil_hd_on)) {
        if (!g_ah.thread) { HANDLE th = CreateThread(NULL, 0, ahead_work, NULL, 0, NULL); g_ah.thread = th ? 1 : -1; if (th) CloseHandle(th); }
        for (u32 k = 0, i = 0; k < AHEAD && (int)i < n && g_ah.thread > 0; k++) if (g_ah.e[k].state == AH_FREE) {
            rsx_dsp_texture* const o = &g_ah.e[k].t; memset(o, 0, sizeof *o); o->enabled = 1; o->offset = t[i].offset; o->format = t[i].format; o->dimension = 2; o->mipmaps = t[i].mipmaps; o->width = t[i].width; o->height = t[i].height; o->depth = 1; i++;
            g_ah.e[k].who = who; g_ah.e[k].drop = 0; g_ah.e[k].path[0] = 0; g_ah.e[k].number = ++g_ah.number; g_ah.e[k].state = AH_ASKED; }
        WakeConditionVariable(&g_ah.wake); }
    ReleaseSRWLockExclusive(&g_ah.lock);
}
int rsx_live_draw_ahead_busy(u32 who)             /* something of his is still being read */
{
    int is = 0; AcquireSRWLockShared(&g_ah.lock); for (u32 k = 0; k < AHEAD; k++) is |= g_ah.e[k].who == who && !g_ah.e[k].drop && (g_ah.e[k].state == AH_ASKED || g_ah.e[k].state == AH_WORK); ReleaseSRWLockShared(&g_ah.lock); return is;
}
/* On the spot. */
static ID3D12Resource* ld_evil_hd_texture(u64 hash, const rsx_dsp_texture* t, u8* kind)
{
    char path[MAX_PATH * 2]; const int sheet = sheet_index(hash);
    if (sheet >= 0) { LT_BEGIN(t0);
        const int from = ld_hd_file(hash, t, path, sizeof path);
        ID3D12Resource* r = ld_sheet_texture(sheet, t, path, from);
        LT_END(LT_SHEET, t0);
        if (r) { *kind = 1u; return r; } }
    if (!hd_possible(t) || !hd_file(hash, t, path, sizeof path)) return NULL;
    LT_BEGIN(t0); hd_picture p; const int ok = ahead_take(path, &p) ? p.up != NULL : hd_read(path, &p); LT_END(LT_FILE, t0);
    *kind = p.kind; return ok ? hd_texture(&p) : NULL;
}

/* ---- by the thread ---- */
enum { HD_JOBS = 64, HD_FREE = 0, HD_ASKED, HD_WORK, HD_DONE };
#define HD_LATER 0xFFFFFFFFu                      /* an entry's `job` when all places were taken: it asks again */
static struct {
    SRWLOCK lock; CONDITION_VARIABLE wake; int thread; u32 given, begun;      /* numbers of the jobs: the last one asked for, the last one taken up */
    struct { u32 number, frame; volatile LONG state; u64 hash; rsx_dsp_texture t; hd_picture pic; } j[HD_JOBS];
} g_hdj;
static u32 g_ld_played_since;                     /* the frame in which this match began to be played */
static u32 g_ld_played_frame;
static int hd_by_thread(void) { return ld_opt(17) && ld_opt(22) && g_hdj.thread >= 0 && g_ld_played_frame && g_ld_frames - g_ld_played_frame < 30u && g_ld_frames - g_ld_played_since > 120u; }
static DWORD WINAPI hd_work(LPVOID unused)
{
    (void)unused; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);      /* the game's threads first */
    for (;;) {
        AcquireSRWLockExclusive(&g_hdj.lock);
        while (g_hdj.begun == g_hdj.given) SleepConditionVariableSRW(&g_hdj.wake, &g_hdj.lock, INFINITE, 0);
        const u32 k = ++g_hdj.begun % HD_JOBS;
        const int go = InterlockedCompareExchange(&g_hdj.j[k].state, HD_WORK, HD_ASKED) == HD_ASKED;
        ReleaseSRWLockExclusive(&g_hdj.lock);
        if (!go) continue;
        const rsx_dsp_texture* t = &g_hdj.j[k].t; hd_picture* p = &g_hdj.j[k].pic; char path[MAX_PATH * 2]; int readable = 1;
        if (!g_hdj.j[k].hash) g_hdj.j[k].hash = texture_content_hash(t, &readable);
        memset(p, 0, sizeof *p);
        if (readable && hd_file(g_hdj.j[k].hash, t, path, sizeof path) && hd_read(path, p)) hd_large(p);
        InterlockedExchange(&g_hdj.j[k].state, HD_DONE);
    }
}
static void hd_drop(u32 k)                        /* a picture nobody came for; whoever comes later asks again */
{
    hd_picture* p = &g_hdj.j[k].pic;
    if (p->up) p->up->lpVtbl->Release(p->up);
    if (p->tex) p->tex->lpVtbl->Release(p->tex);
    p->up = p->tex = NULL; g_hdj.j[k].number = 0; InterlockedExchange(&g_hdj.j[k].state, HD_FREE);
}
static void hd_age_out(void)                      /* one place a frame */
{
    const u32 k = g_ld_frames % HD_JOBS; if (g_hdj.j[k].state == HD_DONE && g_ld_frames - g_hdj.j[k].frame > 1200u) hd_drop(k);
}
/* Asks for the picture of a texture; hash 0 = the thread hashes it. The job's number for the entry. */
static u32 hd_ask(const rsx_dsp_texture* t, u64 hash)
{
    if (!g_hdj.thread) { HANDLE th = CreateThread(NULL, 0, hd_work, NULL, 0, NULL); g_hdj.thread = th ? 1 : -1; if (th) CloseHandle(th); }
    const u32 number = g_hdj.given + 1u, k = number % HD_JOBS;
    if (g_hdj.j[k].state == HD_DONE) hd_drop(k);
    if (g_hdj.j[k].state != HD_FREE || g_hdj.thread < 0) return HD_LATER;
    g_hdj.j[k].number = number; g_hdj.j[k].frame = g_ld_frames; g_hdj.j[k].hash = hash; g_hdj.j[k].t = *t;
    AcquireSRWLockExclusive(&g_hdj.lock); g_hdj.j[k].state = HD_ASKED; g_hdj.given = number; ReleaseSRWLockExclusive(&g_hdj.lock);
    WakeConditionVariable(&g_hdj.wake);
    return number;
}
/* The picture of texture `index`, if it is there now; the texture is as it was when it was asked for (its watch has just been looked at). */
static void hd_take(u32 index, const rsx_dsp_texture* t)
{
    texcache_t* e = &g.textures[index]; const u32 k = e->job % HD_JOBS;
    if (e->job == HD_LATER || g_hdj.j[k].number != e->job || g_hdj.j[k].state == HD_FREE) { e->job = hd_ask(t, e->content_hash); return; }      /* no place was free, or it was called off */
    if (g_hdj.j[k].state != HD_DONE) return;
    e->job = 0; e->content_hash = g_hdj.j[k].hash;
    if (g_hdj.j[k].pic.up) {
        LT_BEGIN(t0); const u8 kind = g_hdj.j[k].pic.kind; ID3D12Resource* const r = hd_texture(&g_hdj.j[k].pic);
        if (r) { retire_texture(e->tex); e->tex = r; e->made = g.fence_value + 1u; e->hd = kind; e->raw = 0; write_texture_srv(index, e); }
        LT_END(LT_FILE, t0);
    }
    InterlockedExchange(&g_hdj.j[k].state, HD_FREE);
}
/* Before the list of a pack's pictures changes: nothing asked for any more, and nothing in work. */
static void hd_stop(void)
{
    for (u32 k = 0; k < HD_JOBS; k++) {
        InterlockedCompareExchange(&g_hdj.j[k].state, HD_FREE, HD_ASKED);
        while (g_hdj.j[k].state == HD_WORK) Sleep(1);
        if (g_hdj.j[k].state == HD_DONE) hd_drop(k);
    }
}
#endif

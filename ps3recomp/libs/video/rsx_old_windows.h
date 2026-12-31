// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - what an older Direct3D 12 does not take, for tests only: nothing of this runs without LD_ROOT_CHECK=1 LD_OLD_WINDOWS_TEST=1.
 *
 * Direct3D 12 lets more pass with every Windows and every driver. Each piece is an ability the driver says it has (D3D12_OPTIONS12 to 21, some in OPTIONS to
 * OPTIONS8), and where it is missing the call is refused: the thing is not made, or the whole list cannot be closed (E_INVALIDARG), and with it the frame. This PC has
 * all of them, so nothing of it is ever seen here. 1.1.8 went out with one such call: a picture in a buffer that did not begin at a multiple of 512.
 *
 * Here every call goes by the rules from before those abilities. REFUSED: an older one says no, and so does the test, in the same place (what makes a thing gives
 * E_INVALIDARG, a list gives it at its Close). NOTED: allowed or not looked at, but left to the driver; worth to be known. CheckFeatureSupport knows nothing from
 * OPTIONS12 on, as there, so that the upscalers of others take their old ways too.
 *
 *   [old-windows]      each kind of call that would be refused, the first times with everything about it; every 3,000 frames and at the end how many were looked at
 *   LD_REFUSE_TEST=five    refuses every list with a pass whose name begins so (ld_pass_name: storm, skull, quake, riders, mark, pizza, five): what the program makes of it
 *   LD_NO_MEMORY_TEST=<n>[,<k>]   every n-th (the k-th of them) picture or buffer of the card's memory is not to be had (E_OUTOFMEMORY)
 *                          both: @<file> = the same words out of this file, looked at twice a second; "again" for the first one brings effects back that were taken out
 *
 * Part of rsx_live_draw.c, between the books and the hooks of rsx_root_check.h.
 */
#ifndef RSX_OLD_WINDOWS_H
#define RSX_OLD_WINDOWS_H

enum { OW_COPY, OW_COPY_FORM, OW_COPY_ROOM, OW_COPY_KINDS, OW_COPY_DEPTH, OW_COPY_BLOCKS, OW_VERTEX, OW_INDEX, OW_PORT, OW_RECT, OW_BLOCKS, OW_CAST, OW_SIZES, OW_BEYOND, OW_FORMATS, OW_TOPO, OW_BLEND, OW_SAMPLER, OW_HEAP, OW_FLAGS, OW_SHADER,
       OW_MODEL, OW_ROOT, OW_VIEW, OW_TURN, OW_MANY, OW_QUERY, OW_BOUNDS, OW_ALL };
static const char* const g_ow_word[OW_ALL] = { "pictures in buffers (a multiple of 512, rows of 256)", "formats of a copy", "a copy inside both", "copies between flat and deep pictures", "a part of a depth buffer copied", "blocks of 4 in a copy", "vertex parts on their size",
    "indices on their size", "viewports", "scissors", "block pictures in fours", "views of another format", "pictures of different sizes drawn into together", "drawing beyond the smaller of them", "formats of pipeline and pictures", "kinds of primitives", "blend factors", "samplers", "sizes of heaps",
    "flags of memory", "abilities of shaders", "shader models", "root signatures", "views", "states of resources", "sizes of a dispatch", "places of queries", "depth bounds" };
static struct {
    int on, bad; SRWLOCK lock; volatile LONG64 looked[OW_ALL], refused[OW_ALL], noted[OW_ALL]; u64 copies, wrong, lists;
    struct { u32 key, n; } said[256]; u32 n_said; char refuse[24]; u32 mem_n, mem_k; volatile LONG mem_at, mem_no; int mem_on;
    struct { u64 at; u32 w, h, fmt; } view[4096]; u32 n_view;      /* what a place in a heap of pictures to draw into, or of depth buffers, stands for */
    u32 low_w, low_h, top_w, top_h, fmt[8], zfmt; D3D12_VIEWPORT vp; D3D12_RECT sc; u32 shader_seen[64], n_shader;
    struct { ID3D12PipelineState* p; u8 rt[8], z; } form[8192];
} g_ow;
static int ow_on(void)
{
    if (!g_ow.on) {
        const char* const e = getenv("LD_OLD_WINDOWS_TEST"), *const r = getenv("LD_REFUSE_TEST"), *const m = getenv("LD_NO_MEMORY_TEST"); g_ow.on = e && atoi(e) > 0 ? 1 : -1; InitializeSRWLock(&g_ow.lock);
        if (r && *r != '@') snprintf(g_ow.refuse, sizeof g_ow.refuse, "%s", r); if (m && *m != '@' && sscanf(m, "%u,%u", &g_ow.mem_n, &g_ow.mem_k) >= 1 && g_ow.mem_n) g_ow.mem_on = 1;
        if (g_ow.on > 0) fprintf(stderr, "[old-windows] every call is judged as an older Direct3D does\n"); if (*g_ow.refuse) fprintf(stderr, "[old-windows] TEST: every list with a pass '%s...' is refused\n", g_ow.refuse); if (g_ow.mem_on) fprintf(stderr, "[old-windows] TEST: no memory for one of %u\n", g_ow.mem_n);
    }
    return g_ow.on > 0;
}
/* One call that does not go by the old rules. refuse: an older Direct3D says no. what: which kind of it, for the lines (each kind and place of the program is said four times). list: it is a call of the list, whose Close fails then */
static int ow_no(int kind, int refuse, int list, u32 what, const char* text, ...)
{
    InterlockedIncrement64(refuse ? &g_ow.refused[kind] : &g_ow.noted[kind]); if (refuse && list) g_ow.bad = 1;
    const char* const pass = list && g_rc.pso ? ld_pass_name(g_rc.pso) : NULL; const u32 made = list ? g_rc.now ? g_rc.now->made : 0u : rc_place(3), key = ((u32)kind * 0x1F123BB5u ^ made * 0x9E3779B1u ^ what * 0x85EBCA77u) | 1u;
    AcquireSRWLockExclusive(&g_ow.lock); u32 i = 0; while (i < g_ow.n_said && g_ow.said[i].key != key) i++; if (i == g_ow.n_said && i < 256u) { g_ow.said[i].key = key; g_ow.said[i].n = 0; g_ow.n_said++; } const u32 n = i < 256u ? g_ow.said[i].n++ : 9u; ReleaseSRWLockExclusive(&g_ow.lock);
    if (n < 4u) { char s[400]; va_list a; va_start(a, text); vsnprintf(s, sizeof s, text, a); va_end(a); fprintf(stderr, "[old-windows] %s (%s): %s; frame %u, %s, made or called at +0x%X\n", refuse ? "REFUSED" : "NOTED", g_ow_word[kind], s, g_ld_frames, pass ? pass : list ? "no pass of ours" : "not a list", made); }
    return refuse;
}
#define OW_LOOK(kind) InterlockedIncrement64(&g_ow.looked[kind])

/* ---- formats ---- */
static u32 ow_family(u32 f)      /* the format without a type that it belongs to */
{
    static const u8 from[] = { 1, 5, 9, 15, 19, 23, 26, 27, 33, 39, 44, 48, 53, 60, 66, 67, 68, 69, 70, 73, 76, 79, 82, 85, 86 }; if (f == 87 || f == 91) return 90; if (f == 88 || f == 93) return 92; if (f >= 94 && f <= 96) return 94; if (f >= 97 && f <= 99) return 97; if (f >= 87) return f;
    u32 r = f; for (u32 i = 0; i < sizeof from; i++) if (f >= from[i]) r = from[i]; return f ? r : 0;
}
static int ow_typeless(u32 f) { static const u8 t[] = { 1, 5, 9, 15, 19, 23, 27, 33, 39, 44, 48, 53, 60, 70, 73, 76, 79, 82, 90, 92, 94, 97 }; for (u32 i = 0; i < sizeof t; i++) if (t[i] == f) return 1; return 0; }
static int ow_blocks(u32 f) { return (f >= 70 && f <= 84) || (f >= 94 && f <= 99); }
static int ow_depth(u32 f) { return f == 20 || f == 40 || f == 45 || f == 55; }
static u32 ow_bytes(u32 f)      /* of one pixel, or one block of 4 x 4 */
{
    switch (ow_family(f)) { case 1: return 16; case 5: return 12; case 9: case 15: case 19: return 8; case 23: case 26: case 27: case 33: case 39: case 44: case 67: case 90: case 92: return 4; case 48: case 53: case 85: case 86: return 2; case 60: return 1; case 70: case 79: return 8; case 73: case 76: case 82: case 94: case 97: return 16; default: return 0; }
}
/* the size of one level of a picture: 0 when there is no such one */
static int ow_level(const D3D12_RESOURCE_DESC* d, u32 sub, u32 s[3])
{
    const u32 mips = d->MipLevels ? d->MipLevels : 1u, l = sub % mips, layers = d->Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? 1u : d->DepthOrArraySize, planes = ow_family((u32)d->Format) == 19 || ow_family((u32)d->Format) == 44 ? 2u : 1u;
    if (sub >= mips * layers * planes) return 0; s[0] = (u32)(d->Width >> l); s[1] = d->Height >> l; s[2] = d->Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? (u32)d->DepthOrArraySize >> l : 1u; for (int i = 0; i < 3; i++) if (!s[i]) s[i] = 1; return 1;
}

/* ---- the device ---- */
static int ow_no_memory(const D3D12_HEAP_PROPERTIES* hp)      /* LD_NO_MEMORY_TEST */
{
    if (!g_ow.mem_on || (hp && hp->Type != D3D12_HEAP_TYPE_DEFAULT)) return 0; if ((u32)InterlockedIncrement(&g_ow.mem_at) % g_ow.mem_n != g_ow.mem_k % g_ow.mem_n) return 0;
    if (InterlockedIncrement(&g_ow.mem_no) <= 60) fprintf(stderr, "[old-windows] TEST: no memory, frame %u, asked at +0x%X\n", g_ld_frames, rc_place(3)); return 1;
}
static int ow_resource(const D3D12_RESOURCE_DESC* d, u32 heap_flags, int placed)      /* 1: refused */
{
    if (!ow_on() || !d) return 0; int no = 0; OW_LOOK(OW_BLOCKS); OW_LOOK(OW_FLAGS);
    if (d->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER && ow_blocks((u32)d->Format) && ((d->Width | d->Height) & 3u)) no |= ow_no(OW_BLOCKS, 1, 0, (u32)d->Format, "a block picture of %llux%u, format %u (UnalignedBlockTexturesSupported)", (unsigned long long)d->Width, d->Height, (unsigned)d->Format);
    if (!placed && (heap_flags & ~(u32)(D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER | D3D12_HEAP_FLAG_ALLOW_DISPLAY))) no |= ow_no(OW_FLAGS, 1, 0, heap_flags, "a resource with the memory flags 0x%X", heap_flags);
    if ((u32)d->Flags & ~0x7Fu) no |= ow_no(OW_FLAGS, 1, 0, (u32)d->Flags, "a resource with the flags 0x%X", (u32)d->Flags);
    if (d->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER && (d->Width > 16384u || d->Height > 16384u || (d->Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D && (d->Width > 2048u || d->Height > 2048u || d->DepthOrArraySize > 2048u)))) no |= ow_no(OW_FLAGS, 1, 0, 1, "a picture of %llux%ux%u", (unsigned long long)d->Width, d->Height, d->DepthOrArraySize);
    if (d->Format == 191 || d->Format == 190 || d->Format == 189) no |= ow_no(OW_FLAGS, 1, 0, 2, "format %u", (unsigned)d->Format);
    return no;
}
static HRESULT STDMETHODCALLTYPE ow_CreateCommittedResource(ID3D12Device* t, const D3D12_HEAP_PROPERTIES* hp, D3D12_HEAP_FLAGS hf, const D3D12_RESOURCE_DESC* d, D3D12_RESOURCE_STATES s, const D3D12_CLEAR_VALUE* c, REFIID riid, void** out)
{ if (ow_no_memory(hp)) { if (out) *out = NULL; return E_OUTOFMEMORY; } if (ow_resource(d, (u32)hf, 0)) { if (out) *out = NULL; return E_INVALIDARG; } return g_rc.dev->CreateCommittedResource(t, hp, hf, d, s, c, riid, out); }
static HRESULT STDMETHODCALLTYPE ow_CreatePlacedResource(ID3D12Device* t, ID3D12Heap* h, UINT64 at, const D3D12_RESOURCE_DESC* d, D3D12_RESOURCE_STATES s, const D3D12_CLEAR_VALUE* c, REFIID riid, void** out)
{
    if (ow_no_memory(NULL)) { if (out) *out = NULL; return E_OUTOFMEMORY; } int no = ow_resource(d, 0, 1);
    if (ow_on() && h && d) { D3D12_HEAP_DESC q; h->lpVtbl->GetDesc(h, &q); const u32 deny = (u32)q.Flags & 0xC4u; const int buf = d->Dimension == D3D12_RESOURCE_DIMENSION_BUFFER, rt = ((u32)d->Flags & 3u) != 0;      /* what the first tier of heaps keeps apart: buffers 4, pictures that are drawn into 0x40, others 0x80 */
        if (deny & (buf ? 4u : rt ? 0x40u : 0x80u)) no |= ow_no(OW_HEAP, 1, 0, 3, "a resource (flags 0x%X) in a heap that takes none of its kind (0x%X)", (u32)d->Flags, (u32)q.Flags); }
    if (no) { if (out) *out = NULL; return E_INVALIDARG; } return g_rc.dev->CreatePlacedResource(t, h, at, d, s, c, riid, out);
}
static HRESULT STDMETHODCALLTYPE ow_CreateHeap(ID3D12Device* t, const D3D12_HEAP_DESC* d, REFIID riid, void** out)
{
    if (ow_no_memory(d ? &d->Properties : NULL)) { if (out) *out = NULL; return E_OUTOFMEMORY; }
    if (ow_on() && d) { OW_LOOK(OW_HEAP); const u32 f = (u32)d->Flags, deny = f & 0xC4u; if (f & ~0xEFu) { ow_no(OW_FLAGS, 1, 0, f, "a heap with the flags 0x%X", f); if (out) *out = NULL; return E_INVALIDARG; }
        if (deny != 0xC0u && deny != 0x44u && deny != 0x84u) ow_no(OW_HEAP, 0, 0, 4, "a heap for more than one kind of resource (0x%X): not on cards of the first heap tier", f); }
    return g_rc.dev->CreateHeap(t, d, riid, out);
}
static HRESULT STDMETHODCALLTYPE ow_CreateDescriptorHeap(ID3D12Device* t, const D3D12_DESCRIPTOR_HEAP_DESC* d, REFIID riid, void** out)
{
    if (ow_on() && d) { OW_LOOK(OW_HEAP); if ((d->Flags & D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE) && d->NumDescriptors > (d->Type == D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER ? 2048u : 1000000u)) { ow_no(OW_HEAP, 1, 0, 5, "a heap of %u descriptors, kind %u", d->NumDescriptors, (unsigned)d->Type); if (out) *out = NULL; return E_INVALIDARG; } }
    return g_rc.dev->CreateDescriptorHeap(t, d, riid, out);
}
static HRESULT STDMETHODCALLTYPE ow_CheckFeatureSupport(ID3D12Device* t, D3D12_FEATURE f, void* p, UINT n) { return ow_on() && (u32)f >= 41u ? E_INVALIDARG : g_rc.dev->CheckFeatureSupport(t, f, p, n); }      /* 41: D3D12_FEATURE_D3D12_OPTIONS12 */
static void ow_view_put(D3D12_CPU_DESCRIPTOR_HANDLE h, u32 w, u32 hh, u32 f)
{
    AcquireSRWLockExclusive(&g_ow.lock); u32 k = (u32)((u64)h.ptr * 0x9E3779B97F4A7C15ull >> 52); for (u32 i = 0; i < 4096u; i++, k = (k + 1u) & 4095u) if (g_ow.view[k].at == h.ptr || !g_ow.view[k].at) { g_ow.view[k].at = h.ptr; g_ow.view[k].w = w; g_ow.view[k].h = hh; g_ow.view[k].fmt = f; break; } ReleaseSRWLockExclusive(&g_ow.lock);
}
static int ow_view_get(D3D12_CPU_DESCRIPTOR_HANDLE h, u32* w, u32* hh, u32* f)
{
    int got = 0; AcquireSRWLockShared(&g_ow.lock); u32 k = (u32)((u64)h.ptr * 0x9E3779B97F4A7C15ull >> 52); for (u32 i = 0; i < 4096u && g_ow.view[k].at; i++, k = (k + 1u) & 4095u) if (g_ow.view[k].at == h.ptr) { *w = g_ow.view[k].w; *hh = g_ow.view[k].h; *f = g_ow.view[k].fmt; got = 1; break; } ReleaseSRWLockShared(&g_ow.lock); return got;
}
/* what a view asks for against what the resource is; f 0: the resource's own format */
static void ow_view(const char* name, const D3D12_RESOURCE_DESC* r, u32 f, u32 need)
{
    OW_LOOK(OW_VIEW); OW_LOOK(OW_CAST); if (need && !((u32)r->Flags & need)) ow_no(OW_VIEW, 1, 0, need, "%s of a resource without the flag for it (0x%X)", name, (u32)r->Flags); if (r->Dimension == D3D12_RESOURCE_DIMENSION_BUFFER) return;
    if (!f) { if (ow_typeless((u32)r->Format) || (need == 0 && ow_depth((u32)r->Format))) ow_no(OW_VIEW, 1, 0, 100u + (u32)r->Format, "%s without a format of a resource of format %u", name, (unsigned)r->Format); return; }
    if (ow_family(f) != ow_family((u32)r->Format)) ow_no(OW_CAST, 1, 0, f << 8 | (u32)r->Format, "%s of format %u on a resource of format %u (RelaxedFormatCastingSupported)", name, f, (unsigned)r->Format);
    else if (f != (u32)r->Format && !ow_typeless((u32)r->Format)) ow_no(OW_CAST, 0, 0, f << 8 | (u32)r->Format, "%s of format %u on a resource made as %u (CastingFullyTypedFormatSupported)", name, f, (unsigned)r->Format);
}
static void STDMETHODCALLTYPE ow_CreateShaderResourceView(ID3D12Device* t, ID3D12Resource* r, const D3D12_SHADER_RESOURCE_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    if (ow_on()) {
        if (!r && !v) ow_no(OW_VIEW, 1, 0, 1, "a view of nothing, without a word what it would be");
        if (r) { D3D12_RESOURCE_DESC d; r->lpVtbl->GetDesc(r, &d); ow_view("a view", &d, v ? (u32)v->Format : 0u, 0);
            if (v && d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER && v->ViewDimension == D3D12_SRV_DIMENSION_BUFFER) { const u32 one = v->Buffer.StructureByteStride ? v->Buffer.StructureByteStride : v->Buffer.Flags & D3D12_BUFFER_SRV_FLAG_RAW ? 4u : ow_bytes((u32)v->Format);
                if ((v->Buffer.Flags & D3D12_BUFFER_SRV_FLAG_RAW) && (v->Buffer.FirstElement & 3u)) ow_no(OW_VIEW, 1, 0, 2, "a raw view that begins at %llu (a multiple of 16 bytes is wanted)", (unsigned long long)v->Buffer.FirstElement * 4u);
                if (v->Buffer.StructureByteStride > 2048u || (v->Buffer.StructureByteStride & 3u)) ow_no(OW_VIEW, 1, 0, 3, "a view of pieces of %u bytes", v->Buffer.StructureByteStride);
                if ((v->Buffer.FirstElement + v->Buffer.NumElements) * one > d.Width) ow_no(OW_VIEW, 1, 0, 4, "a view of %llu bytes of a buffer of %llu", (unsigned long long)(v->Buffer.FirstElement + v->Buffer.NumElements) * one, (unsigned long long)d.Width); }
            else if (v && v->ViewDimension == D3D12_SRV_DIMENSION_TEXTURE2D && v->Texture2D.MipLevels != 0xFFFFFFFFu && v->Texture2D.MostDetailedMip + v->Texture2D.MipLevels > d.MipLevels) ow_no(OW_VIEW, 1, 0, 5, "a view of the levels %u to %u of a picture with %u", v->Texture2D.MostDetailedMip, v->Texture2D.MostDetailedMip + v->Texture2D.MipLevels, d.MipLevels); }
    }
    g_rc.dev->CreateShaderResourceView(t, r, v, h);
}
static void STDMETHODCALLTYPE ow_CreateUnorderedAccessView(ID3D12Device* t, ID3D12Resource* r, ID3D12Resource* c, const D3D12_UNORDERED_ACCESS_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    if (ow_on()) {
        if (!r && !v) ow_no(OW_VIEW, 1, 0, 6, "a view to write into nothing, without a word what it would be"); if (r) { D3D12_RESOURCE_DESC d; r->lpVtbl->GetDesc(r, &d); ow_view("a view to write into", &d, v ? (u32)v->Format : 0u, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); const u32 f = v && v->Format ? (u32)v->Format : (u32)d.Format;
            if (d.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) { D3D12_FEATURE_DATA_FORMAT_SUPPORT q = {0}; q.Format = (DXGI_FORMAT)f; if (SUCCEEDED(g_rc.dev->CheckFeatureSupport(t, D3D12_FEATURE_FORMAT_SUPPORT, &q, sizeof q)) && !(q.Support1 & D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW)) ow_no(OW_VIEW, 1, 0, 7, "a view to write into of format %u", f);
                if (f == 87 || f == 88 || f == 91 || f == 29) ow_no(OW_VIEW, 1, 0, 8, "a view to write into of format %u: not every card", f); } }
    }
    g_rc.dev->CreateUnorderedAccessView(t, r, c, v, h);
}
static void STDMETHODCALLTYPE ow_CreateConstantBufferView(ID3D12Device* t, const D3D12_CONSTANT_BUFFER_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h)
{ if (ow_on() && v) { OW_LOOK(OW_VIEW); if ((v->BufferLocation & 255u) || (v->SizeInBytes & 255u) || v->SizeInBytes > 65536u) ow_no(OW_VIEW, 1, 0, 9, "numbers at 0x%llX, %u bytes", (unsigned long long)v->BufferLocation, v->SizeInBytes); } g_rc.dev->CreateConstantBufferView(t, v, h); }
static void STDMETHODCALLTYPE ow_CreateRenderTargetView(ID3D12Device* t, ID3D12Resource* r, const D3D12_RENDER_TARGET_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    if (ow_on()) { if (!r && !v) ow_no(OW_VIEW, 1, 0, 10, "a view to draw into nothing"); if (r) { D3D12_RESOURCE_DESC d; u32 s[3] = {1, 1, 1}; r->lpVtbl->GetDesc(r, &d); ow_view("a view to draw into", &d, v ? (u32)v->Format : 0u, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET); ow_level(&d, v && v->ViewDimension == D3D12_RTV_DIMENSION_TEXTURE2D ? v->Texture2D.MipSlice : 0u, s); ow_view_put(h, s[0], s[1], v && v->Format ? (u32)v->Format : (u32)d.Format); } }
    g_rc.dev->CreateRenderTargetView(t, r, v, h);
}
static void STDMETHODCALLTYPE ow_CreateDepthStencilView(ID3D12Device* t, ID3D12Resource* r, const D3D12_DEPTH_STENCIL_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h)
{
    if (ow_on()) { if (!r && !v) ow_no(OW_VIEW, 1, 0, 11, "a depth view of nothing"); if (r) { D3D12_RESOURCE_DESC d; u32 s[3] = {1, 1, 1}; r->lpVtbl->GetDesc(r, &d); ow_view("a depth view", &d, v ? (u32)v->Format : 0u, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL); ow_level(&d, v && v->ViewDimension == D3D12_DSV_DIMENSION_TEXTURE2D ? v->Texture2D.MipSlice : 0u, s); ow_view_put(h, s[0], s[1], v && v->Format ? (u32)v->Format : (u32)d.Format); } }
    g_rc.dev->CreateDepthStencilView(t, r, v, h);
}
static int ow_sampler(u32 filter, u32 aniso, u32 compare, float lo, float hi, u32 flags)
{
    OW_LOOK(OW_SAMPLER); const u32 k = filter & 0x7Fu; const int any = k == 0x55u, plain = !(k & ~0x15u);      /* 0x54, 0x55: with a point between the levels of 0x54 only since OPTIONS19 */
    if ((!any && !plain) || filter > 0x1D5u) return ow_no(OW_SAMPLER, 1, 0, filter, "filter 0x%X (AnisoFilterWithPointMipSupported)", filter); if (flags) return ow_no(OW_SAMPLER, 1, 0, flags, "a sampler with the flags 0x%X", flags);
    if ((any && (aniso < 1u || aniso > 16u)) || !(lo <= hi) || ((filter & 0x80u) && !(filter & 0x100u) && (compare < 1u || compare > 8u))) return ow_no(OW_SAMPLER, 1, 0, 2, "filter 0x%X, %u times, compares %u, levels %g to %g", filter, aniso, compare, lo, hi); return 0;
}
static void STDMETHODCALLTYPE ow_CreateSampler(ID3D12Device* t, const D3D12_SAMPLER_DESC* s, D3D12_CPU_DESCRIPTOR_HANDLE h) { if (ow_on() && s) ow_sampler((u32)s->Filter, s->MaxAnisotropy, (u32)s->ComparisonFunc, s->MinLOD, s->MaxLOD, 0); g_rc.dev->CreateSampler(t, s, h); }

/* A program of the card says in its head which abilities it needs (the part SFI0), and in its code of which model it is. */
static int ow_shader(const char* kind, const void* code, SIZE_T bytes)
{
    const u8* const b = (const u8*)code; u32 n, at, model = 0; u64 need = 0; int no = 0; if (!b || bytes < 32u || memcmp(b, "DXBC", 4)) return 0; memcpy(&n, b + 28, 4); OW_LOOK(OW_SHADER); OW_LOOK(OW_MODEL);
    for (u32 i = 0; i < n && 32u + 4u * i + 4u <= bytes; i++) { memcpy(&at, b + 32 + 4 * i, 4); if ((SIZE_T)at + 16u > bytes) continue; if (!memcmp(b + at, "SFI0", 4)) memcpy(&need, b + at + 8, 8); if (!memcmp(b + at, "SHEX", 4) || !memcmp(b + at, "SHDR", 4) || !memcmp(b + at, "DXIL", 4)) { memcpy(&model, b + at + 8, 4); model &= 0xFFu; } }
    /* bits every card with feature level 11 has: 1 raw buffers, 0x40 the shader extensions of 11.1, 2 writing from every stage; others by name */
    static const char* const word[32] = { "doubles", NULL, "writing at every stage", "64 places to write", "least precision", "doubles of 11.1", NULL, "comparison of level 9", "tiles", "stencil from the program", "inner coverage", "typed loads of more formats", "ordered views", "layer from every stage", "waves", "64-bit numbers", "view id",
        "barycentrics", "16-bit numbers", "shading rate", "rays", "feedback", "64-bit atomics on pictures", "64-bit atomics on groups", "derivatives in meshes", "heaps by number", "samplers by number", "27", "64-bit atomics by number", "29", "30", "31" };
    for (u32 i = 0; i < 64u; i++) if (need >> i & 1u) { if (i == 1 || i == 6) continue; const int late = i >= 21u; no |= ow_no(OW_SHADER, late, 0, i * 7u + (u32)kind[0], "a %s program needs: %s", kind, i < 32u && word[i] ? word[i] : "something unknown"); }
    if ((model >> 4) > 6u || ((model >> 4) == 6u && (model & 15u) > 6u)) no |= ow_no(OW_MODEL, 1, 0, model, "a %s program of model %u.%u", kind, model >> 4, model & 15u); else if ((model >> 4) == 6u) ow_no(OW_MODEL, 0, 0, model, "a %s program of model %u.%u", kind, model >> 4, model & 15u);
    return no;
}
static int ow_pipeline(const D3D12_GRAPHICS_PIPELINE_STATE_DESC* p)      /* 1: refused */
{
    if (!ow_on() || !p) return 0; int no = 0; no |= ow_shader("vertex", p->VS.pShaderBytecode, p->VS.BytecodeLength); no |= ow_shader("pixel", p->PS.pShaderBytecode, p->PS.BytecodeLength); no |= ow_shader("geometry", p->GS.pShaderBytecode, p->GS.BytecodeLength);
    OW_LOOK(OW_BLEND); OW_LOOK(OW_VERTEX); for (int i = 0; i < 8; i++) { const D3D12_RENDER_TARGET_BLEND_DESC* const b = &p->BlendState.RenderTarget[i]; if (b->SrcBlend > 19 || b->DestBlend > 19 || b->SrcBlendAlpha > 19 || b->DestBlendAlpha > 19) no |= ow_no(OW_BLEND, 1, 0, 1, "a blend factor of alpha alone (%u %u %u %u)", b->SrcBlend, b->DestBlend, b->SrcBlendAlpha, b->DestBlendAlpha);
        const int two = b->BlendEnable && ((b->SrcBlend >= 16 && b->SrcBlend <= 19) || (b->DestBlend >= 16 && b->DestBlend <= 19) || (b->SrcBlendAlpha >= 16 && b->SrcBlendAlpha <= 19) || (b->DestBlendAlpha >= 16 && b->DestBlendAlpha <= 19)); if (two && (i || p->NumRenderTargets != 1)) no |= ow_no(OW_BLEND, 1, 0, 2, "two colours of one program blended with %u pictures", p->NumRenderTargets);
        if (b->BlendEnable && ((b->SrcBlendAlpha >= 3 && b->SrcBlendAlpha <= 4) || (b->DestBlendAlpha >= 3 && b->DestBlendAlpha <= 4) || (b->SrcBlendAlpha >= 9 && b->SrcBlendAlpha <= 10) || (b->DestBlendAlpha >= 9 && b->DestBlendAlpha <= 10) || b->SrcBlendAlpha == 16 || b->SrcBlendAlpha == 17 || b->DestBlendAlpha == 16 || b->DestBlendAlpha == 17)) no |= ow_no(OW_BLEND, 1, 0, 3, "a colour as the factor of alpha (%u %u)", b->SrcBlendAlpha, b->DestBlendAlpha); if (b->BlendEnable && b->LogicOpEnable) no |= ow_no(OW_BLEND, 1, 0, 4, "blend and logic together"); if (!p->BlendState.IndependentBlendEnable) break; }
    for (u32 i = 0; i < p->InputLayout.NumElements; i++) { const D3D12_INPUT_ELEMENT_DESC* const e = &p->InputLayout.pInputElementDescs[i]; const u32 one = ow_bytes((u32)e->Format), step = one < 4u ? one : 4u; if (e->AlignedByteOffset != D3D12_APPEND_ALIGNED_ELEMENT && step && e->AlignedByteOffset % step) no |= ow_no(OW_VERTEX, 1, 0, 1, "a vertex part of format %u at %u (UnrestrictedVertexElementAlignmentSupported)", (unsigned)e->Format, e->AlignedByteOffset); }
    if (p->PrimitiveTopologyType < 1 || p->PrimitiveTopologyType > 4) no |= ow_no(OW_TOPO, 1, 0, 1, "a pipeline for primitives of kind %u", (unsigned)p->PrimitiveTopologyType); if ((u32)p->Flags & ~1u) no |= ow_no(OW_FLAGS, 1, 0, (u32)p->Flags, "a pipeline with the flags 0x%X", (u32)p->Flags);
    if (p->SampleDesc.Count > 1u && !p->NumRenderTargets && !p->DSVFormat) no |= ow_no(OW_FLAGS, 1, 0, 5, "%u samples and nothing to draw into", p->SampleDesc.Count);
    if (p->RasterizerState.ConservativeRaster) no |= ow_no(OW_FLAGS, 0, 0, 6, "conservative rasterizing"); return no;
}
static void ow_pipeline_is(ID3D12PipelineState* made, u32 n, const DXGI_FORMAT* rt, DXGI_FORMAT z)
{
    if (!ow_on() || !made) return; u32 k = (u32)((u64)(size_t)made * 0x9E3779B97F4A7C15ull >> 51); AcquireSRWLockExclusive(&g_ow.lock); for (u32 i = 0; i < 8192u; i++, k = (k + 1u) & 8191u) if (!g_ow.form[k].p || g_ow.form[k].p == made) { g_ow.form[k].p = made; for (u32 j = 0; j < 8u; j++) g_ow.form[k].rt[j] = (u8)(j < n ? rt[j] : 0); g_ow.form[k].z = (u8)z; break; } ReleaseSRWLockExclusive(&g_ow.lock);
}
static int ow_root(const void* blob, SIZE_T bytes)
{
    if (!ow_on()) return 0; const u8* const b = (const u8*)blob; u32 n, at, v = 0; if (!b || bytes < 36u || memcmp(b, "DXBC", 4)) return 0; memcpy(&n, b + 28, 4); OW_LOOK(OW_ROOT); for (u32 i = 0; i < n && 36u + 4u * i <= bytes; i++) { memcpy(&at, b + 32 + 4 * i, 4); if ((SIZE_T)at + 12u <= bytes && !memcmp(b + at, "RTS0", 4)) memcpy(&v, b + at + 8, 4); }
    return v > 2u ? ow_no(OW_ROOT, 1, 0, v, "a root signature of version 1.%u", v - 1u) : v == 2u ? ow_no(OW_ROOT, 0, 0, v, "a root signature of version 1.1") : 0;
}

/* ---- the list ---- */
static void ow_fresh(void) { g_ow.low_w = g_ow.low_h = 0xFFFFFFFFu; g_ow.top_w = g_ow.top_h = 0; memset(g_ow.fmt, 0, sizeof g_ow.fmt); g_ow.zfmt = 0; memset(&g_ow.vp, 0, sizeof g_ow.vp); memset(&g_ow.sc, 0, sizeof g_ow.sc); }
static void ow_ready(int compute)      /* a draw or a dispatch */
{
    if (*g_ow.refuse && g_rc.pso) { const char* const n = ld_pass_name(g_rc.pso); if (n && !strncmp(n, g_ow.refuse, strlen(g_ow.refuse))) { static u32 said; g_ow.bad = 1; if (said++ < 6u) fprintf(stderr, "[old-windows] TEST: the list with '%s' is refused, frame %u\n", n, g_ld_frames); } }
    if (!ow_on() || compute || !g_rc.pso) return; OW_LOOK(OW_BEYOND); OW_LOOK(OW_FORMATS);
    if (g_ow.low_w != g_ow.top_w || g_ow.low_h != g_ow.top_h) {      /* different sizes: only inside the smallest */
        const D3D12_RECT* const s = &g_ow.sc; const D3D12_VIEWPORT* const v = &g_ow.vp; const float r = v->TopLeftX + v->Width, b = v->TopLeftY + v->Height; const LONG x = (float)s->right < r ? s->right : (LONG)ceilf(r), y = (float)s->bottom < b ? s->bottom : (LONG)ceilf(b);
        if (g_ow.top_w && (x > (LONG)g_ow.low_w || y > (LONG)g_ow.low_h)) ow_no(OW_BEYOND, 0, 1, 1, "drawn as far as %ld,%ld, the smallest of its pictures is %ux%u, the largest %ux%u", x, y, g_ow.low_w, g_ow.low_h, g_ow.top_w, g_ow.top_h); }
    u8 rt[8] = {0}, z = 0; int got = 0; u32 k = (u32)((u64)(size_t)g_rc.pso * 0x9E3779B97F4A7C15ull >> 51); AcquireSRWLockShared(&g_ow.lock); for (u32 i = 0; i < 8192u && g_ow.form[k].p; i++, k = (k + 1u) & 8191u) if (g_ow.form[k].p == g_rc.pso) { memcpy(rt, g_ow.form[k].rt, 8); z = g_ow.form[k].z; got = 1; break; } ReleaseSRWLockShared(&g_ow.lock); if (!got) return;
    for (u32 i = 0; i < 8u; i++) if (rt[i] && g_ow.fmt[i] && rt[i] != g_ow.fmt[i]) ow_no(OW_FORMATS, 0, 1, i, "the pipeline draws format %u, the picture %u has %u", rt[i], i, g_ow.fmt[i]); if (z && g_ow.zfmt && z != g_ow.zfmt) ow_no(OW_FORMATS, 0, 1, 9, "the pipeline's depth is format %u, the depth buffer's %u", z, g_ow.zfmt); if (!z && g_ow.zfmt) ow_no(OW_FORMATS, 0, 1, 10, "a depth buffer (format %u) is there, the pipeline was made for none", g_ow.zfmt);
}
static void ow_copy(const D3D12_TEXTURE_COPY_LOCATION* d, u32 x, u32 y, u32 z, const D3D12_TEXTURE_COPY_LOCATION* s, const D3D12_BOX* b)
{
    if (!ow_on() || !d || !s) return; OW_LOOK(OW_COPY); OW_LOOK(OW_COPY_FORM); OW_LOOK(OW_COPY_ROOM); OW_LOOK(OW_COPY_KINDS); if (!d->pResource || !s->pResource) { ow_no(OW_COPY_ROOM, 1, 1, 1, "a copy from or to nothing"); return; }
    D3D12_RESOURCE_DESC q[2]; u32 size[2][3], fmt[2]; const D3D12_TEXTURE_COPY_LOCATION* const l[2] = { s, d }; int whole = 1;
    for (int i = 0; i < 2; i++) {
        l[i]->pResource->lpVtbl->GetDesc(l[i]->pResource, &q[i]);
        if (l[i]->Type == D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT) {
            const D3D12_SUBRESOURCE_FOOTPRINT* const f = &l[i]->PlacedFootprint.Footprint; const u64 at = l[i]->PlacedFootprint.Offset; const u32 four = ow_blocks((u32)f->Format) ? 4u : 1u, one = ow_bytes((u32)f->Format); g_ow.copies++; size[i][0] = f->Width; size[i][1] = f->Height; size[i][2] = f->Depth; fmt[i] = (u32)f->Format;
            if ((at % 512u) || (f->RowPitch % 256u)) { g_ow.wrong++; ow_no(OW_COPY, 1, 1, (u32)(at % 512u) << 16 | f->RowPitch % 256u, "a picture at %llu (%llu too far), rows %u apart, format %u, %ux%ux%u", (unsigned long long)at, (unsigned long long)(at % 512u), f->RowPitch, (unsigned)f->Format, f->Width, f->Height, f->Depth); }
            if (q[i].Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) ow_no(OW_COPY_ROOM, 1, 1, 2, "a place in a buffer, but the resource is a picture"); if (!f->Width || !f->Height || !f->Depth || !one || ow_depth((u32)f->Format)) { ow_no(OW_COPY_FORM, 1, 1, 3, "a picture in a buffer of format %u, %ux%ux%u", (unsigned)f->Format, f->Width, f->Height, f->Depth); continue; }
            if (four > 1u && ((f->Width | f->Height) & 3u)) ow_no(OW_COPY_BLOCKS, 1, 1, 4, "blocks in a buffer, %ux%u", f->Width, f->Height); const u64 row = (u64)((f->Width + four - 1u) / four) * one, rows = (u64)((f->Height + four - 1u) / four) * f->Depth;
            if (row > f->RowPitch && rows > 1u) ow_no(OW_COPY_ROOM, 1, 1, 5, "rows of %llu bytes only %u apart", (unsigned long long)row, f->RowPitch); if (at + f->RowPitch * (rows - 1u) + row > q[i].Width) ow_no(OW_COPY_ROOM, 1, 1, 6, "a picture as far as %llu in a buffer of %llu", (unsigned long long)(at + f->RowPitch * (rows - 1u) + row), (unsigned long long)q[i].Width);
        } else { fmt[i] = (u32)q[i].Format; if (q[i].Dimension == D3D12_RESOURCE_DIMENSION_BUFFER || !ow_level(&q[i], l[i]->SubresourceIndex, size[i])) { ow_no(OW_COPY_ROOM, 1, 1, 7, "part %u of a picture with %u levels, %u deep", l[i]->SubresourceIndex, q[i].MipLevels, q[i].DepthOrArraySize); return; } }
    }
    const u32 fa = ow_family(fmt[0]), fb = ow_family(fmt[1]); const int plane = (fa == 19 || fb == 19 || fa == 44 || fb == 44) && (fa == 39 || fb == 39 || fa == 60 || fb == 60 || fa == 44 || fb == 44);
    if (fa != fb && !plane) { if (ow_bytes(fmt[0]) == ow_bytes(fmt[1]) && ow_blocks(fmt[0]) != ow_blocks(fmt[1])) ow_no(OW_COPY_FORM, 0, 1, fa << 8 | fb, "from format %u to %u: blocks as numbers", fmt[0], fmt[1]); else ow_no(OW_COPY_FORM, 1, 1, fa << 8 | fb, "from format %u to %u", fmt[0], fmt[1]); return; }
    if (s->Type != D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT && d->Type != D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT && q[0].Dimension != q[1].Dimension) ow_no(OW_COPY_KINDS, 0, 1, 1, "from a picture of kind %u to one of kind %u (TextureCopyBetweenDimensionsSupported)", (unsigned)q[0].Dimension, (unsigned)q[1].Dimension);
    u32 w = size[0][0], h = size[0][1], t = size[0][2]; if (b) { if (b->right <= b->left || b->bottom <= b->top || b->back <= b->front) return; const u32 e = ow_blocks(fmt[0]) ? 3u : 0u; if (b->right > ((w + e) & ~e) || b->bottom > ((h + e) & ~e) || b->back > t) ow_no(OW_COPY_ROOM, 1, 1, 8, "the part %u,%u,%u to %u,%u,%u of a picture of %ux%ux%u", b->left, b->top, b->front, b->right, b->bottom, b->back, w, h, t);
        if (e && ((b->left | b->top) & 3u || ((b->right & 3u) && b->right != w) || ((b->bottom & 3u) && b->bottom != h))) ow_no(OW_COPY_BLOCKS, 1, 1, 9, "the part %u,%u to %u,%u of a block picture of %ux%u", b->left, b->top, b->right, b->bottom, w, h); whole = !b->left && !b->top && !b->front && b->right == w && b->bottom == h && b->back == t; w = b->right - b->left; h = b->bottom - b->top; t = b->back - b->front; }
    const u32 e = ow_blocks(fmt[1]) ? 3u : 0u; if (x + w > ((size[1][0] + e) & ~e) || y + h > ((size[1][1] + e) & ~e) || z + t > size[1][2]) ow_no(OW_COPY_ROOM, 1, 1, 10, "%ux%ux%u to %u,%u,%u of a picture of %ux%ux%u", w, h, t, x, y, z, size[1][0], size[1][1], size[1][2]); if (e && ((x | y) & 3u)) ow_no(OW_COPY_BLOCKS, 1, 1, 11, "to %u,%u of a block picture", x, y);
    if (((u32)q[0].Flags | (u32)q[1].Flags) & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) { OW_LOOK(OW_COPY_DEPTH); if (!whole || x || y || z || ((u32)q[1].Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL && (w != size[1][0] || h != size[1][1]))) ow_no(OW_COPY_DEPTH, 1, 1, 1, "%ux%u of a depth buffer of %ux%u", w, h, size[0][0], size[0][1]); }
}
static void STDMETHODCALLTYPE ow_CopyResource(ID3D12GraphicsCommandList* t, ID3D12Resource* d, ID3D12Resource* s)
{
    if (ow_on()) { OW_LOOK(OW_COPY_ROOM); D3D12_RESOURCE_DESC a, b; if (!d || !s) ow_no(OW_COPY_ROOM, 1, 1, 20, "a copy from or to nothing"); else { d->lpVtbl->GetDesc(d, &a); s->lpVtbl->GetDesc(s, &b); if (a.Dimension != b.Dimension || a.Width != b.Width || a.Height != b.Height || a.DepthOrArraySize != b.DepthOrArraySize || a.MipLevels != b.MipLevels || a.SampleDesc.Count != b.SampleDesc.Count || ow_family((u32)a.Format) != ow_family((u32)b.Format)) ow_no(OW_COPY_ROOM, 1, 1, 21, "a whole copy of %llux%ux%u (format %u) to %llux%ux%u (format %u)", (unsigned long long)b.Width, b.Height, b.DepthOrArraySize, (unsigned)b.Format, (unsigned long long)a.Width, a.Height, a.DepthOrArraySize, (unsigned)a.Format); } }
    g_rc.list->CopyResource(t, d, s);
}
static void STDMETHODCALLTYPE ow_CopyBufferRegion(ID3D12GraphicsCommandList* t, ID3D12Resource* d, UINT64 to, ID3D12Resource* s, UINT64 from, UINT64 n)
{
    if (ow_on() && d && s) { OW_LOOK(OW_COPY_ROOM); D3D12_RESOURCE_DESC a, b; d->lpVtbl->GetDesc(d, &a); s->lpVtbl->GetDesc(s, &b); if (a.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER || b.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER || to + n > a.Width || from + n > b.Width || !n || d == s) ow_no(OW_COPY_ROOM, 1, 1, 22, "%llu bytes from %llu of %llu to %llu of %llu", (unsigned long long)n, (unsigned long long)from, (unsigned long long)b.Width, (unsigned long long)to, (unsigned long long)a.Width); }
    g_rc.list->CopyBufferRegion(t, d, to, s, from, n);
}
static void STDMETHODCALLTYPE ow_RSSetViewports(ID3D12GraphicsCommandList* t, UINT n, const D3D12_VIEWPORT* v)
{
    if (n && v) g_ow.vp = v[0]; if (ow_on()) for (u32 i = 0; i < n && v; i++) { OW_LOOK(OW_PORT); const D3D12_VIEWPORT* const p = &v[i];
        if (!(p->Width >= 0) || !(p->Height >= 0) || !(p->MinDepth <= p->MaxDepth)) ow_no(OW_PORT, 1, 1, 1, "%g,%g %gx%g, depth %g to %g (InvertedViewport...Supported)", p->TopLeftX, p->TopLeftY, p->Width, p->Height, p->MinDepth, p->MaxDepth);
        else if (!(p->MinDepth >= 0) || !(p->MaxDepth <= 1) || !(p->TopLeftX >= -32768.f) || !(p->TopLeftY >= -32768.f) || !(p->TopLeftX + p->Width <= 32767.f) || !(p->TopLeftY + p->Height <= 32767.f) || p->Width > 32767.f || p->Height > 32767.f) ow_no(OW_PORT, 1, 1, 2, "%g,%g %gx%g, depth %g to %g", p->TopLeftX, p->TopLeftY, p->Width, p->Height, p->MinDepth, p->MaxDepth); }
    g_rc.list->RSSetViewports(t, n, v);
}
static void STDMETHODCALLTYPE ow_RSSetScissorRects(ID3D12GraphicsCommandList* t, UINT n, const D3D12_RECT* r)
{ if (n && r) g_ow.sc = r[0]; if (ow_on()) for (u32 i = 0; i < n && r; i++) { OW_LOOK(OW_RECT); if (r[i].right < r[i].left || r[i].bottom < r[i].top || r[i].left < -32768 || r[i].top < -32768 || r[i].right > 65536 || r[i].bottom > 65536) ow_no(OW_RECT, 0, 1, 1, "%ld,%ld to %ld,%ld", r[i].left, r[i].top, r[i].right, r[i].bottom); } g_rc.list->RSSetScissorRects(t, n, r); }
static void ow_outputs(u32 n, const D3D12_CPU_DESCRIPTOR_HANDLE* r, BOOL one, const D3D12_CPU_DESCRIPTOR_HANDLE* z)
{
    if (!ow_on()) return; OW_LOOK(OW_SIZES); g_ow.low_w = g_ow.low_h = 0xFFFFFFFFu; g_ow.top_w = g_ow.top_h = 0; memset(g_ow.fmt, 0, sizeof g_ow.fmt); g_ow.zfmt = 0; char s[200]; int k = 0; s[0] = 0;
    for (u32 i = 0; i < n + (z != NULL) && i < 9u; i++) { D3D12_CPU_DESCRIPTOR_HANDLE h; if (i == n) h = *z; else if (one) { h = r[0]; h.ptr += (SIZE_T)i * g.rtv_step; } else h = r[i]; u32 w, hh, f; if (!ow_view_get(h, &w, &hh, &f)) continue; if (w < g_ow.low_w) g_ow.low_w = w; if (hh < g_ow.low_h) g_ow.low_h = hh; if (w > g_ow.top_w) g_ow.top_w = w; if (hh > g_ow.top_h) g_ow.top_h = hh; if (i == n) g_ow.zfmt = f; else g_ow.fmt[i] = f; if (k >= 0 && k < 160) k += snprintf(s + k, sizeof s - (size_t)k, " %s%ux%u/%u", i == n ? "depth " : "", w, hh, f); }
    if (g_ow.top_w && (g_ow.low_w != g_ow.top_w || g_ow.low_h != g_ow.top_h)) ow_no(OW_SIZES, 0, 1, g_ow.low_w * 65536u + g_ow.top_w, "different sizes (MismatchingOutputDimensionsSupported):%s", s); if (!g_ow.top_w) g_ow.low_w = g_ow.low_h = 0;
}
static void ow_topo(u32 p) { if (ow_on()) { OW_LOOK(OW_TOPO); if (p == 6u || p > 64u || (p > 5u && p < 10u) || (p > 13u && p < 33u)) ow_no(OW_TOPO, 1, 1, p, "primitives of kind %u (TriangleFanSupported)", p); } }
static void ow_vertices(u32 n, const D3D12_VERTEX_BUFFER_VIEW* v) { if (ow_on() && v) for (u32 i = 0; i < n; i++) { OW_LOOK(OW_VERTEX); if ((v[i].BufferLocation & 3u) || (v[i].StrideInBytes & 3u) || v[i].StrideInBytes > 2048u) ow_no(OW_VERTEX, 0, 1, 2, "vertices at 0x%llX, %u apart (UnrestrictedVertexElementAlignmentSupported)", (unsigned long long)v[i].BufferLocation, v[i].StrideInBytes); } }
static void ow_indices(const D3D12_INDEX_BUFFER_VIEW* v) { if (ow_on() && v) { OW_LOOK(OW_INDEX); const u32 one = v->Format == DXGI_FORMAT_R32_UINT ? 4u : 2u; if (v->BufferLocation % one || (v->Format != DXGI_FORMAT_R32_UINT && v->Format != DXGI_FORMAT_R16_UINT)) ow_no(OW_INDEX, 1, 1, 1, "indices at 0x%llX, format %u", (unsigned long long)v->BufferLocation, (unsigned)v->Format); } }
static void STDMETHODCALLTYPE ow_ResourceBarrier(ID3D12GraphicsCommandList* t, UINT n, const D3D12_RESOURCE_BARRIER* b)
{
    if (ow_on()) for (u32 i = 0; i < n && b; i++) { OW_LOOK(OW_TURN); if (b[i].Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION) continue; const D3D12_RESOURCE_TRANSITION_BARRIER* const x = &b[i].Transition; if (!x->pResource) { ow_no(OW_TURN, 1, 1, 1, "the state of nothing"); continue; } D3D12_RESOURCE_DESC d; x->pResource->lpVtbl->GetDesc(x->pResource, &d);
        const u32 s = (u32)x->StateBefore | (u32)x->StateAfter, f = (u32)d.Flags, wr = 0x4u | 0x8u | 0x10u | 0x400u | 0x1000u | 0x100u, a[2] = { (u32)x->StateBefore, (u32)x->StateAfter }; const u32 parts = (d.MipLevels ? d.MipLevels : 1u) * (d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? 1u : d.DepthOrArraySize) * 2u;
        if (a[0] == a[1] && !b[i].Flags) ow_no(OW_TURN, 0, 1, 2, "from state 0x%X to the same", a[0]); if (((s & 4u) && !(f & 1u)) || ((s & 0x30u) && !(f & 2u)) || ((s & 8u) && !(f & 4u)) || ((s & 0xC0u) && (f & 8u))) ow_no(OW_TURN, 1, 1, s, "from state 0x%X to 0x%X, the resource has the flags 0x%X, format %u", a[0], a[1], f, (unsigned)d.Format);
        for (int k = 0; k < 2; k++) if ((a[k] & wr) && (a[k] & (a[k] - 1u))) ow_no(OW_TURN, 1, 1, a[k] ^ 0x80000000u, "state 0x%X: writing together with something else", a[k]); if (x->Subresource != D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES && x->Subresource >= parts) ow_no(OW_TURN, 1, 1, 3, "part %u of %u", x->Subresource, parts);
        if (s & 0x1400000u) ow_no(OW_TURN, 1, 1, 4, "a state of newer systems, 0x%X", s); }
    (g_rc.list->ResourceBarrier)(t, n, b);      /* in brackets: rsx_card.h's word of the same name would come back in here for ever */
}
static void STDMETHODCALLTYPE ow_ResolveQueryData(ID3D12GraphicsCommandList* t, ID3D12QueryHeap* q, D3D12_QUERY_TYPE k, UINT a, UINT n, ID3D12Resource* to, UINT64 at) { if (ow_on()) { OW_LOOK(OW_QUERY); if (at & 7u) ow_no(OW_QUERY, 1, 1, 1, "answers at %llu", (unsigned long long)at); } g_rc.list->ResolveQueryData(t, q, k, a, n, to, at); }
static void ow_many(u32 x, u32 y, u32 z) { if (ow_on()) { OW_LOOK(OW_MANY); if (x > 65535u || y > 65535u || z > 65535u) ow_no(OW_MANY, 1, 1, 1, "%u x %u x %u groups", x, y, z); } }
static int ow_close(void) { const int bad = g_ow.bad; g_ow.bad = 0; if (bad) g_ow.lists++; return bad; }      /* 1: an older Direct3D would not close this list */
static void ow_sum(const char* when)
{
    if (!ow_on() && !*g_ow.refuse && !g_ow.mem_on) return; u64 no = 0, yes = 0, by = 0; for (int i = 0; i < OW_ALL; i++) { no += (u64)g_ow.refused[i]; yes += (u64)g_ow.looked[i]; by += (u64)g_ow.noted[i]; }
    fprintf(stderr, "[old-windows] %s frame %u: %llu calls looked at, %llu pictures copied to or from buffers, %llu refused, %llu lists lost, %llu noted", when, g_ld_frames, (unsigned long long)yes, (unsigned long long)g_ow.copies, (unsigned long long)no, (unsigned long long)g_ow.lists, (unsigned long long)by);
    for (int i = 0; i < OW_ALL; i++) if (g_ow.refused[i] || g_ow.noted[i]) fprintf(stderr, "; %s: %lld refused, %lld noted of %lld", g_ow_word[i], (long long)g_ow.refused[i], (long long)g_ow.noted[i], (long long)g_ow.looked[i]); if (g_ow.mem_on) fprintf(stderr, "; no memory %ld times of %ld", g_ow.mem_no, g_ow.mem_at); fputc('\n', stderr); fflush(stderr);
}
static void ld_own_effects_back(void);
static void ow_live(void)      /* the words of both tests out of a file (@) */
{
    if (g_ld_frames % 30u) return; static const char* const name[2] = { "LD_REFUSE_TEST", "LD_NO_MEMORY_TEST" }; static char was[2][24];
    for (int i = 0; i < 2; i++) {
        const char* const e = getenv(name[i]); if (!e || *e != '@') continue; char s[24] = ""; FILE* const f = fopen(e + 1, "rb"); if (f) { s[fread(s, 1, sizeof s - 1, f)] = 0; fclose(f); } s[strcspn(s, " \r\n")] = 0; if (!strcmp(s, was[i])) continue; snprintf(was[i], sizeof was[i], "%s", s);
        fprintf(stderr, "[old-windows] TEST: frame %u, %s is '%s' now\n", g_ld_frames, name[i], s); if (i) { u32 n = 0, k = 0; sscanf(s, "%u,%u", &n, &k); g_ow.mem_on = 0; g_ow.mem_n = n; g_ow.mem_k = k; g_ow.mem_no = 0; g_ow.mem_on = n != 0; } else if (!strcmp(s, "again")) { *g_ow.refuse = 0; ld_own_effects_back(); } else snprintf(g_ow.refuse, sizeof g_ow.refuse, "%s", s); }
}
static void ow_open(ID3D12DeviceVtbl* v)
{
    ow_on(); v->CreateCommittedResource = ow_CreateCommittedResource; v->CreatePlacedResource = ow_CreatePlacedResource; v->CreateHeap = ow_CreateHeap; v->CreateDescriptorHeap = ow_CreateDescriptorHeap; v->CheckFeatureSupport = ow_CheckFeatureSupport; v->CreateShaderResourceView = ow_CreateShaderResourceView;
    v->CreateUnorderedAccessView = ow_CreateUnorderedAccessView; v->CreateConstantBufferView = ow_CreateConstantBufferView; v->CreateRenderTargetView = ow_CreateRenderTargetView; v->CreateDepthStencilView = ow_CreateDepthStencilView; v->CreateSampler = ow_CreateSampler;
}
#endif

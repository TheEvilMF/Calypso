// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the count of pixels that pass the depth test, with D3D12 occlusion queries (rsx_zpass.h)
 *
 * The RSX counts while 0x17CC is 1, starts anew at 0x17C8 and stores the count at a report (0x1800, type 1). Titles read it
 * frames later: how much of a lens flare is to be seen. Here every counted draw has a query of its own, begun and ended
 * around the one draw call, so always inside one command list; a report adds up the queries since the last 0x17C8.
 * Nobody waits for the card: a report is answered with the newest finished number of its place, and its own number takes
 * that place when the card has it, one or two frames later as on the console.
 * Counted are the guest's pixels: a surface of twice the size has four of ours for each.
 *
 * Draws under a condition (0x1E98 = 02 and a report): Twisted Metal counts the body of a light, reports, and draws the light
 * only if some of the body was seen; there is no time for the CPU to know. So the count goes into a buffer of the card and
 * SetPredication leaves the draw out there.
 */
#include "rsx_zpass.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>

#define ZP_QUERIES 2048u        /* go round; four views with 49 flares each take 196 a frame */
#define ZP_REPORTS 1024u        /* reports whose number is not there yet */
#define ZP_MAIN    256u         /* places in main memory whose last number is kept */

static struct {
    int state;                                                  /* 0 not made yet, 1 good, -1 cannot be made */
    ID3D12QueryHeap* heap; ID3D12Resource* back; const u64* count;
    u64 next, resolved;                                         /* queries given out; of those, the ones a resolve is recorded for */
    u64 fence[ZP_QUERIES]; u32 scale4[ZP_QUERIES];
    ID3D12Resource* cond; int cond_state;                       /* the counts for the card's own eyes; 0 not made yet, 1 good, -1 cannot be made */
    u64 cond_fence;                                             /* the last list that looked at it: it is in the state PREDICATION there */
    unsigned long long known, hidden;
    u32 newest; int newest_there, newest_fed;                   /* the newest report, while it stands in `report`; its count is in `cond` */
    u64 newest_from, newest_to; int newest_lost;
    u64 from; u32 clears; int lost;                             /* the count that runs: its first query, the clears seen so far, a draw of it got no query */
    struct { u64 from, to, fence; volatile u32* slot; u32 ea; int lost; u32 under; } report[ZP_REPORTS];
    u32 r_first, r_n;
    struct { u32 ea, value; } main[ZP_MAIN];
} z;

static int zp_make(ID3D12Device* dev)
{
    z.state = -1;
    D3D12_QUERY_HEAP_DESC qd = { D3D12_QUERY_HEAP_TYPE_OCCLUSION, ZP_QUERIES, 0 };
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = ZP_QUERIES * 8u; rd.Height = 1; rd.DepthOrArraySize = 1;
    rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    void* m = NULL; HRESULT hr;
    if (FAILED(hr = dev->lpVtbl->CreateQueryHeap(dev, &qd, &IID_ID3D12QueryHeap, (void**)&z.heap)) ||
        FAILED(hr = dev->lpVtbl->CreateCommittedResource(dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL,
                                                         &IID_ID3D12Resource, (void**)&z.back)) ||
        FAILED(hr = z.back->lpVtbl->Map(z.back, 0, NULL, &m))) {
        fprintf(stderr, "[zpass] no queries (hr=0x%08lX): reports of passed pixels stay 0\n", (unsigned long)hr);
        return 0;
    }
    z.count = (const u64*)m;
    z.state = 1;
    fprintf(stderr, "[zpass] the title counts passed pixels from here on\n");
    return 1;
}

static int zp_make_cond(ID3D12Device* dev)
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = ZP_QUERIES * 8u; rd.Height = 1; rd.DepthOrArraySize = 1;
    rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    const HRESULT hr = dev->lpVtbl->CreateCommittedResource(dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, NULL,
                                                            &IID_ID3D12Resource, (void**)&z.cond);
    z.cond_state = SUCCEEDED(hr) ? 1 : -1;
    if (FAILED(hr)) fprintf(stderr, "[zpass] no buffer for conditions (hr=0x%08lX): hidden lights are drawn\n", (unsigned long)hr);
    return z.cond_state > 0;
}

static void zp_begin_count(u32 clears)          /* 0x17C8 came since the last look: the count starts anew */
{
    if (clears == z.clears) return;
    z.clears = clears; z.from = z.next; z.lost = 0;
}

u32 rsx_zpass_draw(ID3D12Device* dev, u32 scale4, u64 fence, u64 done, u32 clears)
{
    if (z.state <= 0 && (z.state < 0 || !zp_make(dev))) return RSX_ZPASS_NONE;
    zp_begin_count(clears);
    const u32 at = (u32)(z.next % ZP_QUERIES);
    if (z.fence[at] > done || (z.r_n && z.next - z.report[z.r_first].from >= ZP_QUERIES)) {      /* its last use is still on the way */
        rsx_zpass_collect(done);
        if (z.fence[at] > done || (z.r_n && z.next - z.report[z.r_first].from >= ZP_QUERIES)) { z.lost = 1; return RSX_ZPASS_NONE; }
    }
    if (z.next - z.from >= ZP_QUERIES) z.from = z.next - ZP_QUERIES + 1u;      /* a title that never starts anew: the newest ones */
    z.fence[at] = fence; z.scale4[at] = scale4;
    z.next++;
    return at;
}

int rsx_zpass_unresolved(u32* at, u32* n)
{
    if (z.resolved == z.next) return 0;
    const u32 a = (u32)(z.resolved % ZP_QUERIES), left = (u32)(z.next - z.resolved), end = ZP_QUERIES - a;
    *at = a; *n = left < end ? left : end;
    z.resolved += *n;
    return 1;
}

void rsx_zpass_record(ID3D12GraphicsCommandList* l, u32 what, u32 at, u32 n)
{
    if (what == RSX_ZPASS_BEGIN)    l->lpVtbl->BeginQuery(l, z.heap, D3D12_QUERY_TYPE_OCCLUSION, at);
    else if (what == RSX_ZPASS_END) l->lpVtbl->EndQuery(l, z.heap, D3D12_QUERY_TYPE_OCCLUSION, at);
    else if (what == RSX_ZPASS_RESOLVE) l->lpVtbl->ResolveQueryData(l, z.heap, D3D12_QUERY_TYPE_OCCLUSION, at, n, z.back, (UINT64)at * 8u);
    else if (what == RSX_ZPASS_FEED) {                          /* n: 1 = the first use in this list (a buffer is COMMON between lists), 2 = again */
        D3D12_RESOURCE_BARRIER b = {0};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = z.cond; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = n == 1u ? D3D12_RESOURCE_STATE_COMMON : D3D12_RESOURCE_STATE_PREDICATION; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        l->lpVtbl->ResourceBarrier(l, 1, &b);
        l->lpVtbl->ResolveQueryData(l, z.heap, D3D12_QUERY_TYPE_OCCLUSION, at, 1, z.cond, (UINT64)at * 8u);
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PREDICATION;
        l->lpVtbl->ResourceBarrier(l, 1, &b);
    }
    else if (what == RSX_ZPASS_IF)  l->lpVtbl->SetPredication(l, z.cond, (UINT64)at * 8u, D3D12_PREDICATION_OP_EQUAL_ZERO);
    else                            l->lpVtbl->SetPredication(l, NULL, 0, D3D12_PREDICATION_OP_EQUAL_ZERO);
}

u32 rsx_zpass_condition(ID3D12Device* dev, int ask, u64 fence, u32* feed)
{
    *feed = 0;
    if (z.newest_there) z.report[z.newest].under++;
    if (!ask || z.state <= 0 || z.newest_lost || z.newest_to != z.newest_from + 1u || z.next - z.newest_from >= ZP_QUERIES) return RSX_ZPASS_NONE;
    if (z.cond_state <= 0 && (z.cond_state < 0 || !zp_make_cond(dev))) return RSX_ZPASS_NONE;
    if (!z.newest_fed) *feed = z.cond_fence == fence ? 2u : 1u;
    z.newest_fed = 1; z.cond_fence = fence;
    return (u32)(z.newest_from % ZP_QUERIES);
}

void rsx_zpass_hidden(unsigned long long* known, unsigned long long* hidden) { *known = z.known; *hidden = z.hidden; }

void rsx_zpass_collect(u64 done)
{
    while (z.r_n && z.report[z.r_first].fence <= done) {
        const u32 r = z.r_first;
        z.r_first = (r + 1u) % ZP_REPORTS; z.r_n--;
        if (z.newest_there && z.newest == r) z.newest_there = 0;
        if (z.report[r].lost) continue;                         /* a part is missing: the number before stays */
        double sum = 0.0;
        for (u64 q = z.report[r].from; q < z.report[r].to; q++) {
            const u32 at = (u32)(q % ZP_QUERIES), s = z.scale4[at] & 255u, a = z.scale4[at] >> 8;
            sum += (double)z.count[at] * 16.0 / (double)(s * s) * (a ? 160.0 / (double)a : 1.0);
        }
        u32 v = sum < 4294967295.0 ? (u32)(sum + 0.5) : 0xFFFFFFFFu;
        if (!v && sum > 0.0) v = 1u;                            /* a sliver at 3x is still something */
        if (z.report[r].to > z.report[r].from) { z.known += z.report[r].under; if (!v) z.hidden += z.report[r].under; }
        if (z.report[r].slot) *z.report[r].slot = v;
        if (z.report[r].ea) { const u32 k = (z.report[r].ea >> 4) % ZP_MAIN; z.main[k].ea = z.report[r].ea; z.main[k].value = v; }
    }
}

u32 rsx_zpass_report(volatile u32* slot, u32 ea, u64 fence, u64 done, u32 clears)
{
    zp_begin_count(clears);
    rsx_zpass_collect(done);
    z.newest_from = z.from; z.newest_to = z.next; z.newest_lost = z.lost; z.newest_there = z.newest_fed = 0;
    if (z.r_n < ZP_REPORTS) {
        const u32 r = (z.r_first + z.r_n++) % ZP_REPORTS;
        z.report[r].from = z.from; z.report[r].to = z.next; z.report[r].lost = z.lost;
        z.report[r].fence = fence; z.report[r].slot = slot; z.report[r].ea = ea;
        z.report[r].under = 0; z.newest = r; z.newest_there = 1;
    }
    if (slot) return *slot;
    const u32 k = (ea >> 4) % ZP_MAIN;
    return ea && z.main[k].ea == ea ? z.main[k].value : 0u;
}

void rsx_zpass_shutdown(void)
{
    if (z.back) { z.back->lpVtbl->Unmap(z.back, 0, NULL); z.back->lpVtbl->Release(z.back); }
    if (z.cond) z.cond->lpVtbl->Release(z.cond);
    if (z.heap) z.heap->lpVtbl->Release(z.heap);
    ZeroMemory(&z, sizeof z);
}

#else
u32  rsx_zpass_draw(struct ID3D12Device* d, u32 s, u64 f, u64 dn, u32 c) { (void)d; (void)s; (void)f; (void)dn; (void)c; return RSX_ZPASS_NONE; }
int  rsx_zpass_unresolved(u32* at, u32* n) { (void)at; (void)n; return 0; }
void rsx_zpass_record(struct ID3D12GraphicsCommandList* l, u32 w, u32 at, u32 n) { (void)l; (void)w; (void)at; (void)n; }
u32  rsx_zpass_report(volatile u32* s, u32 ea, u64 f, u64 d, u32 c) { (void)s; (void)ea; (void)f; (void)d; (void)c; return 0u; }
u32  rsx_zpass_condition(struct ID3D12Device* d, int a, u64 v, u32* f) { (void)d; (void)a; (void)v; *f = 0; return RSX_ZPASS_NONE; }
void rsx_zpass_hidden(unsigned long long* k, unsigned long long* h) { *k = *h = 0; }
void rsx_zpass_collect(u64 d) { (void)d; }
void rsx_zpass_shutdown(void) {}
#endif

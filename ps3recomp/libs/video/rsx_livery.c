// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs: which car wears which design, and the designs on the card.
 * For the title: rsx_livery.h. For the renderer: rsx_livery_draw.h. The mark in a car's picture: livery_tag.h.
 *
 * Who touches what:
 *   the marked cars (g_livery_car) and the names of designs (s_name): written under s_lock, which is held for a few lines of table and never while bytes are copied, hashed or read from a
 *     file. The render thread only TRIES it (taken: next frame); _state and the hash of a picture do without it.
 *   a place on the card (s_spot, 24 of them) belongs to one thread at a time, `phase` hands it on:   FREE -worker-> FILLING -worker-> FILLED -render thread-> SHOWN -render thread-> GOING -worker-> FREE
 *   jobs: a list without a lock (s_in), emptied by the one worker.
 * So a design comes in without the render thread: the worker reads the file, makes the two pictures and fills them through a copy queue of its own, 8 MB at a time; when the card has them, the
 * render thread writes three descriptors between two frames. And it goes the same way: the render thread notes the last fence value that can still use it, the worker waits for that and frees.
 */
#define _CRT_SECURE_NO_WARNINGS
#include "rsx_livery.h"

#if !defined(_WIN32)
void rsx_live_draw_livery_load(u32 design, const char* colour_dds, const char* finish_dds, const float params[16]) { (void)design; (void)colour_dds; (void)finish_dds; (void)params; }
void rsx_live_draw_livery_load_mem(u32 design, u32 w, u32 fw, u32 sheets, const void* colour, u32 colour_len, const void* finish, u32 finish_len, const float params[16]) { (void)design; (void)w; (void)fw; (void)sheets; (void)colour; (void)colour_len; (void)finish; (void)finish_len; (void)params; }
int  rsx_live_draw_livery_state(u32 design) { (void)design; return 0; }
u32  rsx_live_draw_livery_stamp(u8* pic, u32 bytes, int player, int type, u32 design) { (void)pic; (void)bytes; (void)player; (void)type; (void)design; return 0; }
void rsx_live_draw_livery_bind(int player, int type, u32 design) { (void)player; (void)type; (void)design; }
void rsx_live_draw_livery_drop(u32 design) { (void)design; }
#else

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "rsx_livery_draw.h"
#include "livery_tag.h"
#include "ps3emu/log_first.h"

enum { NAMES = 64, HEAD = 148 /* of a DDS file with its DX10 part */, STAGE = 8 << 20, BOUNCE = 1 << 20, TEST_DESIGN = 0x7FFFFFFF };
enum { LOADING = 1, READY = 2, E_NOFILE = -1, E_BADFILE = -2, E_CARD = -3 };      /* what _state answers */
enum { FREE, FILLING, FILLED, SHOWN, GOING };
_Static_assert((int)LIVERY_TEST_MARK == (int)LIVERY_CARS, "the test's mark is the first number no car can have");

typedef struct livery_job {
    struct livery_job* next;
    LONG64 word;                                 /* its name's word while it loads: another word there = dropped meanwhile */
    u32 name, w, fw, sheets, more;               /* more: sheets of the finish file, three times as many when pearl and colour shift have their colours in it */
    const char* path[2]; const u8* bits[2];      /* colour, finish: files, or bytes behind this block */
    float params[16];
} livery_job;
typedef struct {
    volatile LONG phase;
    LONG64 word; u32 name, sheets, more;
    ID3D12Resource* tex[2];
    u64 last;                                    /* GOING: the fence value after which nothing on the card uses it */
    float params[16];
} livery_spot;

int rsx_livery_live, rsx_livery_test;
static SRWLOCK s_lock = SRWLOCK_INIT;
static volatile LONG64 s_name[NAMES];            /* design << 32 | how manieth load << 16 | state, 0 = free: one word, so that _state asks without a lock */
static u32 s_serial;
static volatile LONG s_gen, s_stop;              /* s_gen: something the render thread has to look at */
static livery_spot s_spot[LIVERY_PLACES];
static livery_job* volatile s_in;
static HANDLE s_wake, s_thread;
static INIT_ONCE s_once = INIT_ONCE_STATIC_INIT;
static ID3D12Device* volatile s_dev; static ID3D12Fence* s_fence;
static ID3D12Resource* s_room; static volatile LONG s_room_is;      /* FREE -worker-> FILLED (or GOING: there is none) -render thread-> SHOWN */
/* the render thread's */
static livery_slot_fn s_slot; static LONG s_seen; static u8 s_view[LIVERY_CARS + 1];      /* number in a picture -> place + 1, 0 = factory paint */
/* the worker's */
static struct { ID3D12CommandQueue* queue; ID3D12CommandAllocator* alloc; ID3D12GraphicsCommandList* list; ID3D12Fence* fence; HANDLE done; ID3D12Resource* stage; u8* map; u8* bounce; u64 value; u32 used; } w_;

static int livery_on(void)
{
    static int v = -1; if (v < 0) { const char* e = getenv("LD_LIVERY"); v = !(e && e[0] == '0'); } return v;
}
static LONG64 word_of(u32 design, u32 serial, int state) { return (LONG64)((u64)design << 32 | (u64)(serial & 0xFFFFu) << 16 | (u16)state); }
static u32 design_of(LONG64 w) { return (u32)((u64)w >> 32); }
static int state_of(LONG64 w) { return (s16)(u16)w; }
static int same_load(LONG64 a, LONG64 b) { return !((u64)(a ^ b) >> 16); }
static void state_set(u32 name, LONG64 loading, int state) { InterlockedCompareExchange64(&s_name[name], (loading & ~(LONG64)0xFFFF) | (u16)state, loading); }      /* only if it is still that load */
static double ms(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart * 1e3 / (double)f.QuadPart; }

static u32 levels(u32 w) { u32 n = 1; while (w >>= 1) n++; return n; }
static u32 side_ok(u32 w) { return w >= 64u && w <= 4096u && !(w & (w - 1u)); }
static u32 sheet_bytes(u32 w) { u32 n = 0; for (;; w >>= 1) { const u32 b = (w + 3u) / 4u; n += b * b * 16u; if (w == 1u) return n; } }      /* one sheet with all its mips, BC7 */

/* ---- the worker: files and bytes -> pictures on the card -------------------------------------------------------------------------------------------------------------------------- */
typedef struct { HANDLE file; const u8* at; } livery_src;
static int src_take(livery_src* s, u8* to, size_t n)
{
    if (s->at) { memcpy(to, s->at, n); s->at += n; return 1; }
    while (n) {
        const DWORD want = n < BOUNCE ? (DWORD)n : BOUNCE; DWORD got = 0;
        if (!ReadFile(s->file, w_.bounce, want, &got, NULL) || got != want) return 0;
        memcpy(to, w_.bounce, want); to += want; n -= want;
    }
    return 1;
}
static int src_open(livery_src* s, const char* path, u32* w, u32* sheets)
{
    u32 h[HEAD / 4]; DWORD got = 0; LARGE_INTEGER size;
    s->at = NULL; s->file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (s->file == INVALID_HANDLE_VALUE) return E_NOFILE;
    if (!ReadFile(s->file, h, HEAD, &got, NULL) || got != HEAD || !GetFileSizeEx(s->file, &size)) return E_BADFILE;
    *w = h[4]; *sheets = h[35];
    if (memcmp(h, "DDS ", 4) || h[1] != 124u || memcmp(h + 21, "DX10", 4) || h[32] < (u32)DXGI_FORMAT_BC7_TYPELESS || h[32] > (u32)DXGI_FORMAT_BC7_UNORM_SRGB || h[33] != 3u ||
        !side_ok(h[4]) || h[3] != h[4] || h[7] != levels(h[4]) || (*sheets != 1u && *sheets != 2u && *sheets != 3u && *sheets != 6u) || (u64)size.QuadPart != HEAD + (u64)sheet_bytes(h[4]) * *sheets) return E_BADFILE;
    return 0;
}
static int copy_ready(void)      /* once, at the first design */
{
    if (w_.map && w_.list) return 1;
    D3D12_COMMAND_QUEUE_DESC q = {0}; q.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = STAGE; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_RANGE none = {0, 0};
    if (!w_.done) w_.done = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!w_.bounce) w_.bounce = (u8*)malloc(BOUNCE);
    if (!w_.done || !w_.bounce) return 0;
    if (!w_.queue && FAILED(ID3D12Device_CreateCommandQueue(s_dev, &q, &IID_ID3D12CommandQueue, (void**)&w_.queue))) return 0;
    if (!w_.alloc && FAILED(ID3D12Device_CreateCommandAllocator(s_dev, D3D12_COMMAND_LIST_TYPE_COPY, &IID_ID3D12CommandAllocator, (void**)&w_.alloc))) return 0;
    if (!w_.list && FAILED(ID3D12Device_CreateCommandList(s_dev, 0, D3D12_COMMAND_LIST_TYPE_COPY, w_.alloc, NULL, &IID_ID3D12GraphicsCommandList, (void**)&w_.list))) return 0;
    ID3D12CommandQueue_SetName(w_.queue, L"paint-queue"); ID3D12GraphicsCommandList_SetName(w_.list, L"paint-list");      /* for the record of a card that went away */
    if (!w_.fence && FAILED(ID3D12Device_CreateFence(s_dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&w_.fence))) return 0;
    if (!w_.stage && FAILED(ID3D12Device_CreateCommittedResource(s_dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void**)&w_.stage))) return 0;
    return w_.map || (SUCCEEDED(ID3D12Resource_Map(w_.stage, 0, &none, (void**)&w_.map)) && w_.map);
}
static volatile u64 s_back;
void rsx_livery_say_queue(void)      /* for the log of a card that went away */
{
    if (w_.queue) fprintf(stderr, "[queue] copy queue of the designs: %llu asked for last, %llu came back\n", (unsigned long long)w_.value, (unsigned long long)s_back);
    else fprintf(stderr, "[queue] copy queue of the designs: never used\n");
}
static int copy_send(void)      /* what is recorded, and wait for it: this thread has nothing else to do */
{
    ID3D12CommandList* l[1] = { (ID3D12CommandList*)w_.list }; const u64 v = ++w_.value;
    if (FAILED(ID3D12GraphicsCommandList_Close(w_.list))) {      /* of no more use, and nothing in it runs: copy_ready makes another one for the next design */
        ID3D12GraphicsCommandList_Release(w_.list); ID3D12CommandAllocator_Release(w_.alloc); w_.list = NULL; w_.alloc = NULL; w_.used = 0; return 0;
    }
    ID3D12CommandQueue_ExecuteCommandLists(w_.queue, 1, l);
    if (FAILED(ID3D12CommandQueue_Signal(w_.queue, w_.fence, v))) return 0;
    while (ID3D12Fence_GetCompletedValue(w_.fence) < v) {      /* a lost device answers with the largest number there is */
        if (SUCCEEDED(ID3D12Fence_SetEventOnCompletion(w_.fence, v, w_.done))) WaitForSingleObject(w_.done, 1000); else Sleep(1);      /* not back before: the caller frees what is copied into */
    }
    if (ID3D12Fence_GetCompletedValue(w_.fence) == ~(u64)0) return 0;
    s_back = v;
    w_.used = 0;
    return SUCCEEDED(ID3D12CommandAllocator_Reset(w_.alloc)) && SUCCEEDED(ID3D12GraphicsCommandList_Reset(w_.list, w_.alloc, NULL));
}
static int make(ID3D12Resource** out, livery_src* s, u32 w, u32 sheets)      /* 0, or why not */
{
    const u32 n_mips = levels(w);
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = w; d.DepthOrArraySize = (UINT16)sheets; d.MipLevels = (UINT16)n_mips; d.Format = DXGI_FORMAT_BC7_TYPELESS; d.SampleDesc.Count = 1;
    if (FAILED(ID3D12Device_CreateCommittedResource(s_dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, NULL, &IID_ID3D12Resource, (void**)out))) { *out = NULL; return E_CARD; }
    for (u32 sheet = 0; sheet < sheets; sheet++) for (u32 m = 0; m < n_mips; m++) {
        const u32 side = w >> m ? w >> m : 1u, blocks = (side + 3u) / 4u, row = blocks * 16u, pitch = (row + 255u) & ~255u;
        for (u32 y = 0; y < blocks; ) {
            const u32 at = (w_.used + 511u) & ~511u; u32 rows = at < STAGE ? (STAGE - at) / pitch : 0u;
            if (!rows) { if (!copy_send()) return E_CARD; continue; }
            if (rows > blocks - y) rows = blocks - y;
            if (row == pitch) { if (!src_take(s, w_.map + at, (size_t)rows * row)) return E_BADFILE; }
            else for (u32 k = 0; k < rows; k++) if (!src_take(s, w_.map + at + (size_t)k * pitch, row)) return E_BADFILE;
            D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0};
            from.pResource = w_.stage; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint.Offset = at; from.PlacedFootprint.Footprint.Format = DXGI_FORMAT_BC7_TYPELESS;
            from.PlacedFootprint.Footprint.Width = blocks * 4u; from.PlacedFootprint.Footprint.Height = rows * 4u; from.PlacedFootprint.Footprint.Depth = 1; from.PlacedFootprint.Footprint.RowPitch = pitch;
            to.pResource = *out; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = m + sheet * n_mips;
            ID3D12GraphicsCommandList_CopyTextureRegion(w_.list, &to, 0, y * 4u, 0, &from, NULL);
            w_.used = at + rows * pitch; y += rows;
        }
    }
    return 0;
}
/* The room that a car in the menus mirrors, once, with the first design. The title has none: its garage gives the paint two flat pictures of a sky and a road, and nothing can be chrome with those.
 * Dark, a big soft light above, two long strips at the sides, a warm one in front; z up, as the title's world. */
static float soft(float x, float a, float b, float e)
{
    float s = (x - a) / e + .5f, t = (x - b) / e + .5f; s = s < 0.f ? 0.f : s > 1.f ? 1.f : s; t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    return s * s * (3.f - 2.f * s) * (1.f - t * t * (3.f - 2.f * t));
}
static void room_texel(const float d[3], float o[3])
{
    const float up = d[2], ax = fabsf(d[0]), base = .012f + .03f * (up > 0.f ? up : 0.f) + .02f * expf(-fabsf(up) * 14.f); float top = 0.f, side = 0.f, front = 0.f;
    if (up > .05f) top = soft(d[0] / up, -.55f, .55f, .25f) * soft(d[1] / up, -1.6f, 1.6f, .4f);
    if (ax > .3f) side = soft(d[1] / ax, -2.2f, 2.2f, .3f) * soft(d[2] / ax, .22f, .42f, .08f);
    if (d[1] < -.3f) front = soft(d[0] / -d[1], -.9f, .9f, .3f) * soft(d[2] / -d[1], .15f, .4f, .12f);
    o[0] = base + top * .95f + side * .75f + front * .55f; o[1] = base + top * .97f + side * .80f + front * .42f; o[2] = base * 1.15f + top + side * .90f + front * .28f;
}
static void room_make(void)
{
    enum { S = 256, M = 9 };
    if (s_room_is != FREE) return;
    float* const a = (float*)malloc((size_t)S * S * 3 * sizeof(float)); D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = d.Height = S; d.DepthOrArraySize = 6; d.MipLevels = M; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
    int good = a && (!w_.used || copy_send()) && SUCCEEDED(ID3D12Device_CreateCommittedResource(s_dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, NULL, &IID_ID3D12Resource, (void**)&s_room));
    for (u32 c = 0; c < 6u && good; c++) for (u32 m = 0, s = S; m < M; m++, s >>= 1) {
        if (!m) for (u32 y = 0; y < S; y++) for (u32 x = 0; x < S; x++) {
            const float u = ((float)x + .5f) * 2.f / S - 1.f, v = ((float)y + .5f) * 2.f / S - 1.f, n = 1.f / sqrtf(1.f + u * u + v * v);
            const float all_[6][3] = { { 1, -v, -u }, { -1, -v, u }, { u, 1, v }, { u, -1, -v }, { u, -v, 1 }, { -u, -v, -1 } }, dir[3] = { all_[c][0] * n, all_[c][1] * n, all_[c][2] * n };
            room_texel(dir, a + (y * S + x) * 3u);
        }
        else for (u32 y = 0; y < s; y++) for (u32 x = 0; x < s; x++) for (u32 k = 0; k < 3u; k++) {      /* in place: a texel is written after the four it is made of */
            const float* const q = a + (2u * y * 2u * s + 2u * x) * 3u + k; a[(y * s + x) * 3u + k] = (q[0] + q[3] + q[6u * s] + q[6u * s + 3u]) * .25f;
        }
        const u32 at = (w_.used + 511u) & ~511u, pitch = (s * 4u + 255u) & ~255u;      /* 2.2 MB in all: STAGE has room */
        for (u32 y = 0; y < s; y++) for (u32 x = 0; x < s; x++) {
            u8* const o = w_.map + at + y * pitch + x * 4u;
            for (u32 k = 0; k < 3u; k++) { float v = a[(y * s + x) * 3u + k]; v = v > 1.f ? 1.f : v; o[k] = (u8)((v > .0031308f ? 1.055f * powf(v, 1.f / 2.4f) - .055f : v * 12.92f) * 255.f + .5f); }
            o[3] = 255;
        }
        D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0};
        from.pResource = w_.stage; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint.Offset = at; from.PlacedFootprint.Footprint.Format = d.Format;
        from.PlacedFootprint.Footprint.Width = from.PlacedFootprint.Footprint.Height = s; from.PlacedFootprint.Footprint.Depth = 1; from.PlacedFootprint.Footprint.RowPitch = pitch;
        to.pResource = s_room; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = m + c * M;
        ID3D12GraphicsCommandList_CopyTextureRegion(w_.list, &to, 0, 0, 0, &from, NULL); w_.used = at + s * pitch;
    }
    good = good && copy_send(); free(a);
    if (!good) fprintf(stderr, "[livery] no room to mirror for the menus: designs show without their finish there\n");
    InterlockedExchange(&s_room_is, good ? FILLED : GOING); InterlockedIncrement(&s_gen);
}
static void spot_empty(livery_spot* p)
{
    for (int k = 0; k < 2; k++) { if (p->tex[k]) ID3D12Resource_Release(p->tex[k]); p->tex[k] = NULL; }
    InterlockedExchange(&p->phase, FREE);
}
static void bring(livery_job* j, livery_spot* p)
{
    const double t0 = ms(); int err = 0, k; u32 w[2] = { j->w, j->fw }, sheets[2] = { j->sheets, j->more };
    InterlockedExchange(&p->phase, FILLING);
    if (!copy_ready()) err = E_CARD; else room_make();
    for (k = 0; k < 2 && !err; k++) {
        livery_src s = { INVALID_HANDLE_VALUE, j->bits[k] };
        if (j->path[k]) err = src_open(&s, j->path[k], &w[k], &sheets[k]);
        if (!err && (k ? sheets[1] != sheets[0] && sheets[1] != 3u * sheets[0] : sheets[0] > 2u)) err = E_BADFILE;
        if (!err) err = make(&p->tex[k], &s, w[k], sheets[k]);
        if (s.file != INVALID_HANDLE_VALUE) CloseHandle(s.file);
        if (err) break;
    }
    if (!err && !copy_send()) err = E_CARD;
    if (err) {
        if (w_.used) copy_send();      /* copies into it that are recorded already: they run before it is freed */
        spot_empty(p); state_set(j->name, j->word, err);
        fprintf(stderr, "[livery] design %u: %s%s; the factory paint stays\n", design_of(j->word), k < 2 && j->path[k] ? j->path[k] : k ? "finish" : "colour",
                err == E_NOFILE ? " cannot be opened" : err == E_BADFILE ? " is not two BC7 sheets with all their mips" : ": the card would not take it");
        return;
    }
    p->word = j->word; p->name = j->name; p->sheets = sheets[0]; p->more = sheets[1]; memcpy(p->params, j->params, sizeof p->params);
    if (p->params[9] > 1.0f && p->more != 3u * p->sheets) p->params[9] = 1.0f;      /* colours in sheets that are not there: the two in the numbers, everywhere */
    InterlockedExchange(&p->phase, FILLED); InterlockedIncrement(&s_gen);      /* the render thread takes it from here */
    static int said; if (PS3_LOG_FIRST(said, 200))
        fprintf(stderr, "[livery] design %u: %ux%u, finish %ux%u, %u sheets, %.1f MB on the card in %.0f ms\n", design_of(j->word), w[0], w[0], w[1], w[1], sheets[0],
                ((double)sheet_bytes(w[0]) * sheets[0] + (double)sheet_bytes(w[1]) * sheets[1]) / 1048576.0, ms() - t0);
}
static DWORD WINAPI worker(LPVOID unused)
{
    livery_job *first = NULL, **tail = &first; int told = 0; (void)unused;
    while (!s_stop) {
        livery_job *in = (livery_job*)InterlockedExchangePointer((PVOID volatile*)&s_in, NULL), *order = NULL;
        while (in) { livery_job* const n = in->next; in->next = order; order = in; in = n; }      /* the newest was first */
        *tail = order; while (*tail) tail = &(*tail)->next;
        livery_spot* room = NULL; u64 next = 0; const u64 done = s_fence ? ID3D12Fence_GetCompletedValue(s_fence) : 0;
        for (u32 i = 0; i < LIVERY_PLACES; i++) {
            livery_spot* const p = &s_spot[i]; const LONG phase = ReadAcquire(&p->phase);
            if (phase == GOING && p->last > done) { if (!next || p->last < next) next = p->last; continue; }
            if (phase == GOING) spot_empty(p);
            if (!room && (phase == GOING || phase == FREE)) room = p;
        }
        const int gone = first && !same_load(ReadAcquire64(&s_name[first->name]), first->word);      /* dropped while it waited */
        if (gone || (first && room && s_dev)) {
            livery_job* const j = first; first = j->next; if (!first) tail = &first;
            if (!gone) bring(j, room);
            free(j); told = 0; continue;
        }
        if (first && s_dev && !told) { told = 1; fprintf(stderr, "[livery] design %u waits: %u designs are on the card\n", design_of(first->word), (u32)LIVERY_PLACES); }
        if (next) ID3D12Fence_SetEventOnCompletion(s_fence, next, s_wake);
        WaitForSingleObject(s_wake, INFINITE);
    }
    while (first) { livery_job* const n = first->next; free(first); first = n; }
    return 0;
}
static BOOL CALLBACK worker_start(PINIT_ONCE o, PVOID a, PVOID* c)
{
    (void)o; (void)a; (void)c;
    if (!(s_wake = CreateEventA(NULL, FALSE, FALSE, NULL))) return FALSE;
    s_thread = CreateThread(NULL, 256u << 10, worker, NULL, 0, NULL);
    if (!s_thread) { CloseHandle(s_wake); s_wake = NULL; return FALSE; }
    SetThreadPriority(s_thread, THREAD_PRIORITY_BELOW_NORMAL); SetThreadDescription(s_thread, L"rsx-livery");
    return TRUE;
}
static void worker_wake(void) { if (InitOnceExecuteOnce(&s_once, worker_start, NULL, NULL)) SetEvent(s_wake); }

/* ---- the title's side: any thread ------------------------------------------------------------------------------------------------------------------------------------------------- */
static void job_put(livery_job* j, u32 design, int state)      /* state: LOADING, or why it cannot even start (then j may be NULL) */
{
    u32 at = NAMES, i;
    AcquireSRWLockExclusive(&s_lock);
    for (i = 0; i < NAMES && at == NAMES; i++) if (s_name[i] && design_of(s_name[i]) == design) at = i;
    const int here = at < NAMES && state_of(s_name[at]) > 0;                           /* on its way or on the card: once is enough */
    for (i = 0; i < NAMES && at == NAMES; i++) if (!s_name[i]) at = i;
    for (i = 0; i < NAMES && at == NAMES; i++) if (state_of(s_name[i]) < 0) at = i;      /* one that failed gives its name away */
    if (!here && at < NAMES) { const LONG64 w = word_of(design, ++s_serial, state); if (j) { j->name = at; j->word = w; } InterlockedExchange64(&s_name[at], w); }
    ReleaseSRWLockExclusive(&s_lock);
    if (!here && at == NAMES) fprintf(stderr, "[livery] design %u: %u others are named already; the factory paint stays\n", design, (u32)NAMES);
    if (here || at == NAMES || state != LOADING) { free(j); return; }
    do j->next = s_in; while (InterlockedCompareExchangePointer((PVOID volatile*)&s_in, j, j->next) != j->next);
    worker_wake();
}
void rsx_live_draw_livery_load(u32 design, const char* colour_dds, const char* finish_dds, const float params[16])
{
    if (!design || !colour_dds || !finish_dds || !livery_on()) return;
    const size_t a = strlen(colour_dds) + 1u, b = strlen(finish_dds) + 1u; livery_job* const j = (livery_job*)calloc(1, sizeof *j + a + b); char* const t = (char*)(j + 1);
    if (!j) { job_put(NULL, design, E_CARD); return; }
    memcpy(t, colour_dds, a); memcpy(t + a, finish_dds, b); j->path[0] = t; j->path[1] = t + a;
    if (params) memcpy(j->params, params, sizeof j->params);
    job_put(j, design, LOADING);
}
void rsx_live_draw_livery_load_mem(u32 design, u32 w, u32 fw, u32 sheets, const void* colour, u32 colour_len, const void* finish, u32 finish_len, const float params[16])
{
    if (!design || !livery_on()) return;
    const u32 more = sheets && sheets <= 2u && side_ok(fw) && finish_len == sheet_bytes(fw) * 3u * sheets ? 3u * sheets : sheets;
    if (!colour || !finish || !side_ok(w) || !side_ok(fw) || sheets < 1u || sheets > 2u || colour_len != sheet_bytes(w) * sheets || finish_len != sheet_bytes(fw) * more) {
        fprintf(stderr, "[livery] design %u: %ux%u and %ux%u with %u sheets do not go with %u and %u bytes; the factory paint stays\n", design, w, w, fw, fw, sheets, colour_len, finish_len);
        job_put(NULL, design, E_BADFILE); return;
    }
    livery_job* const j = (livery_job*)malloc(sizeof *j + (size_t)colour_len + finish_len); u8* const t = (u8*)(j + 1);
    if (!j) { job_put(NULL, design, E_CARD); return; }
    memset(j, 0, sizeof *j); memcpy(t, colour, colour_len); memcpy(t + colour_len, finish, finish_len);      /* before anything is locked */
    j->bits[0] = t; j->bits[1] = t + colour_len; j->w = w; j->fw = fw; j->sheets = sheets; j->more = more;
    if (params) memcpy(j->params, params, sizeof j->params);
    job_put(j, design, LOADING);
}
int rsx_live_draw_livery_state(u32 design)
{
    if (design) for (u32 i = 0; i < NAMES; i++) { const LONG64 w = ReadAcquire64(&s_name[i]); if (w && design_of(w) == design) return state_of(w); }
    return 0;
}
void rsx_live_draw_livery_drop(u32 design)
{
    if (!design) return;
    AcquireSRWLockExclusive(&s_lock);
    for (u32 i = 0; i < NAMES; i++) if (s_name[i] && design_of(s_name[i]) == design) InterlockedExchange64(&s_name[i], 0);
    ReleaseSRWLockExclusive(&s_lock);
    InterlockedIncrement(&s_gen); if (s_wake) SetEvent(s_wake);      /* one that still waits: its bytes can go */
}
u32 rsx_live_draw_livery_stamp(u8* pic, u32 bytes, int player, int type, u32 design)
{
    if (!pic || (bytes != 0x155570u && bytes != 0x55570u) || !livery_on()) return 0;
    AcquireSRWLockExclusive(&s_lock);
    const u32 id = livery_stamp(pic, bytes, player, type, design);
    ReleaseSRWLockExclusive(&s_lock);
    InterlockedIncrement(&s_gen);
    static int said; if (PS3_LOG_FIRST(said, 64)) fprintf(stderr, "[livery] picture %u: player %d, car %d, %u, design %u\n", id, player, type, bytes == 0x155570u ? 1024u : 512u, design);
    return id;
}
void rsx_live_draw_livery_bind(int player, int type, u32 design)
{
    if (!livery_on()) return;
    AcquireSRWLockExclusive(&s_lock);
    livery_bind(player, type, design);
    ReleaseSRWLockExclusive(&s_lock);
    InterlockedIncrement(&s_gen);
}

/* ---- the renderer's side: the render thread --------------------------------------------------------------------------------------------------------------------------------------- */
void rsx_livery_open(ID3D12Device* dev, ID3D12Fence* fence, livery_slot_fn slot)
{
    if (!livery_on()) { fprintf(stderr, "[livery] LD_LIVERY=0: no designs\n"); return; }
    s_slot = slot; s_fence = fence; InterlockedExchangePointer((PVOID volatile*)&s_dev, dev);
    if (s_wake) SetEvent(s_wake);                      /* a design asked for before the renderer stood */
    const char* const e = getenv("LD_LIVERY_TEST"); const char* const bar = e ? strchr(e, '|') : NULL;
    if (bar) {
        static const float plain[16] = { 1, 1, 900, 1,  0, 0, 0, 0,  .2f };      /* as shadelab's */
        char* const c = _strdup(e); if (!c) return;
        c[bar - e] = 0; rsx_livery_test = 1; rsx_live_draw_livery_load(TEST_DESIGN, c, c + (bar - e) + 1, plain); free(c);
        fprintf(stderr, "[livery] LD_LIVERY_TEST: every car's picture shows this design\n");
    }
}
void rsx_livery_close(void)
{
    if (s_thread) {
        s_stop = 1; SetEvent(s_wake);
        if (WaitForSingleObject(s_thread, 5000) != WAIT_OBJECT_0) return;      /* still in a driver call: its things stay */
        CloseHandle(s_thread); CloseHandle(s_wake); s_thread = s_wake = NULL; s_stop = 0; s_once = (INIT_ONCE)INIT_ONCE_STATIC_INIT;
    }
    for (livery_job *j = (livery_job*)InterlockedExchangePointer((PVOID volatile*)&s_in, NULL), *n; j; j = n) { n = j->next; free(j); }
    for (u32 i = 0; i < LIVERY_PLACES; i++) spot_empty(&s_spot[i]);
    for (u32 i = 0; i < NAMES; i++) InterlockedExchange64(&s_name[i], 0);
    if (s_room) ID3D12Resource_Release(s_room);
    s_room = NULL; s_room_is = FREE;
    if (w_.stage) ID3D12Resource_Release(w_.stage);
    if (w_.list) ID3D12GraphicsCommandList_Release(w_.list);
    if (w_.alloc) ID3D12CommandAllocator_Release(w_.alloc);
    if (w_.fence) ID3D12Fence_Release(w_.fence);
    if (w_.queue) ID3D12CommandQueue_Release(w_.queue);
    if (w_.done) CloseHandle(w_.done);
    free(w_.bounce); memset(&w_, 0, sizeof w_);
    s_dev = NULL; s_fence = NULL; rsx_livery_live = 0; memset(s_view, 0, sizeof s_view);
}
static void views(const livery_spot* p, u32 place)
{
    for (u32 k = 0; k < LIVERY_VIEWS; k++) {
        D3D12_SHADER_RESOURCE_VIEW_DESC v; memset(&v, 0, sizeof v);
        v.Format = DXGI_FORMAT_BC7_UNORM;                /* the title's programs turn sRGB into linear themselves */
        v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (k == 1u) { v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = (UINT)-1; }
        else { v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY; v.Texture2DArray.MipLevels = (UINT)-1; v.Texture2DArray.ArraySize = k ? p->more : p->sheets; }
        ID3D12Device_CreateShaderResourceView(s_dev, p->tex[k >> 1], &v, s_slot(place * LIVERY_VIEWS + k));
    }
}
void rsx_livery_frame(u64 next_fence)
{
    const LONG gen = ReadAcquire(&s_gen);
    if (gen == s_seen || !s_dev) return;
    int wake = 0; u8 of_name[NAMES] = {0};
    if (ReadAcquire(&s_room_is) == FILLED) {
        D3D12_SHADER_RESOURCE_VIEW_DESC v; memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE; v.TextureCube.MipLevels = (UINT)-1;
        ID3D12Device_CreateShaderResourceView(s_dev, s_room, &v, s_slot(LIVERY_SLOTS - 1)); InterlockedExchange(&s_room_is, SHOWN);
    }
    for (u32 i = 0; i < LIVERY_PLACES; i++) {
        livery_spot* const p = &s_spot[i]; const LONG phase = ReadAcquire(&p->phase);
        if (phase != FILLED && phase != SHOWN) continue;
        if (same_load(ReadAcquire64(&s_name[p->name]), p->word)) {
            if (phase == FILLED) { views(p, i); InterlockedExchange(&p->phase, SHOWN); state_set(p->name, p->word, READY); }
            of_name[p->name] = (u8)(i + 1u);
        } else {      /* dropped: this frame's draws are the last that can use it */
            for (u32 id = 0; id <= LIVERY_CARS; id++) if (s_view[id] == i + 1u) s_view[id] = 0;
            p->last = phase == SHOWN ? next_fence : 0; InterlockedExchange(&p->phase, GOING); wake = 1;
        }
    }
    if (TryAcquireSRWLockShared(&s_lock)) {      /* somebody writes the table this very moment: next frame */
        for (u32 id = 1; id <= LIVERY_CARS; id++) {
            const u32 design = rsx_livery_test ? TEST_DESIGN : id < LIVERY_CARS && g_livery_car[id].pic ? g_livery_car[id].design : 0;
            u8 at = 0; if (design) for (u32 n = 0; n < NAMES && !at; n++) if (of_name[n] && design_of(s_name[n]) == design) at = of_name[n];
            s_view[id] = at;
        }
        ReleaseSRWLockShared(&s_lock); s_seen = gen;
    }
    int live = 0; for (u32 id = 1; id <= LIVERY_CARS; id++) live += s_view[id] != 0;
    rsx_livery_live = live;
    if (wake) SetEvent(s_wake);
}
/* Without the lock: what stood under a mark (tail) is in the table before the mark is in the picture, and whoever writes a mark writes the picture: the write watch shows it here again next frame. */
u32 rsx_livery_number(const rsx_dsp_texture* t, const u8* src, u32 bytes)
{
    if ((t->format & 0x9Fu) != 0x88u || t->dimension != 2 || t->cubemap || t->width != t->height || !((t->width == 1024u && bytes == 0x155570u) || (t->width == 512u && bytes == 0x55570u))) return 0;
    return livery_on() ? livery_read(src, bytes) : 0;
}
int rsx_livery_hash(const rsx_dsp_texture* t, const u8* src, u32 bytes, u64* hash)
{
    if (!rsx_livery_number(t, src, bytes)) return 0;
    *hash = livery_hash(src, bytes); return 1;
}
int rsx_livery_tail(const rsx_dsp_texture* t, const u8* src, u32 bytes, u8 tail[32])
{
    const u32 id = rsx_livery_number(t, src, bytes);
    if (id) memcpy(tail, g_livery_car[id].tail, LIVERY_TAG_BYTES);
    return id != 0;
}
int rsx_livery_place(u32 number) { return number <= LIVERY_CARS ? (int)s_view[number] - 1 : -1; }
const float* rsx_livery_params(u32 place) { return s_spot[place].params; }
int rsx_livery_room(void) { return s_room_is == SHOWN; }
#endif

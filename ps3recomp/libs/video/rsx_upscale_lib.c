// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale_lib.c: see rsx_upscale_lib.h. upl_frame and upl_draw run on the render thread, the call itself where the real command list is
 * recorded, everything slow on job_thread. A job never touches an engine that a frame may still use. */
#ifdef _WIN32
#include "rsx_upscale_lib.h"
#include "rsx_upscale.h"

enum { N = 4, REST = 10, GOOD = 120, SLOTS = 8 };
static const up_engine* const g_engine[N] = { NULL, &up_dlss, &up_fsr, &up_xess };
static const char* const g_id[N] = { "", "dlss", "fsr", "xess" };
static const wchar_t* const g_dll[N] = { L"", L"nvngx_dlss.dll", L"amd_fidelityfx_loader_dx12.dll", L"libxess.dll" };
int g_up_verbose;

enum { CAN_ASK, CAN_YES, CAN_NO };
static struct {
    struct { volatile LONG can; char why[96]; int made, stopped_game; volatile LONG again; u32 used; } l[N];      /* made: engine->make has gone through; again: it can, but something went wrong, so choosing it once more is worth a try; used: the last frame that may have called it */
    upl_set run, job; volatile LONG job_done; int job_ok; HANDLE job_thread;
    upl_host h; int looked, good, trying; u32 frame; wchar_t dirs[3][MAX_PATH], data[MAX_PATH]; char card[128]; u32 vendor;
    volatile LONG bad;                                                                       /* failed calls in a row */
    ID3D12QueryHeap* q; ID3D12Resource* back; const u64* ticks; u64 hz; u32 slot; volatile LONG stamped[SLOTS]; float ms;
} S;

int upl_state(int kind, const char** why)
{
    if (why) *why = "";
    if (kind <= 0 || kind >= N) return 1;
    if (S.l[kind].stopped_game) { if (why) *why = kind == UPS_DLSS ? "DLSS stopped the game last time. Switch it OFF and ON to try once more." : "It stopped the game last time. Choose it again to try once more."; return 0; }
    if (S.l[kind].can == CAN_NO) { if (why) *why = S.l[kind].why; return 0; }
    if (S.job_thread && S.job.kind == kind) { if (why) *why = "Starting ..."; return 2; }
    return 1;
}
static void cannot(int k, const char* why) { snprintf(S.l[k].why, sizeof S.l[k].why, "%s", why); InterlockedExchange(&S.l[k].can, CAN_NO); fprintf(stderr, "[upscale] %s cannot: %s\n", g_engine[k]->name, why); }
float upl_ms(void) { return S.ms; }

/* ---- the status file ---- */
static void status_write(int trying)
{
    if (!S.data[0]) return;
    wchar_t p[MAX_PATH], t[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\status.txt", S.data); _snwprintf(t, MAX_PATH, L"%ls\\status.tmp", S.data);
    FILE* f = _wfopen(t, L"wb"); if (!f) return;
    fprintf(f, "card=%s\n", S.card);
    for (int k = 1; k < N; k++) if (S.l[k].can != CAN_ASK) fprintf(f, "%s=%s%s\n", g_id[k], S.l[k].can == CAN_YES ? "yes" : "no ", S.l[k].can == CAN_YES ? "" : S.l[k].why);
    if (trying) fprintf(f, "trying=%s\n", g_id[trying]);
    fclose(f); MoveFileExW(t, p, MOVEFILE_REPLACE_EXISTING);
}
static void status_read(void)
{
    wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\status.txt", S.data);
    char b[1024] = { 0 }; FILE* f = _wfopen(p, L"rb"); if (!f) return;
    b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f);
    const char* t = strstr(b, "trying="); if (!t) return;
    for (int k = 1; k < N; k++) if (!strncmp(t + 7, g_id[k], strlen(g_id[k]))) { S.l[k].stopped_game = 1; fprintf(stderr, "[upscale] %s stopped the game last time: not started by itself\n", g_engine[k]->name); }
}
void upl_chosen(int kind)
{
    if (kind <= 0 || kind >= N) return;
    S.l[kind].stopped_game = 0; if (InterlockedExchange(&S.l[kind].again, 0)) InterlockedExchange(&S.l[kind].can, CAN_YES);
}

static void look(void)
{
    S.looked = 1; { const char* e = getenv("LD_UPSCALE_LOG"); g_up_verbose = e && *e == '1'; }
    /* beside the program, in <ROOT>engine, and where a test says */
    GetModuleFileNameW(NULL, S.dirs[1], MAX_PATH - 1); { wchar_t* e = wcsrchr(S.dirs[1], L'\\'); if (e) *e = 0; }
    GetEnvironmentVariableW(L"LD_UPSCALE_DLLS", S.dirs[0], MAX_PATH - 1);
    wchar_t root[MAX_PATH - 32] = L""; GetEnvironmentVariableW(L"ROOT", root, MAX_PATH - 33); if (!root[0]) wcscpy(root, L"."); { const size_t n = wcslen(root); if (root[n - 1] == L'\\' || root[n - 1] == L'/') root[n - 1] = 0; }
    _snwprintf(S.dirs[2], MAX_PATH, L"%ls\\engine", root);
    wchar_t c[MAX_PATH]; _snwprintf(c, MAX_PATH, L"%ls\\cache", root); CreateDirectoryW(c, NULL); _snwprintf(c, MAX_PATH, L"%ls\\cache\\upscaler", root); CreateDirectoryW(c, NULL);
    if (!GetFullPathNameW(c, MAX_PATH, S.data, NULL)) S.data[0] = 0;
    status_read();
}

/* ---- the slow part ---- */
static IDXGIAdapter1* adapter(void)
{
    LUID id; IDXGIFactory4* f = NULL; IDXGIAdapter1* a = NULL;
    S.h.dev->lpVtbl->GetAdapterLuid(S.h.dev, &id);
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory4, (void**)&f))) return NULL;
    if (FAILED(IDXGIFactory4_EnumAdapterByLuid(f, id, &IID_IDXGIAdapter1, (void**)&a))) a = NULL;
    IDXGIFactory4_Release(f); return a;
}
static int open_engine(int k)
{
    IDXGIAdapter1* a = adapter(); char why[96] = ""; if (!a) { cannot(k, "The graphics card gave no answer."); return 0; }
    DXGI_ADAPTER_DESC1 d; if (SUCCEEDED(IDXGIAdapter1_GetDesc1(a, &d))) { S.vendor = d.VendorId; WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, S.card, sizeof S.card, NULL, NULL); }
    int at = -1; for (int i = 0; i < 3; i++) { wchar_t p[MAX_PATH * 2]; _snwprintf(p, MAX_PATH * 2, L"%ls\\%ls", S.dirs[i], g_dll[k]); if (S.dirs[i][0] && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { at = i; break; } }
    int ok = 0;
    if (k == UPS_DLSS && S.vendor != 0x10DEu) snprintf(why, sizeof why, "Needs an NVIDIA GeForce RTX card.");      /* NVIDIA's part is not even asked on another card */
    else if (at < 0) snprintf(why, sizeof why, "The %s file is missing.", g_engine[k]->name);
    else ok = g_engine[k]->open(S.h.dev, a, S.dirs[at], S.data, why, sizeof why);
    IDXGIAdapter1_Release(a);
    if (ok) InterlockedExchange(&S.l[k].can, CAN_YES); else cannot(k, why);
    status_write(0); return ok;
}
/* K for everything; M for the smallest step on an RTX 40 or newer (NVIDIA's own order; on older cards M takes twice the time). */
static int model_of(const upl_set* s)
{
    if (s->kind != UPS_DLSS) return 0;
    if (s->model) return s->model;
    const char* c = strstr(S.card, "RTX "); const int late = c && !strstr(S.card, "Quadro") && (c[4] >= '4' && c[4] <= '9') && c[5] >= '0' && c[5] <= '9';
    return late ? 13 : 11;      /* M keeps the road and the leaves sharp while driving, K makes them soft at every size (2026-12-30). M costs an RTX 20 or 30 two to three times as much: K there */
}
static int make_engine(void)
{
    const upl_set* s = &S.job; const up_engine* e = g_engine[s->kind]; ID3D12CommandAllocator* a = NULL; ID3D12GraphicsCommandList* l = NULL; ID3D12Fence* f = NULL; int ok = 0;
    if (SUCCEEDED(ID3D12Device_CreateCommandAllocator(S.h.dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&a)) &&
        SUCCEEDED(ID3D12Device_CreateCommandList(S.h.dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, NULL, &IID_ID3D12GraphicsCommandList, (void**)&l)) &&
        SUCCEEDED(ID3D12Device_CreateFence(S.h.dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&f))) {
        ok = e->make(l, s->quality, s->rw, s->rh, s->ow, s->oh, UP_HDR, model_of(s), 0);
        ID3D12GraphicsCommandList_Close(l);
        if (ok) {
            ID3D12CommandList* one = (ID3D12CommandList*)l; ID3D12CommandQueue_ExecuteCommandLists(S.h.queue, 1, &one);
            if (SUCCEEDED(ID3D12CommandQueue_Signal(S.h.queue, f, 1))) for (int i = 0; ID3D12Fence_GetCompletedValue(f) < 1 && i < 20000; i++) Sleep(1);
        }
    }
    if (f) ID3D12Fence_Release(f);
    if (l) ID3D12GraphicsCommandList_Release(l);
    if (a) ID3D12CommandAllocator_Release(a);
    return ok;
}
static DWORD WINAPI job_thread(void* p)
{
    (void)p; const int k = S.job.kind; LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    int ok = 1; const int first = S.l[k].can == CAN_ASK;
    if (S.l[k].made) { g_engine[k]->drop(); S.l[k].made = 0; }
    if (S.job.rw) {                                                                         /* else: only dropped, to give its memory back */
        if (first) ok = open_engine(k);
        if (ok) { ok = make_engine(); if (!ok) { cannot(k, k == UPS_DLSS ? "DLSS did not start at this RESOLUTION." : "It did not start at this size."); InterlockedExchange(&S.l[k].again, 1); } }
        S.l[k].made = ok; QueryPerformanceCounter(&b);
        if (ok) fprintf(stderr, "[upscale] %s %s: %ux%u -> %ux%u made in %.0f ms, model %d, %.0f MB\n", g_engine[k]->name, first ? "opened and" : "is", S.job.rw, S.job.rh, S.job.ow, S.job.oh, (double)(b.QuadPart - a.QuadPart) * 1e3 / (double)f.QuadPart,
                        model_of(&S.job), g_engine[k]->memory ? (double)g_engine[k]->memory() / 1048576.0 : 0.0);
    }
    S.job_ok = ok; InterlockedExchange(&S.job_done, 1); return 0;
}
static void start_job(const upl_set* s) { S.job = *s; S.job_done = 0; S.job_thread = CreateThread(NULL, 0, job_thread, NULL, 0, NULL); if (!S.job_thread && s->rw) cannot(s->kind, "Windows gave no thread for it."); }

static void clock_make(void)
{
    D3D12_QUERY_HEAP_DESC q = { D3D12_QUERY_HEAP_TYPE_TIMESTAMP, SLOTS * 2, 0 }; D3D12_HEAP_PROPERTIES hp = { 0 }; hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC d = { 0 }; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = SLOTS * 16; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(ID3D12CommandQueue_GetTimestampFrequency(S.h.queue, &S.hz)) || FAILED(ID3D12Device_CreateQueryHeap(S.h.dev, &q, &IID_ID3D12QueryHeap, (void**)&S.q))) { S.q = NULL; return; }
    if (FAILED(ID3D12Device_CreateCommittedResource(S.h.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&S.back)) || FAILED(ID3D12Resource_Map(S.back, 0, NULL, (void**)&S.ticks))) { ID3D12QueryHeap_Release(S.q); S.q = NULL; }
}

static int same(const upl_set* a, const upl_set* b) { return !memcmp(a, b, sizeof *a); }
const upl_set* upl_frame(const upl_host* h, u32 frame, const upl_set* want)
{
    S.frame = frame;
    if (!S.looked) { S.h = *h; look(); }
    if (S.job_thread && S.job_done) {
        WaitForSingleObject(S.job_thread, INFINITE); CloseHandle(S.job_thread); S.job_thread = NULL;
        if (S.job.rw && S.job_ok) {
            if (S.run.kind) S.l[S.run.kind].used = frame;
            S.run = S.job; S.l[S.run.kind].used = frame; S.good = 0; S.bad = 0; if (!S.q) clock_make();
            S.trying = 0;                                                                   /* written with the first call, taken back after 120 good frames: a game left in its menus has not been stopped by a library */
        }
    }
    if (S.run.kind) {
        S.l[S.run.kind].used = frame;
        if (S.bad >= 3) { cannot(S.run.kind, S.run.kind == UPS_DLSS ? "DLSS stopped after an error." : "Stopped after an error."); InterlockedExchange(&S.l[S.run.kind].again, 1); S.run.kind = 0; status_write(0); }
        else if (S.good == GOOD) { S.good++; status_write(0); }
    }
    upl_set w = *want; if (w.kind && upl_state(w.kind, NULL) == 0) w.kind = 0;
    if (S.run.kind) {
        if (!w.kind || (w.kind == S.run.kind && !same(&w, &S.run)) || w.ow != S.run.ow || w.oh != S.run.oh) { if (S.trying && S.good < GOOD) status_write(0); S.run.kind = 0; S.ms = 0; }
    }
    if (!S.job_thread) {
        if (w.kind && !same(&w, &S.run)) { if (!S.l[w.kind].made || frame - S.l[w.kind].used > REST) { if (S.l[w.kind].made) h->drain(); start_job(&w); } }
        else for (int k = 1; k < N; k++) if (S.l[k].made && k != S.run.kind && frame - S.l[k].used > REST) { upl_set d = { k, 0, 0, 0, 0, 0, 0 }; h->drain(); start_job(&d); break; }
    }
    return &S.run;
}

/* ---- the call ---- */
typedef struct { up_frame f; const up_engine* e; u32 slot; } call_t;
static void call(ID3D12GraphicsCommandList* l, const void* data)
{
    call_t c; memcpy(&c, data, sizeof c); c.f.list = l;
    if (S.q) ID3D12GraphicsCommandList_EndQuery(l, S.q, D3D12_QUERY_TYPE_TIMESTAMP, c.slot * 2);
    if (c.e->draw(&c.f)) { InterlockedExchange(&S.bad, 0); if (S.good < GOOD) S.good++; } else InterlockedIncrement(&S.bad);
    if (S.q) { ID3D12GraphicsCommandList_EndQuery(l, S.q, D3D12_QUERY_TYPE_TIMESTAMP, c.slot * 2 + 1); ID3D12GraphicsCommandList_ResolveQueryData(l, S.q, D3D12_QUERY_TYPE_TIMESTAMP, c.slot * 2, 2, S.back, c.slot * 16); S.stamped[c.slot] = 1; }
}
void upl_draw(const upl_host* h, const up_frame* f)
{
    if (!S.run.kind) return;
    if (!S.trying) { S.trying = 1; status_write(S.run.kind); }
    S.slot = (S.slot + 1u) % SLOTS;
    if (S.q && S.stamped[S.slot]) { const u64 a = S.ticks[S.slot * 2], b = S.ticks[S.slot * 2 + 1]; if (b > a && b - a < S.hz) { const float m = (float)((double)(b - a) * 1e3 / (double)S.hz); S.ms = S.ms > 0 ? S.ms * 0.9f + m * 0.1f : m; } }      /* of eight frames ago */
    call_t c; memset(&c, 0, sizeof c); c.f = *f; c.e = g_engine[S.run.kind]; c.slot = S.slot; h->call(call, &c, sizeof c);
}
#endif

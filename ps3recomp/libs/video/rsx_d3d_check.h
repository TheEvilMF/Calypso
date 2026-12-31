// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the Direct3D 12 checker (debug layer), for tests only: nothing of this runs without RSX_D3D_DEBUG.
 *
 *   RSX_D3D_DEBUG=1          the debug layer: every call is checked while it is made
 *   RSX_D3D_DEBUG=1,gpu      also on the card: every descriptor, state and buffer access of every shader (very slow)
 *   more words, with commas: guard    (with gpu) an access that is wrong is left out instead of done
 *                            light    (with gpu) resource states only, the shaders' accesses are not checked
 *                            lock     the renderer's calls one at a time behind a lock, as the old switch did (a player's copy does not)
 *                            info     messages of the lowest severity too
 *                            stop     the debugger stops at an error
 * The layer itself (d3d12SDKLayers.dll) belongs to Windows' "Graphics Tools".
 *
 * Every text is printed once (numbers and addresses in it do not make a new one), with the frame, the thread and the chain of
 * calls as places in the program (<exe>+<offset>, to be looked up in the linker's .map); how often each came: every 20 s and at
 * the end, "[d3d-check] sum". Messages from the card come when its list has run, so their chain of calls means nothing.
 */
#ifndef RSX_D3D_CHECK_H
#define RSX_D3D_CHECK_H

#define LD_CK_MAX 512u
static struct {
    int on, gpu, guard, light, info, stop, direct;     /* direct: the layer calls us itself (ID3D12InfoQueue1) */
    CRITICAL_SECTION lock;
    u32 n, lost; ULONGLONG said; char* base;
    struct { u64 key; u32 id, sev, first; unsigned long long times, told; } m[LD_CK_MAX];
} g_ck;

static int ld_ck_word(const char* list, const char* w)
{
    const size_t n = strlen(w);
    for (const char* p = list; p && *p; ) { const char* e = strchr(p, ','); const size_t k = e ? (size_t)(e - p) : strlen(p); if (k == n && !memcmp(p, w, n)) return 1; p = e ? e + 1 : NULL; }
    return 0;
}

static void ld_ck_drain(const char* where);
static void ld_ck_sum(const char* when, int all)
{
    if (!g_ck.on) return;
    EnterCriticalSection(&g_ck.lock);
    unsigned long long total = 0; for (u32 i = 0; i < g_ck.n; i++) total += g_ck.m[i].times;
    fprintf(stderr, "[d3d-check] sum (%s) frame=%u: %u texts, %llu messages, %u texts lost\n", when, g_ld_frames, g_ck.n, total, g_ck.lost);
    for (u32 i = 0; i < g_ck.n; i++)
        if (all || g_ck.m[i].times != g_ck.m[i].told) { fprintf(stderr, "[d3d-check]   #%u id=%u %s: %llu times\n", i, g_ck.m[i].id, ld_d3d_severity_name((D3D12_MESSAGE_SEVERITY)g_ck.m[i].sev), g_ck.m[i].times); g_ck.m[i].told = g_ck.m[i].times; }
    LeaveCriticalSection(&g_ck.lock);
    fflush(stderr);
}

/* what stood in the table of sources a message of the card names: "DescriptorTableStart: [n]" (srv_table keeps the last list for every place of the ring) */
#define LD_CK_TABLES 8192u
static struct { u32 frame, slots[SRV_TABLE_SIZE], tag; u64 pso; } *g_ck_table;

static void ld_ck_note(u32 base, const u32* slots, u32 tag)
{
    if (!g_ck.on) return;
    if (!g_ck_table && !(g_ck_table = calloc(LD_CK_TABLES, sizeof *g_ck_table))) return;
    const u32 k = base / SRV_TABLE_SIZE & (LD_CK_TABLES - 1u);
    g_ck_table[k].frame = g_ld_frames; g_ck_table[k].tag = tag; g_ck_table[k].pso = g_ld_current_pso.key; memcpy(g_ck_table[k].slots, slots, sizeof g_ck_table[k].slots);
}
static void ld_ck_say_table(u32 i, const char* text)
{
    const char* p = strstr(text, "DescriptorTableStart: ["); if (!p || !g_ck_table) return;
    const u32 k = (u32)strtoul(p + 23, NULL, 10) / SRV_TABLE_SIZE & (LD_CK_TABLES - 1u); char b[300]; size_t n = 0; b[0] = 0;
    for (u32 u = 0; u < SRV_TABLE_SIZE && n < sizeof b - 20; u++) {
        const u32 v = g_ck_table[k].slots[u];
        n += (size_t)snprintf(b + n, sizeof b - n, v >= SRV_SURFACE_BASE && v < SRV_ZDEPTH_BASE ? " [%u]=surface%u" : v ? " [%u]=slot%u" : "", u, v >= SRV_SURFACE_BASE && v < SRV_ZDEPTH_BASE ? v - SRV_SURFACE_BASE : v);
    }
    fprintf(stderr, "[d3d-check] #%u table written in frame %u, line %u, last draw key %016llX, holds%s\n", i, g_ck_table[k].frame, g_ck_table[k].tag, (unsigned long long)g_ck_table[k].pso, b);
}

static void ld_ck_message(D3D12_MESSAGE_SEVERITY sev, u32 id, const char* text, const char* where)
{
    if (!text) text = "<no description>";
    u64 h = 1469598103934665603ull ^ id; int num = 0;            /* a run of digits (hex too, when it begins with a digit) counts as one sign */
    for (const char* p = text; *p; p++) {
        const int d = (*p >= '0' && *p <= '9') || (num && ((*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F') || *p == 'x' || *p == 'X'));
        if (d && num) continue;
        num = d; h = (h ^ (u8)(d ? '#' : *p)) * 1099511628211ull;
    }
    EnterCriticalSection(&g_ck.lock);
    u32 i = 0; while (i < g_ck.n && g_ck.m[i].key != h) i++;
    const int fresh = i == g_ck.n;
    if (fresh && g_ck.n < LD_CK_MAX) { g_ck.m[i].key = h; g_ck.m[i].id = id; g_ck.m[i].sev = (u32)sev; g_ck.m[i].first = g_ld_frames; g_ck.n++; }
    if (i < LD_CK_MAX) g_ck.m[i].times++; else g_ck.lost++;
    LeaveCriticalSection(&g_ck.lock);
    if (!fresh) return;
    void* at[40]; const USHORT n = where ? 0 : CaptureStackBackTrace(2, 40, at, NULL); char calls[700]; size_t used = 0; calls[0] = 0;
    const char* base = g_ck.base; const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    for (USHORT k = 0; k < n && used < sizeof calls - 24; k++) { const size_t o = (size_t)((const char*)at[k] - base); if (o < nt->OptionalHeader.SizeOfImage) used += (size_t)snprintf(calls + used, sizeof calls - used, " +0x%zX", o); }
    fprintf(stderr, "[d3d-check] #%u %s id=%u frame=%u thread=%lu%s%s calls%s\n[d3d-check] #%u text: %s\n",
            i, ld_d3d_severity_name(sev), id, g_ld_frames, GetCurrentThreadId(), where ? " where=" : "", where ? where : "", calls, i, text);
    ld_ck_say_table(i, text);
    fflush(stderr);
}
static void __stdcall ld_ck_call(D3D12_MESSAGE_CATEGORY c, D3D12_MESSAGE_SEVERITY sev, D3D12_MESSAGE_ID id, LPCSTR text, void* ctx)
{
    (void)c; (void)ctx;
    if (sev == D3D12_MESSAGE_SEVERITY_MESSAGE || (sev == D3D12_MESSAGE_SEVERITY_INFO && !g_ck.info)) return;
    ld_ck_message(sev, (u32)id, text, NULL);
}

static void ld_ck_enable(void)                     /* before the device is made */
{
    const char* e = getenv("RSX_D3D_DEBUG");
    if (!e || !*e || !strcmp(e, "0")) return;
    g_ck.gpu = ld_ck_word(e, "gpu"); g_ck.guard = ld_ck_word(e, "guard"); g_ck.light = ld_ck_word(e, "light"); g_ck.info = ld_ck_word(e, "info"); g_ck.stop = ld_ck_word(e, "stop");
    ID3D12Debug* d = NULL; HRESULT hr = D3D12GetDebugInterface(&IID_ID3D12Debug, (void**)&d);
    if (FAILED(hr) || !d) { fprintf(stderr, "[d3d-check] the debug layer is not on this PC (hr=0x%08lX)\n", (unsigned long)hr); return; }
    d->lpVtbl->EnableDebugLayer(d);
    ID3D12Debug5* d5 = NULL; ID3D12Debug3* d3 = NULL; int gpu = 0;
    if (SUCCEEDED(d->lpVtbl->QueryInterface(d, &IID_ID3D12Debug5, (void**)&d5)) && d5) { d5->lpVtbl->SetEnableAutoName(d5, TRUE); d5->lpVtbl->Release(d5); }
    if (SUCCEEDED(d->lpVtbl->QueryInterface(d, &IID_ID3D12Debug3, (void**)&d3)) && d3) {
        d3->lpVtbl->SetEnableSynchronizedCommandQueueValidation(d3, TRUE);
        if (g_ck.gpu) { d3->lpVtbl->SetEnableGPUBasedValidation(d3, TRUE); d3->lpVtbl->SetGPUBasedValidationFlags(d3, D3D12_GPU_BASED_VALIDATION_FLAGS_NONE); gpu = 1; }      /* NONE = state tracking stays on */
        d3->lpVtbl->Release(d3);
    }
    d->lpVtbl->Release(d);
    InitializeCriticalSection(&g_ck.lock); g_ck.base = (char*)GetModuleHandleW(NULL); g_ck.on = 1; g_ld_debug_layer_enabled = ld_ck_word(e, "lock");
    fprintf(stderr, "[d3d-check] debug layer on, queues checked against each other, on the card: %s\n", !gpu ? "off" : g_ck.light ? "resource states" : g_ck.guard ? "everything, wrong accesses left out" : "everything");
}

void rsx_live_draw_check_sum(void) { ld_ck_drain("asked"); ld_ck_sum("asked", 1); }      /* for test programs that end without atexit */
static void ld_ck_end(void) { ld_ck_sum("end", 1); }
static void ld_ck_open(void)                       /* the device is there */
{
    if (!g_ck.on || !g.dev) return;
    if (g_ck.gpu) {
        ID3D12DebugDevice1* dd = NULL;
        D3D12_DEBUG_DEVICE_GPU_BASED_VALIDATION_SETTINGS s = { 256, g_ck.light ? D3D12_GPU_BASED_VALIDATION_SHADER_PATCH_MODE_STATE_TRACKING_ONLY : g_ck.guard ? D3D12_GPU_BASED_VALIDATION_SHADER_PATCH_MODE_GUARDED_VALIDATION : D3D12_GPU_BASED_VALIDATION_SHADER_PATCH_MODE_UNGUARDED_VALIDATION, D3D12_GPU_BASED_VALIDATION_PIPELINE_STATE_CREATE_FLAG_NONE };
        HRESULT hr = g.dev->lpVtbl->QueryInterface(g.dev, &IID_ID3D12DebugDevice1, (void**)&dd);
        if (SUCCEEDED(hr) && dd) { hr = dd->lpVtbl->SetDebugParameter(dd, D3D12_DEBUG_DEVICE_PARAMETER_GPU_BASED_VALIDATION_SETTINGS, &s, sizeof s); dd->lpVtbl->Release(dd); }
        fprintf(stderr, "[d3d-check] settings for the card hr=0x%08lX\n", (unsigned long)hr);
    }
    HRESULT hr = g.dev->lpVtbl->QueryInterface(g.dev, &IID_ID3D12InfoQueue, (void**)&g_ld_info_queue);
    if (FAILED(hr) || !g_ld_info_queue) { fprintf(stderr, "[d3d-check] no message queue (hr=0x%08lX)\n", (unsigned long)hr); return; }
    g_ld_info_queue->lpVtbl->ClearStorageFilter(g_ld_info_queue); g_ld_info_queue->lpVtbl->SetMessageCountLimit(g_ld_info_queue, 65536u); g_ld_info_queue->lpVtbl->SetMuteDebugOutput(g_ld_info_queue, TRUE);
    if (g_ck.stop) { g_ld_info_queue->lpVtbl->SetBreakOnSeverity(g_ld_info_queue, D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE); g_ld_info_queue->lpVtbl->SetBreakOnSeverity(g_ld_info_queue, D3D12_MESSAGE_SEVERITY_ERROR, TRUE); }
    ID3D12InfoQueue1* q1 = NULL; DWORD cookie = 0;
    if (SUCCEEDED(g.dev->lpVtbl->QueryInterface(g.dev, &IID_ID3D12InfoQueue1, (void**)&q1)) && q1) {
        g_ck.direct = SUCCEEDED(q1->lpVtbl->RegisterMessageCallback(q1, ld_ck_call, D3D12_MESSAGE_CALLBACK_IGNORE_FILTERS, NULL, &cookie)) && cookie; q1->lpVtbl->Release(q1); }
    fprintf(stderr, "[d3d-check] messages: %s\n", g_ck.direct ? "as they are made" : "collected");
    atexit(ld_ck_end);
}

/* once a frame, and where the renderer waited for the card */
static void ld_ck_drain(const char* where)
{
    if (!g_ck.on || !g_ld_info_queue) return;
    const u64 n = g_ld_info_queue->lpVtbl->GetNumStoredMessages(g_ld_info_queue);
    for (u64 i = 0; !g_ck.direct && i < n; i++) {
        SIZE_T bytes = 0; D3D12_MESSAGE* m;
        if (FAILED(g_ld_info_queue->lpVtbl->GetMessage(g_ld_info_queue, i, NULL, &bytes)) || !bytes || bytes > 1u << 20 || !(m = (D3D12_MESSAGE*)malloc(bytes))) continue;
        if (SUCCEEDED(g_ld_info_queue->lpVtbl->GetMessage(g_ld_info_queue, i, m, &bytes)) && m->Severity <= (g_ck.info ? D3D12_MESSAGE_SEVERITY_INFO : D3D12_MESSAGE_SEVERITY_WARNING)) ld_ck_message(m->Severity, (u32)m->ID, m->pDescription, where);
        free(m);
    }
    if (n) g_ld_info_queue->lpVtbl->ClearStoredMessages(g_ld_info_queue);
    const ULONGLONG now = GetTickCount64();
    if (now - g_ck.said >= 20000) { g_ck.said = now; ld_ck_sum("20 s", 0); }
}
#endif

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The performance display: its setting, its key, its numbers and letters (tm_perf.h). rsx_perf.h draws what is made here.
 *
 * A thread that exists only while the display is on wakes four times a second, reads what the renderer wrote down about its
 * frames, asks Windows for the loads once a second (single calls block for up to 25 ms on a full PC, so never on a thread of
 * the title), finds the display's place beside the HUD and hands the renderer a finished list of small pictures.
 *
 *   TM_PERF=off | fps | lows | full     TM_PERF_CORNER="top right" ...     TM_PERF_KEY=off | F1 ... F10
 *   without them: perfDisplay, perfPlace, perfKey in Calypso.json
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rsx_live_draw.h"
#include "tm_hud.h"
#include "tm_page.h"
#include "tm_pc_options.h"
#include "tm_perf.h"

extern "C" {
int cellPad_key_bound(int vk);
int cellAudio_key_taken(int vk);
extern volatile long g_tm_players_upd;      /* goes on while cars move: stands still in menus, films and while a map loads */
}
using namespace tmhud;

namespace {

/* ---- the numbers ------------------------------------------------------------------------------------------------ */

struct Lock { SRWLOCK& l; explicit Lock(SRWLOCK& x) : l(x) { AcquireSRWLockExclusive(&l); } ~Lock() { ReleaseSRWLockExclusive(&l); } };
constexpr uint32_t RING = 65536;            /* rsx_live_draw_perf_ring */

/* The last minute, out of the renderer's ring: a counter and an exact sum for every 64 us of frame time. */
struct Minute {
    static constexpr int BINS = 1024;       /* up to 65 ms; longer frames share the last one */
    const uint32_t* ring = nullptr; uint32_t tail = 0, head = 0, cnt[BINS] = {}; uint64_t sum[BINS] = {}, total = 0; double floor_us = 0;
    static int bin(uint32_t us) { return (int)std::min<uint32_t>(us >> 6, BINS - 1); }
    uint32_t us(uint32_t i) const { return ring[i % RING] & 0xFFFFFF; }
    void clear() { head = tail = rsx_live_draw_perf_ring(&ring); memset(cnt, 0, sizeof cnt); memset(sum, 0, sizeof sum); total = 0; }
    void take()
    {
        const uint32_t h = rsx_live_draw_perf_ring(&ring); if (h - head > RING / 2) { clear(); return; }
        for (; head != h; head++) { const uint32_t v = us(head); const int b = bin(v); cnt[b]++; sum[b] += v; total += v; }
        while (head - tail > 1 && (total > 60000000 || head - tail > RING - 4096)) { const uint32_t v = us(tail++); const int b = bin(v); cnt[b]--; sum[b] -= v; total -= v; }
    }
    /* 1000 / mean of the slowest hundredth, as tools/spike_census.py; nobody sees a frame for less than one refresh (floor_us). Below 0: too few frames yet */
    double low() const
    {
        uint64_t left = (head - tail) / 100; if (left < 5) return -1; const double want = (double)left; double s = 0;
        for (int b = BINS - 1; b >= 0 && left; b--) if (cnt[b]) { const uint64_t n = std::min<uint64_t>(cnt[b], left); s += std::max((double)sum[b] / cnt[b], floor_us) * (double)n; left -= n; }
        return 1e6 * want / s;
    }
    /* pictures that reached the screen a second, and the mean time of a frame, over the last `secs` */
    double shown(double secs) const { uint64_t t = 0, n = 0; for (uint32_t i = head; i != tail && t < secs * 1e6; ) { i--; t += us(i); n += ring[i % RING] >> 24; } return t ? (double)n * 1e6 / (double)t : -1; }
    double mean_ms(double secs) const { uint64_t t = 0, n = 0; for (uint32_t i = head; i != tail && t < secs * 1e6; n++) t += us(--i); return n ? (double)t / 1000 / (double)n : 0; }
};

/* A question that goes to the graphics driver may hold up the thread that presents while it is answered. When one took over 3 ms it is asked every ten
 * seconds instead of every second, after the third such time not at all in this run: its value is then not known. After `enough` quick
 * answers in a row the slow ones are forgotten: on a healthy PC one in a hundred for the load is slow too, because this thread had to wait for a processor. */
struct Ask {
    const char* what; int enough; int slow = 0, quick = 0, told = 0; ULONGLONG next = 0;
    bool off() const { return slow >= 3; }
    bool due() const { return !off() && GetTickCount64() >= next; }
    void took(double ms)
    {
        if (ms > 3) { slow++; quick = 0; if (off() || told++ < 10) fprintf(stderr, "[perf] the question for %s took %.1f ms: %s\n", what, ms, off() ? "not asked again in this run" : "asked every 10 s until it is quick again"); }
        else if (slow && ++quick >= enough) slow = quick = 0;
        if (slow) next = GetTickCount64() + 10000;
    }
};
Ask s_ask_card{ "the graphics card's load", 1 }, s_ask_temp{ "the graphics card's temperature", 3 }, s_ask_mem{ "the graphics card's memory", 3 };      /* of the whole run; only the helper's thread */

/* Load and memory. Calls of Windows itself: no administrator rights, the same for every maker of graphics cards. Below 0: Windows does not say, the line is left out. */
struct Load {
    double cpu = -1, card = -1, temp = -1, game_gb = -1, card_gb = -1, card_of = -1;
    LUID luid = {}; IDXGIAdapter3* ad = nullptr; D3DKMT_HANDLE h = 0; int node = -1; double hz = 1, cores = 1; LONGLONG t0 = 0, idle0 = 0, t1 = 0, run0 = 0;
    static LONGLONG now() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; }
    static double percent(double x) { return std::clamp(100 * x, 0.0, 100.0); }
    /* Idle time of all processors together in 100 ns: the first field of SystemPerformanceInformation. The structure grows with Windows, a larger buffer is taken by all of them. (GetSystemTimes says the same, but waited up to 1.4 s.) */
    static LONGLONG idle()
    {
        static const auto ask = (NTSTATUS(NTAPI*)(ULONG, PVOID, ULONG, PULONG))GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQuerySystemInformation"); alignas(8) BYTE b[1024]; ULONG n = 0;
        return ask && (ask(2, b, sizeof b, &n) >= 0 || ask(2, b, 312, &n) >= 0) ? *(LONGLONG*)b : 0;
    }
    LONGLONG running() const { D3DKMT_QUERYSTATISTICS q = {}; q.Type = D3DKMT_QUERYSTATISTICS_NODE; q.AdapterLuid = luid; q.QueryNode.NodeId = (ULONG)node; return node >= 0 && D3DKMTQueryStatistics(&q) >= 0 ? q.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart : 0; }
    void open(unsigned long long adapter)      /* the card the game draws on */
    {
        close(); memcpy(&luid, &adapter, sizeof luid); cores = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); LARGE_INTEGER f; QueryPerformanceFrequency(&f); hz = (double)f.QuadPart;
        IDXGIFactory4* fa = nullptr; if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&fa)))) { fa->EnumAdapterByLuid(luid, IID_PPV_ARGS(&ad)); fa->Release(); }
        if (ad) { DXGI_ADAPTER_DESC d = {}; ad->GetDesc(&d); card_of = d.DedicatedVideoMemory >= (1ull << 30) ? (double)d.DedicatedVideoMemory / (1ull << 30) : -1; }      /* graphics inside the processor has no memory of its own */
        D3DKMT_OPENADAPTERFROMLUID o = {}; o.AdapterLuid = luid; if (D3DKMTOpenAdapterFromLuid(&o) >= 0) h = o.hAdapter;
        for (UINT i = 0; h && i < 32 && node < 0; i++) {
            D3DKMT_NODEMETADATA m = {}; m.NodeOrdinalAndAdapterIndex = i; D3DKMT_QUERYADAPTERINFO q = { h, KMTQAITYPE_NODEMETADATA, &m, sizeof m };
            if (D3DKMTQueryAdapterInfo(&q) < 0) break; if (m.NodeData.EngineType == DXGK_ENGINE_TYPE_3D) node = (int)i; }
        read();
    }
    void close() { if (h) { D3DKMT_CLOSEADAPTER c = { h }; D3DKMTCloseAdapter(&c); } if (ad) ad->Release(); *this = Load(); }
    double since(LONGLONG t) const { return (double)(now() - t) * 1000 / hz; }
    void read()      /* the loads are those since the last time; what is not asked this time keeps its value */
    {
        const LONGLONG t = now(), id = idle(); if (t0) cpu = id && idle0 ? percent(1 - (double)(id - idle0) * 1e-7 / ((double)(t - t0) / hz * cores)) : -1; t0 = t; idle0 = id;
        if (s_ask_card.due()) {
            const LONGLONG a = now(), r = running(), u = now(); s_ask_card.took(since(a)); if (t1) card = r && run0 ? percent((double)(r - run0) * 1e-7 / ((double)(u - t1) / hz)) : -1; t1 = u; run0 = r; }
        if (s_ask_temp.due()) {
            D3DKMT_ADAPTER_PERFDATA p = {}; D3DKMT_QUERYADAPTERINFO i = { h, KMTQAITYPE_ADAPTERPERFDATA, &p, sizeof p }; const LONGLONG a = now(); const bool ok = h && D3DKMTQueryAdapterInfo(&i) >= 0; s_ask_temp.took(since(a));
            temp = ok && p.Temperature > 0 && p.Temperature < 1500 ? p.Temperature / 10.0 : -1; }
        if (s_ask_mem.due()) {
            DXGI_QUERY_VIDEO_MEMORY_INFO v = {}; const LONGLONG a = now(); const bool ok = ad && SUCCEEDED(ad->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &v)); s_ask_mem.took(since(a));
            card_gb = ok ? (double)v.CurrentUsage / (1ull << 30) : -1; }
        if (s_ask_card.off()) card = -1; if (s_ask_temp.off()) temp = -1; if (s_ask_mem.off()) card_gb = -1;
        PROCESS_MEMORY_COUNTERS m = {}; game_gb = GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m) ? (double)m.WorkingSetSize / (1ull << 30) : -1;
    }
};

/* What the display says. Below 0: not known. */
struct Values { double fps = -1, low = -1; Load load; int w = 0, h = 0, limit = 0; double target = 60; };      /* limit: what holds the frame rate back, 1 the processor, 2 the card */

/* ---- the letters ------------------------------------------------------------------------------------------------- */

/* All sizes in units of the page; draw.js, perfLine and perfFull, has the same numbers. */
constexpr double CAP = 0.70, CELL = 0.95, GW = 170, GH = 36, GX = 11, GY = 33, FW = 216, FH = 156, FIRST = 80, STEP = 16;
enum { F_LINE, F_HEAD, F_ROW, F_AIM, FACES };                                       /* digits: of the line, of the plate's head, of its rows, of the graph's line */
const struct { float size; DWRITE_FONT_WEIGHT weight; float edge; bool cells; const wchar_t* chars; } k_face[FACES] = {
    { 23, DWRITE_FONT_WEIGHT_BOLD, 1.7f, true, L"0123456789\u2013" }, { 22, DWRITE_FONT_WEIGHT_BOLD, 0, true, L"0123456789\u2013" },
    { 15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, 0, true, L"0123456789%.\u00d7\u00b0CGBOF" }, { 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, 0, false, L"0123456789" } };
enum { W_FPS_LINE, W_LOW_LINE, W_FPS, W_LOW, W_CPU, W_CARD, W_GAME, W_CARD_MEM, W_SIZE, WORDS };
const struct { float size, edge; const wchar_t* s; } k_word[WORDS] = { { 15, 1.7f, L"FPS" }, { 15, 1.7f, L"1% LOW" }, { 15, 0, L"FPS" }, { 15, 0, L"1% LOW" },
    { 15.5f, 0, L"PROCESSOR" }, { 15.5f, 0, L"GRAPHICS CARD" }, { 15.5f, 0, L"GAME MEMORY" }, { 15.5f, 0, L"CARD MEMORY" }, { 15.5f, 0, L"RESOLUTION" } };
enum { P_TOP, P_LEFT, P_RIGHT, P_BOTTOM, P_HOT, PAINTS };                            /* the torn frame of the plate and the stroke under the line that holds the rate back */

/* Every letter, word and stroke once, for one window height: two bytes a pixel, how much of it is letter, how much letter or black edge. */
struct Sheet {
    struct Cell { int u = 0, v = 0, w = 0, h = 0, x = 0, y = 0, adv = 0; };          /* place in the picture; from the pen (strokes: from the plate's corner) to the quad's corner; how far the pen goes on */
    double k = 0; uint32_t number = 0; int w = 0, h = 0, space = 0; std::vector<uint8_t> px; std::vector<Cell> face[FACES]; Cell word[WORDS], paint[PAINTS];
    int at(double units) const { return (int)std::lround(units * k); }
    const Cell& of(int f, wchar_t c) const { const wchar_t* p = wcschr(k_face[f].chars, c); return face[f][p ? p - k_face[f].chars : 0]; }
    bool make(double scale);
};
IDWriteTextLayout* set_line(const wchar_t* s, UINT32 n, float px, DWRITE_FONT_WEIGHT w, float& wide, float& base)
{
    IDWriteTextFormat* f = nullptr; IDWriteTextLayout* l = nullptr;
    if (SUCCEEDED(tm_dw->CreateTextFormat(tm_page_font(tm_dw), nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_SEMI_CONDENSED, px, L"en-us", &f))) {
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); tm_dw->CreateTextLayout(s, n, f, 4096, 4096, &l); f->Release(); }
    DWRITE_TEXT_METRICS m = {}; DWRITE_LINE_METRICS lm = {}; UINT32 lines = 0; if (l) { l->GetMetrics(&m); l->GetLineMetrics(&lm, 1, &lines); }
    wide = m.widthIncludingTrailingWhitespace; base = lm.baseline; return l;
}
bool Sheet::make(double scale)      /* 3 to 30 ms, up to half a second the first time */
{
    k = scale; px.clear(); const float kf = (float)k;
    struct Item { Cell* c; IDWriteTextLayout* l; float x, base, edge; std::function<void(Pen&)> art; }; std::vector<Item> items; bool ok = true;
    const auto letters = [&](Cell& c, const wchar_t* s, UINT32 n, float size, DWRITE_FONT_WEIGHT wt, float edge, int cell) {
        float wide, base; IDWriteTextLayout* const l = set_line(s, n, size * kf, wt, wide, base); if (!l) { ok = false; return; }
        c.adv = cell ? cell : (int)std::ceil(wide); const int pad = (int)std::ceil(edge * k + 0.03 * size * k) + 1, up = (int)std::ceil(0.80 * size * k) + pad;      /* capitals and digits only: hardly any room under the line */
        c.x = -pad; c.y = -up; c.w = c.adv + 2 * pad; c.h = up + (int)std::ceil(0.10 * size * k) + pad; items.push_back({ &c, l, (c.adv - wide) / 2, base, edge * kf, nullptr }); };
    for (int f = 0; f < FACES; f++) {
        const auto& d = k_face[f]; const UINT32 n = (UINT32)wcslen(d.chars); face[f].assign(n, Cell()); float most = 0;
        for (int i = 0; i < 10; i++) { float wide, base; if (IDWriteTextLayout* l = set_line(d.chars + i, 1, d.size * kf, d.weight, wide, base)) { l->Release(); most = std::max(most, wide); } }
        const int cell = d.cells ? std::max(1, (int)std::lround(CELL * most)) : 0;      /* every digit in the middle of one of these: "1" is much narrower than the rest, a changing number would jump */
        for (UINT32 i = 0; i < n; i++) letters(face[f][i], d.chars + i, 1, d.size, d.weight, d.edge, i < 10 || d.chars[i] == L'\u2013' ? cell : 0); }
    for (int i = 0; i < WORDS; i++) letters(word[i], k_word[i].s, (UINT32)wcslen(k_word[i].s), k_word[i].size, DWRITE_FONT_WEIGHT_SEMI_BOLD, k_word[i].edge, 0);
    { float wide, base; if (IDWriteTextLayout* l = set_line(L" ", 1, k_face[F_ROW].size * kf, k_face[F_ROW].weight, wide, base)) l->Release(); space = (int)std::lround(wide); }
    const auto art = [&](int i, double x0, double y0, double x1, double y1, std::function<void(Pen&)> f) {
        Cell& c = paint[i]; c.x = (int)std::floor(x0 * k); c.y = (int)std::floor(y0 * k); c.w = (int)std::ceil(x1 * k) - c.x; c.h = (int)std::ceil(y1 * k) - c.y; items.push_back({ &c, nullptr, 0, 0, 0, std::move(f) }); };
    const float W = (float)FW, H = (float)FH;
    art(P_TOP, -4, 23, FW + 4, 31, [=](Pen& p) { p.torn(0, 27, W, 27, 1.9f, 5, 0xFFFFFF); }); art(P_BOTTOM, -4, FH - 5, FW + 4, FH + 3, [=](Pen& p) { p.torn(W, H - 1, 0, H - 1, 1.9f, 37, 0xFFFFFF); });
    art(P_HOT, 2, -11, FW - 2, 11, [=](Pen& p) { p.stroke(5, W - 5, 0, 15.5f, 0xFFFFFF, 1, 91, 0.6f); });
    art(P_LEFT, -3, 23, 5, FH + 4, [=](Pen& p) { p.torn(1, H, 1, 27, 1.9f, 11, 0xFFFFFF); }); art(P_RIGHT, FW - 5, 23, FW + 3, FH + 4, [=](Pen& p) { p.torn(W - 1, 27, W - 1, H, 1.9f, 23, 0xFFFFFF); });

    int x = 1, y = 1, row = 0; w = std::max(1024, (int)std::ceil((FW + 8) * k) + 4);
    for (Item& i : items) { Cell& c = *i.c; if (x + c.w + 1 > w) { x = 1; y += row + 1; row = 0; } c.u = x; c.v = y; x += c.w + 1; row = std::max(row, c.h); }
    h = y + row + 1;
    IWICImagingFactory* wic = nullptr; IWICBitmap* bmp = nullptr; ID2D1RenderTarget* rt = nullptr; ID2D1SolidColorBrush* br = nullptr;
    const D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    ok = ok && w < 16384 && h < 16384 && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) && SUCCEEDED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) &&
         SUCCEEDED(tm_d2d->CreateWicBitmapRenderTarget(bmp, rp, &rt)) && SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &br));
    if (ok) {
        Pen p{ rt, br }; rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0)); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        for (const Item& i : items) {
            const Cell& c = *i.c; rt->PushAxisAlignedClip(D2D1::RectF((float)c.u, (float)c.v, (float)(c.u + c.w), (float)(c.v + c.h)), D2D1_ANTIALIAS_MODE_ALIASED);
            if (i.l) {      /* the edge in blue, the letter white over it: red says letter, blue letter or edge */
                const D2D1_POINT_2F o = { (float)(c.u - c.x) + i.x, (float)(c.v - c.y) - std::round(i.base) }; br->SetColor(D2D1::ColorF(0, 0, 1, 1));
                for (int j = 0; i.edge > 0 && j < 16; j++) rt->DrawTextLayout(D2D1::Point2F(o.x + i.edge * std::cos(j * 0.3927f), o.y + i.edge * std::sin(j * 0.3927f)), i.l, br, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
                br->SetColor(D2D1::ColorF(1, 1, 1, 1)); rt->DrawTextLayout(o, i.l, br);
            } else { rt->SetTransform(D2D1::Matrix3x2F::Scale(kf, kf) * D2D1::Matrix3x2F::Translation((float)(c.u - c.x), (float)(c.v - c.y))); i.art(p); rt->SetTransform(D2D1::Matrix3x2F::Identity()); }
            rt->PopAxisAlignedClip(); }
        IWICBitmapLock* lk = nullptr; const WICRect rc = { 0, 0, w, h }; UINT n = 0, pitch = 0; BYTE* b = nullptr; ok = SUCCEEDED(rt->EndDraw()) && SUCCEEDED(bmp->Lock(&rc, WICBitmapLockRead, &lk));
        if (ok && SUCCEEDED(lk->GetDataPointer(&n, &b)) && SUCCEEDED(lk->GetStride(&pitch))) {
            px.resize((size_t)w * h * 2);
            for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) { const BYTE* const s = b + (size_t)yy * pitch + xx * 4; uint8_t* const d = &px[((size_t)yy * w + xx) * 2]; d[0] = s[2]; d[1] = (uint8_t)(s[2] + (s[0] - s[2]) * 9 / 10); } }
        if (lk) lk->Release();
    }
    if (br) br->Release(); if (rt) rt->Release(); if (bmp) bmp->Release(); if (wic) wic->Release(); for (Item& i : items) if (i.l) i.l->Release();
    return ok && !px.empty();
}

/* ---- the display as a list of small pictures ---------------------------------------------------------------------- */

constexpr uint32_t C_MARK = 0x8E1F14;
struct Draw {
    rsx_perf_page& p; const Sheet& s; int X = 0, Y = 0;      /* its left top corner in the window */
    void quad(int x, int y, int w, int h, uint32_t uv, uint32_t rgb, uint32_t a = 255)
    {
        if (p.n == RSX_PERF_QUADS || w <= 0 || h <= 0 || X + x < 0 || Y + y < 0) return;
        p.q[p.n++] = { (uint32_t)(X + x) | (uint32_t)(Y + y) << 16, (uint32_t)w | (uint32_t)h << 16, uv, a << 24 | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | rgb >> 16 };
    }
    void put(const Sheet::Cell& c, int x, int y, uint32_t rgb, int cut = 1 << 20) { quad(x + c.x, y + c.y, c.w, std::min(c.h, cut - c.y), (uint32_t)c.u | (uint32_t)c.v << 16, rgb); }
    /* y: the middle of the capitals, in units. left: from x on; right: ends at x; both give back where the pen is then */
    int line(double y, double size) const { return s.at(y + size * CAP / 2); }
    int left(int w, int x, double y, uint32_t rgb) { put(s.word[w], x, line(y, k_word[w].size), rgb); return x + s.word[w].adv; }
    int right(int f, const wchar_t* t, int x, double y, uint32_t rgb)
    {
        for (size_t i = wcslen(t); i--; ) { if (t[i] == L' ') { x -= s.space; continue; } const Sheet::Cell& c = s.of(f, t[i]); x -= c.adv; put(c, x, line(y, k_face[f].size), rgb); }
        return x;
    }
};
void number(wchar_t (&t)[8], double v) { if (v < 0) swprintf(t, 8, L"\u2013"); else swprintf(t, 8, L"%d", (int)std::min(v + 0.5, 9999.0)); }
/* Cells kept for a frame rate: as many as the target has digits, so no gap stands before it; two at least. */
int cells(const Values& v) { wchar_t a[8], b[8], c[8]; number(a, v.target); number(b, v.fps); number(c, v.low); return (int)std::max({ (size_t)2, wcslen(a), wcslen(b), wcslen(c) }); }

int draw_line(Draw d, const Values& v, bool lows)      /* gives back how wide it is */
{
    const Sheet& s = d.s; wchar_t t[8]; const int room = s.at(5) + cells(v) * s.face[F_LINE][0].adv;
    int x = d.left(W_FPS_LINE, 0, 10.1, C_BONE) + room; number(t, v.fps); d.right(F_LINE, t, x, 8.5, C_LIT);
    if (lows) { x = d.left(W_LOW_LINE, x + s.at(15), 10.1, C_BONE) + room; number(t, v.low); d.right(F_LINE, t, x, 8.5, C_LIT); }
    return x;
}
int rows(const Values& v) { return (v.load.cpu >= 0) + (v.load.card >= 0) + (v.load.game_gb >= 0) + (v.load.card_gb >= 0) + (v.w > 0); }
double full_height(const Values& v) { return FH - STEP * (5 - rows(v)); }
void draw_full(Draw d, const Values& v)
{
    const Sheet& s = d.s; rsx_perf_page& p = d.p; wchar_t t[24], n[8]; const int W = s.at(FW), H = s.at(full_height(v)), L = s.at(GX), R = s.at(FW - GX), room = s.at(5) + cells(v) * s.face[F_HEAD][0].adv;
    d.quad(0, 0, W, H, RSX_PERF_PLAIN, 0x000000, 235);      /* 92% */
    d.put(s.paint[P_TOP], 0, 0, C_FRAME); d.put(s.paint[P_LEFT], 0, 0, C_FRAME, H); d.put(s.paint[P_RIGHT], 0, 0, C_FRAME, H); d.put(s.paint[P_BOTTOM], 0, H - s.at(FH), C_FRAME);
    number(n, v.fps); d.right(F_HEAD, n, d.left(W_FPS, L, 14.6, C_BONE) + room, 13.6, C_LIT);
    number(n, v.low); d.right(F_HEAD, n, R, 13.6, C_LIT); d.left(W_LOW, R - room - s.word[W_LOW].adv, 14.6, C_BONE);

    const int base = s.at(GY + GH), wide = (int)(p.cols * p.colw);
    d.quad(L, base - (int)(p.graph_h + p.graph_rim), wide, (int)(p.graph_h + 2 * p.graph_rim), RSX_PERF_GRAPH, C_LIT);
    { number(n, v.target); int x = L + wide + s.at(5); const int y = base - (int)std::lround(p.graph_h * p.target_ms / p.top_ms) + s.at(k_face[F_AIM].size * CAP / 2); for (const wchar_t* c = n; *c; c++) { d.put(s.of(F_AIM, *c), x, y, C_MID); x += s.of(F_AIM, *c).adv; } }

    double y = FIRST; const auto row = [&](int w, bool hot) { if (hot) d.put(s.paint[P_HOT], 0, s.at(y), C_MARK); d.left(w, L, y, hot ? C_LIT : C_BONE); };
    if (v.load.cpu >= 0) { row(W_CPU, v.limit == 1); swprintf(t, 24, L"%.0f%%", v.load.cpu); d.right(F_ROW, t, R, y, C_LIT); y += STEP; }
    if (v.load.card >= 0) { row(W_CARD, v.limit == 2); swprintf(t, 24, L"%.0f%%", v.load.card); d.right(F_ROW, t, R, y, C_LIT); if (v.load.temp >= 0) { swprintf(t, 24, L"%.0f\u00b0C", v.load.temp); d.right(F_ROW, t, s.at(FW - GX - 40), y, C_LIT); } y += STEP; }
    if (v.load.game_gb >= 0) { row(W_GAME, false); swprintf(t, 24, L"%.1f GB", v.load.game_gb); d.right(F_ROW, t, R, y, C_LIT); y += STEP; }
    if (v.load.card_gb >= 0) { row(W_CARD_MEM, false); if (v.load.card_of > 0) swprintf(t, 24, L"%.1f OF %.0f GB", v.load.card_gb, v.load.card_of); else swprintf(t, 24, L"%.1f GB", v.load.card_gb); d.right(F_ROW, t, R, y, C_LIT); y += STEP; }
    if (v.w > 0) { row(W_SIZE, false); swprintf(t, 24, L"%d \u00d7 %d", v.w, v.h); d.right(F_ROW, t, R, y, C_LIT); }
}

/* ---- where it stands ------------------------------------------------------------------------------------------------ */

/* The game's picture in the window, in the window's units: its own units times `s`, from x, y on. The two are the same except when a fixed picture shape leaves bars. */
struct Fit { double s = 1, x = 0, y = 0; Box in(const Box& b) const { return { x + s * b.x0, y + s * b.y0, x + s * b.x1, y + s * b.y1 }; } Box back(const Box& b) const { return { (b.x0 - x) / s, (b.y0 - y) / s, (b.x1 - x) / s, (b.y1 - y) / s }; } };
Fit fit(const Scene& window, const Scene& picture) { const double s = std::min(window.wide / picture.wide, window.high / picture.high); return { s, (window.wide - s * picture.wide) / 2, (window.high - s * picture.high) / 2 }; }

Spot find_spot(Mode mode, Corner corner, const TmHudNow& now, const Scene& window, const Fit& at, const Sizes& sizes)
{
    const int v = view_of(now.scene.lay, corner); const unsigned all = now.scene.lay == 4 ? 15 : now.scene.lay == 2 ? 3 : 1;
    if (!now.shown) return place_now(mode, corner, {}, {}, window, now.set, true, sizes);                          /* a page of the game, or no match at all */
    int dead = -1; for (int i = 0; i < 4; i++) if (all & ~now.shown & 1u << i && i != now.gone && (dead < 0 || i == v)) dead = i;      /* others have their HUD, he has not: the box RESPAWN */
    std::vector<Shut> boxes = display_boxes(now.scene, now.set, dead, now.gone, now.map, now.shape), windows;
    for (int i = 0; i < 4; i++) for (int w = 0; w < WINDOWS; w++) if (now.window[i] >> w & 1) windows.push_back(window_box(now.scene, i, (Window)w));
    for (std::vector<Shut>* l : { &boxes, &windows }) for (Shut& b : *l) static_cast<Box&>(b) = at.in(b);
    return place_now(mode, corner, boxes, windows, window, now.set, dead == v, sizes);
}

/* ---- the setting and the thread --------------------------------------------------------------------------------------- */

SRWLOCK s_gate = SRWLOCK_INIT; HANDLE s_ev; bool s_alive; std::atomic<int> s_mode{ M_OFF }, s_corner{ C_TR }, s_vk{ VK_F10 };
struct { SRWLOCK lock = SRWLOCK_INIT; Box box{}; Scene picture; bool up = false; std::atomic<uint32_t> serial{ 0 }; uint32_t number = 0; } s_plate;      /* what is covered, in units of the game's picture */

void plate(bool up, const Box& b, const Scene& picture)
{
    Lock lk(s_plate.lock); if (up == s_plate.up && (!up || (!memcmp(&b, &s_plate.box, sizeof b) && picture.lay == s_plate.picture.lay && picture.wide == s_plate.picture.wide && picture.high == s_plate.picture.high))) return;
    s_plate.up = up; s_plate.box = b; s_plate.picture = picture; s_plate.serial = up ? ++s_plate.number : 0;
}
/* The thread's way out: under the lock a key is taken with, so none is ever lost. bad: no display rather than a wrong one. */
bool leave(bool bad)
{
    Lock lk(s_gate); if (bad) { s_mode = M_OFF; rsx_live_draw_perf_on(0); fprintf(stderr, "[perf] the performance display could not be made\n"); } if (s_mode != M_OFF) return false;
    static const rsx_perf_page none = {}; rsx_live_draw_perf_page(&none); plate(false, {}, {}); s_alive = false; return true;      /* nothing old is seen when it is switched on again */
}
void wait(DWORD ms) { WaitForSingleObject(s_ev, ms); }

DWORD WINAPI helper(LPVOID)
{
    SetThreadDescription(GetCurrentThread(), L"performance display"); rsx_perf_facts f = {};
    while (!rsx_live_draw_perf_facts(&f)) { if (leave(false)) return 0; wait(250); }      /* switched on before there is a window */
    static Sheet s;                                                                          /* kept: switching on again is quick */
    static rsx_perf_page p; Minute minute; Values v; bool tall = false; int looks = 0; unsigned long long card = 0; ULONGLONG slow = 0, moved = GetTickCount64(); long seen = g_tm_players_upd; minute.clear();
    const bool ok = tm_gfx();
    for (uint32_t turn = 0; ok; turn++) {
        const Mode mode = (Mode)s_mode.load(); if (mode == M_OFF) { if (!leave(false)) continue; v.load.close(); return 0; }
        if (!rsx_live_draw_perf_open()) break;      /* the window may have gone from SDR to HDR or back */
        rsx_live_draw_perf_facts(&f); const double unit = std::min(f.h / 720.0, f.w / 1280.0), k = std::max(1.0, unit); if (unit <= 0) { wait(250); continue; }
        if (s.k != k || f.lost) {
            if (!s.make(k)) break;
            if (!rsx_live_draw_perf_letters(s.px.data(), (u32)s.w, (u32)s.h, s.number + 1)) { s.k = 0; wait(1000); continue; }      /* no memory on the card just now */
            s.number++; s.px = {}; }

        /* The numbers. A match begins when the cars move again after five seconds: what the loading cost does not count. */
        const ULONGLONG now = GetTickCount64(); if (g_tm_players_upd != seen) { if (now - moved > 5000) minute.clear(); seen = g_tm_players_upd; moved = now; }
        minute.take(); minute.floor_us = f.refresh > 0 ? 1e6 / f.refresh : 0; v.target = f.target; v.w = (int)f.scene_w; v.h = (int)f.scene_h;
        const double fps = minute.shown(1), mean = minute.mean_ms(4), target = 1000 / std::max(1.0, f.target);
        if (turn % 2 == 0 || v.fps < 0) { const double x = f.refresh > 0 && fps > f.refresh * 1.02 ? f.refresh : fps; if (x < 0 || v.fps < 0 || std::fabs(x - v.fps) >= 0.6) v.fps = x; }      /* it does not flicker between two numbers */
        if (turn % 4 == 0) v.low = minute.low();
        if (mode == M_FULL && (!looks || card != f.adapter)) { v.load.open(card = f.adapter); looks = 1; } else if (mode == M_FULL && (looks == 1 || turn % 4 == 0)) { v.load.read(); looks = 2; }
        if (fps < 0 || fps >= 0.95 * f.target) slow = 0; else if (!slow) slow = now;
        v.limit = !slow || now - slow < 2000 || v.load.card < 0 ? 0 : v.load.card >= 95 ? 2 : v.load.card < 90 ? 1 : 0;
        tall = mean > (tall ? 1.5 : 2.0) * target;

        p.n = 0; p.letters = s.number; p.w = f.w; p.h = f.h; p.k = (float)k; const u32 wide = (u32)s.at(GW);
        p.colw = (wide + RSX_PERF_COLS - 1) / RSX_PERF_COLS; p.cols = wide / p.colw; p.graph_h = (u32)s.at(GH); p.graph_rim = (u32)std::ceil(0.5 * k) + 1;
        p.target_ms = (float)target; p.top_ms = (float)(target * (tall ? 6 : 3)); p.late_ms = (float)(1.5 * std::max(target, mean));

        /* The place. How wide a line is: drawn once at the corner of the window and thrown away. */
        TmHudNow hud; tm_hud_now(hud); Scene window; window.lay = hud.scene.lay; window.wide = f.w / unit; window.high = f.h / unit; const Fit at = fit(window, hud.scene); Sizes z;
        z.w[M_FPS] = draw_line({ p, s }, v, false) / unit; z.w[M_LOWS] = draw_line({ p, s }, v, true) / unit; z.h[M_FPS] = z.h[M_LOWS] = 17 * k / unit; z.w[M_FULL] = FW * k / unit; z.h[M_FULL] = full_height(v) * k / unit; p.n = 0;
        const Mode show = mode == M_FULL && looks < 2 ? M_LOWS : mode;      /* a load is what happened between two looks: the plate comes a quarter of a second later */
        const Spot spot = find_spot(show, (Corner)s_corner.load(), hud, window, at, z); const Draw d{ p, s, (int)std::lround(spot.x * unit), (int)std::lround(spot.y * unit) };
        if (spot.mode == M_FULL) draw_full(d, v); else if (spot.mode != M_OFF) draw_line(d, v, spot.mode == M_LOWS);
        rsx_live_draw_perf_page(&p); plate(spot.mode != M_OFF && hud.shown, at.back(spot.box()), hud.scene); wait(250);
    }
    v.load.close(); leave(true); return 0;
}

void set(int mode)
{
    Lock lk(s_gate); s_mode = mode; rsx_live_draw_perf_on(mode != M_OFF); if (!s_ev) s_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (s_alive || mode == M_OFF) { SetEvent(s_ev); return; }      /* on its way out it sees the new mode and stays */
    s_alive = true; if (HANDLE th = CreateThread(nullptr, 0, helper, nullptr, 0, nullptr)) CloseHandle(th); else { s_alive = false; s_mode = M_OFF; rsx_live_draw_perf_on(0); }
}

const char* const k_mode[] = { "off", "fps", "lows", "full" }; const char* const k_corner[] = { "top left", "top right", "bottom left", "bottom right" };
int which(const char* const* names, int n, const std::string& v, int def) { for (int i = 0; i < n; i++) if (v == names[i]) return i; return def; }
int key_of(const std::string& v) { const int n = v.size() > 1 && v[0] == 'F' ? atoi(v.c_str() + 1) : 0; return v == "off" ? 0 : n >= 1 && n <= 10 && v == "F" + std::to_string(n) ? VK_F1 + n - 1 : VK_F10; }
}   // namespace

void tm_perf_set(const std::string& mode, const std::string& corner, const std::string& key)
{
    s_corner = which(k_corner, 4, corner, C_TR); s_vk = key_of(key); set(which(k_mode, 4, mode, M_OFF));
}
void tm_perf_start(void)
{
    const auto kept = [](const char* env, const char* key) { if (const char* e = getenv(env)) return std::string(e); std::string v = tm_setting(key); return v.size() > 1 && v[0] == '"' ? v.substr(1, v.size() - 2) : v; };
    tm_perf_set(kept("TM_PERF", "perfDisplay"), kept("TM_PERF_CORNER", "perfPlace"), kept("TM_PERF_KEY", "perfKey"));
}
bool tm_perf_key_free(int vk) { return !cellPad_key_bound(vk) && !cellAudio_key_taken(vk); }
const char* tm_perf_key_name(void) { static const char* const n[] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10" }; const int vk = s_vk; return vk ? n[vk - VK_F1] : ""; }
bool tm_perf_key(int vk)
{
    if (!vk || vk != s_vk || !tm_perf_key_free(vk)) return false;
    const std::string next = std::string("\"") + k_mode[(s_mode + 1) % 4] + "\"";
    if (tm_row_set("perfDisplay", next)) tm_page_redraw();                       /* as if chosen on the page: kept, and tm_perf_set called */
    else { tm_setting_set("perfDisplay", next); set((s_mode + 1) % 4); }
    return true;
}
bool tm_perf_on(void) { return s_mode != M_OFF; }
void tm_perf_wake(void) { if (s_mode != M_OFF && s_ev) SetEvent(s_ev); }
uint32_t tm_perf_plate(int view, Box& box)
{
    if (!s_plate.serial) return 0;
    Lock lk(s_plate.lock); if (!s_plate.up) return 0;
    const Box v = view_box(s_plate.picture.lay, view); const double x = (s_plate.picture.wide - 1280) / 2 + v.x0, y = (s_plate.picture.high - 720) / 2 + v.y0;
    box = { s_plate.box.x0 - x, s_plate.box.y0 - y, s_plate.box.x1 - x, s_plate.box.y1 - y }; return s_plate.serial;
}

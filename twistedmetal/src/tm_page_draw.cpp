// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The drawing tools of the program's own pages (tm_page_draw.h).
 */
#include "tm_page_draw.h"
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

extern "C" {
int  cellPad_prompt_kind(void); int cellPad_keyboard_player(int on); int cellPad_port_kind(uint32_t port);
int  cellPad_key_for(uint16_t button, int driving);
const char* cellPad_key_name(int key);
}

ID2D1Factory* tm_d2d; IDWriteFactory* tm_dw;
static IWICImagingFactory* s_wic;
bool tm_gfx(void)
{
    static const bool ok = [] {      /* the pages' thread or the one of the performance display, whichever comes first */
        CO_MTA_USAGE_COOKIE keep; CoIncrementMTAUsage(&keep);      /* COM for every thread, and for good */
        const bool all = SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &tm_d2d)) &&
                         SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&tm_dw)) &&
                         SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s_wic)));
        if (!all) fprintf(stderr, "[pc-options] Direct2D is not available: no page\n");
        return all; }();
    return ok;
}

void Pen::whole() { rt->SetTransform(D2D1::Matrix3x2F::Identity()); }
void Pen::page() { rt->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(ox, oy)); }

/* Bahnschrift is Windows' own. Under Wine another one stands for it, and DirectWrite there shows no letter at all for a name it does not know (seen 2026-12-24: pages without a word). Barlow is
 * the AppImage's (its files are "Barlow Semi Condensed", DirectWrite calls the family Barlow); the others are a system's; else whatever family comes first. */
const wchar_t* tm_page_font(IDWriteFactory* dw)
{
    static const std::wstring name = [&]() -> std::wstring {
        IDWriteFontCollection* c = nullptr; UINT32 at = 0; BOOL there = FALSE; std::wstring n = L"Bahnschrift"; if (!dw || FAILED(dw->GetSystemFontCollection(&c)) || !c) return n;
        for (const wchar_t* w : { L"Bahnschrift", L"Barlow", L"Segoe UI", L"Liberation Sans Narrow", L"DejaVu Sans", L"Noto Sans", L"Arial" }) if (SUCCEEDED(c->FindFamilyName(w, &at, &there)) && there) { n = w; break; }
        IDWriteFontFamily* f = nullptr; IDWriteLocalizedStrings* s = nullptr; wchar_t w[128];
        if (!there && c->GetFontFamilyCount() && SUCCEEDED(c->GetFontFamily(0, &f)) && SUCCEEDED(f->GetFamilyNames(&s)) && SUCCEEDED(s->GetString(0, w, 128))) n = w;
        if (s) s->Release(); if (f) f->Release(); c->Release(); if (n != L"Bahnschrift") fprintf(stderr, "[pages] letters: %ls\n", n.c_str());
        return n; }();
    return name.c_str();
}

IDWriteTextFormat* Pen::fmt(float size, DWRITE_FONT_WEIGHT w, DWRITE_TEXT_ALIGNMENT al)
{
    IDWriteTextFormat* f = nullptr;
    tm_dw->CreateTextFormat(tm_page_font(tm_dw), nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_CONDENSED, size, L"en-us", &f);
    if (f) { f->SetTextAlignment(al); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); }
    return f;
}
/* Arrows are not in every font. Windows takes them from another one by itself, Wine shows an empty box: there a system's font is asked by name. */
static void signs(IDWriteTextLayout* l, const std::wstring& s)
{
    static const wchar_t* const with = [] () -> const wchar_t* {
        if (!wcscmp(tm_page_font(tm_dw), L"Bahnschrift")) return nullptr;
        IDWriteFontCollection* c = nullptr; UINT32 at; BOOL there = FALSE; const wchar_t* n = nullptr; if (FAILED(tm_dw->GetSystemFontCollection(&c)) || !c) return n;
        for (const wchar_t* w : { L"DejaVu Sans", L"Noto Sans Symbols2", L"Noto Sans Symbols 2", L"Noto Sans Symbols", L"Segoe UI Symbol" }) if (SUCCEEDED(c->FindFamilyName(w, &at, &there)) && there) { n = w; break; }
        c->Release(); return n; }();
    if (with) for (UINT32 i = 0; i < s.size(); i++) if (s[i] >= 0x2190 && s[i] < 0x2800) l->SetFontFamilyName(with, { i, 1 });
}
/* A line of letters, laid out once: a page asks for the same ones every time it is drawn. */
static IDWriteTextLayout* line_of(Pen& p, const std::wstring& s, float size, DWRITE_FONT_WEIGHT w, float* wide)
{
    static std::map<std::tuple<std::wstring, float, int>, std::pair<IDWriteTextLayout*, float>> kept; static std::mutex mx; std::lock_guard<std::mutex> lk(mx);
    if (kept.size() > 600) { for (auto& k : kept) k.second.first->Release(); kept.clear(); }
    auto& k = kept[{ s, size, (int)w }];
    if (!k.first) {
        IDWriteTextFormat* f = p.fmt(size, w, DWRITE_TEXT_ALIGNMENT_LEADING); DWRITE_TEXT_METRICS m = {};
        if (f && SUCCEEDED(tm_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 4000, 120, &k.first))) { signs(k.first, s); k.first->GetMetrics(&m); k.second = m.widthIncludingTrailingWhitespace; }
        if (f) f->Release(); if (!k.first) { kept.erase({ s, size, (int)w }); return nullptr; } }
    if (wide) *wide = k.second; k.first->AddRef(); return k.first;
}
float Pen::width(const std::wstring& s, float size, DWRITE_FONT_WEIGHT w) { float n = 0; if (IDWriteTextLayout* l = line_of(*this, s, size, w, &n)) l->Release(); return n; }
void Pen::text(const std::wstring& s, float x, float y, float size, uint32_t rgb, float a, int al, DWRITE_FONT_WEIGHT w, bool edge)
{
    float n = 0; IDWriteTextLayout* l = s.empty() ? nullptr : line_of(*this, s, size, w, &n); if (!l) return;
    x -= al == 1 ? n / 2 : al == 2 ? n : 0; auto put = [&](float dx, float dy) { rt->DrawTextLayout(D2D1::Point2F(x + dx, y - 60 + dy), l, br); };
    if (edge) { col(0x000000, a * 0.85f); for (int i = 0; i < 8; i++) put(1.7f * std::cos(i * 0.7854f), 1.7f * std::sin(i * 0.7854f)); }
    col(rgb, a); put(0, 0); l->Release();
}
void Pen::shade(float l, float m, float r)
{
    std::vector<uint32_t> row((size_t)W); auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    for (size_t i = 0; i < row.size(); i++) { const float t = (i + 0.5f) / W, a = t < 0.7f ? mix(l, m, t / 0.7f) : mix(m, r, (t - 0.7f) / 0.3f); row[i] = (uint32_t)(a * 255 + 0.5f) << 24 | (uint32_t)(5 * a + 0.5f) << 16 | (uint32_t)(4 * a + 0.5f) * 0x101u; }
    ID2D1Bitmap* b = nullptr; whole();
    if (SUCCEEDED(rt->CreateBitmap(D2D1::SizeU((UINT32)row.size(), 1), row.data(), (UINT32)row.size() * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &b))) {
        rt->DrawBitmap(b, D2D1::RectF(0, 0, W, H), 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); b->Release(); }
    page();
}
void Pen::sentence(const std::wstring& s, float x, float y, float size, uint32_t rgb, float max, float a)
{
    if (width(s, size, DWRITE_FONT_WEIGHT_NORMAL) > max) {
        size_t at = 0; float best = 1e9f;
        for (size_t i = s.find(L' '); i != std::wstring::npos; i = s.find(L' ', i + 1)) {
            const float w = std::max(width(s.substr(0, i), size, DWRITE_FONT_WEIGHT_NORMAL), width(s.substr(i + 1), size, DWRITE_FONT_WEIGHT_NORMAL));
            if (w < best) { best = w; at = i; } }
        if (at) { text(s.substr(0, at), x, y - 20, size, rgb, a, 1, DWRITE_FONT_WEIGHT_NORMAL); text(s.substr(at + 1), x, y + 4, size, rgb, a, 1, DWRITE_FONT_WEIGHT_NORMAL); return; } }
    text(s, x, y, size, rgb, a, 1, DWRITE_FONT_WEIGHT_NORMAL);
}

namespace {
struct Rough { uint32_t s; float operator()() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; } };
struct Shape {      /* a filled outline */
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* k = nullptr; bool begun = false;
    Shape() { if (FAILED(tm_d2d->CreatePathGeometry(&g)) || FAILED(g->Open(&k))) { if (g) g->Release(); g = nullptr; k = nullptr; } else k->SetFillMode(D2D1_FILL_MODE_WINDING); }
    void to(float x, float y) { if (!k) return; if (begun) k->AddLine(D2D1::Point2F(x, y)); else { k->BeginFigure(D2D1::Point2F(x, y), D2D1_FIGURE_BEGIN_FILLED); begun = true; } }
    void fill(ID2D1RenderTarget* rt, ID2D1Brush* br) { if (!k) return; if (begun) k->EndFigure(D2D1_FIGURE_END_CLOSED); if (SUCCEEDED(k->Close())) rt->FillGeometry(g, br); k->Release(); g->Release(); k = nullptr; g = nullptr; }
    ~Shape() { if (k) k->Release(); if (g) g->Release(); }
};
}
void Pen::stroke(float x0, float x1, float yc, float h, uint32_t rgb, float a, uint32_t seed, float ends)
{
    Rough rnd{ seed }; Shape s; const float t = yc - h / 2, b = yc + h / 2, v = std::min(1.0f, h / 24); const int n = std::max(6, (int)((x1 - x0) / 17));
    s.to(x0 + rnd() * 7 * ends, t + 3 * v);
    for (int i = 1; i < n; i++) { const float x = x0 + (x1 - x0) * i / n + rnd() * 6; s.to(x, t + (rnd() * 3.2f - (i % 7 == 3 ? 1.5f : 0)) * v); }
    for (int i = 0; i < 6; i++) s.to(x1 - ((i % 2 ? 9 : 0) + rnd() * 6) * ends, t + h * (i + 0.6f) / 6.4f);
    for (int i = n - 1; i > 0; i--) { const float x = x0 + (x1 - x0) * i / n + rnd() * 6; s.to(x, b - (rnd() * 3.2f - (i % 9 == 4 ? 2.0f : 0)) * v); }
    for (int i = 5; i >= 0; i--) s.to(x0 + ((i % 2 ? 9 : 0) + rnd() * 7) * ends, t + h * (i + 0.6f) / 6.4f);
    col(rgb, a); s.fill(rt, br);
}
void Pen::torn(float x0, float y0, float x1, float y1, float th, uint32_t seed, uint32_t rgb)
{
    Rough rnd{ seed }; Shape s; const float len = std::hypot(x1 - x0, y1 - y0); if (len < 1) return;
    const float ux = (x1 - x0) / len, uy = (y1 - y0) / len; auto p = [&](float d, float o) { s.to(x0 + ux * d - uy * o, y0 + uy * d + ux * o); };
    p(-rnd() * 2, -th / 2); float d = 0;
    while (d < len) { d = std::min(len, d + 5 + rnd() * 16); const float r = rnd(); p(d, -th / 2 - rnd() * (r < 0.3f ? 0.9f : 0.25f)); }
    p(len + rnd() * 2, 0); p(len, th / 2);
    while (d > 0) { d = std::max(0.0f, d - 7 - rnd() * 22); p(d, th / 2 - rnd() * 0.35f); }
    col(rgb, 1); s.fill(rt, br);
}
void Pen::frame(float x, float y, float w, float h, float th) { torn(x, y, x + w, y, th, 5); torn(x, y + h, x, y, th, 11); torn(x + w, y, x + w, y + h, th, 23); torn(x + w, y + h, x, y + h, th, 37); }
void Pen::arrow(float x, float y, int dir, uint32_t rgb, float a, float h) { Shape s; s.to(x, y); s.to(x - dir * h * 2.1f, y - h); s.to(x - dir * h * 1.7f, y); s.to(x - dir * h * 2.1f, y + h); col(rgb, a); s.fill(rt, br); }
void Pen::level(float x, float y, float w, float h, float v, bool on, uint32_t seed)
{
    stroke(x - 3, x + w + 3, y, h + 5, on ? C_RED : 0x5A2A20u, 1, seed + 40, 0.4f); stroke(x, x + w, y, h, 0x1C1412, 1, seed, 0.35f);
    if (v <= 0.004f) return;
    rt->PushAxisAlignedClip(D2D1::RectF(x - 4, y - h, x + w * std::min(1.0f, v), y + h), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    stroke(x, x + w, y, h, on ? 0xE6DCC0u : 0x8F8672u, 1, seed, 0.35f); rt->PopAxisAlignedClip();
}

/* The signs of a PlayStation controller and the arrows of the d-pad are drawn, not written: the font has its own idea of them. */
static bool sign(const std::wstring& s) { return s.size() == 1 && wcschr(L"\u2715\u25cb\u25b3\u25a1\u2195\u2194", s[0]); }
float Pen::key_half(const std::wstring& s, bool round) { return round && s.size() < 2 ? 11.0f : std::max(11.0f, width(s, 15, DWRITE_FONT_WEIGHT_BOLD) / 2 + 6); }
void Pen::key(float x, float y, const std::wstring& s, uint32_t rgb, bool round)
{
    const float w = round ? 11.0f : key_half(s, false); const D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(x, y), w, w);
    if (sign(s)) {
        col(0x000000, 0.55f); rt->FillEllipse(e, br); col(C_LIT, 0.9f); rt->DrawEllipse(e, br, 1.6f);
        auto line = [&](float x0, float y0, float x1, float y1, float th) { rt->DrawLine(D2D1::Point2F(x + x0, y + y0), D2D1::Point2F(x + x1, y + y1), br, th); };
        switch (s[0]) {
        case L'\u2715': col(0x8FB2E8, 1); line(-4.3f, -4.3f, 4.3f, 4.3f, 1.9f); line(4.3f, -4.3f, -4.3f, 4.3f, 1.9f); break;
        case L'\u25cb': col(0xE4686B, 1); rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), 4.9f, 4.9f), br, 1.9f); break;
        case L'\u25a1': col(0xD987B4, 1); rt->DrawRectangle(D2D1::RectF(x - 4.3f, y - 4.3f, x + 4.3f, y + 4.3f), br, 1.9f); break;
        case L'\u25b3': { ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* k2 = nullptr; col(0x4DC3A5, 1);
            if (SUCCEEDED(tm_d2d->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&k2))) {
                k2->BeginFigure(D2D1::Point2F(x, y - 5.6f), D2D1_FIGURE_BEGIN_HOLLOW); k2->AddLine(D2D1::Point2F(x + 5.4f, y + 3.6f)); k2->AddLine(D2D1::Point2F(x - 5.4f, y + 3.6f));
                k2->EndFigure(D2D1_FIGURE_END_CLOSED); if (SUCCEEDED(k2->Close())) rt->DrawGeometry(g, br, 1.9f); k2->Release(); }
            if (g) g->Release(); break; }
        default: { const bool h = s[0] == L'\u2194'; col(C_LIT, 1); auto l2 = [&](float a0, float b0, float a1, float b1) { if (h) line(b0, a0, b1, a1, 1.7f); else line(a0, b0, a1, b1, 1.7f); };
            l2(0, -5.4f, 0, 5.4f); l2(-2.7f, -2.7f, 0.3f, -5.8f); l2(2.7f, -2.7f, -0.3f, -5.8f); l2(-2.7f, 2.7f, 0.3f, 5.8f); l2(2.7f, 2.7f, -0.3f, 5.8f); } }
        return; }
    col(0x000000, 0.55f);
    if (round) { rt->FillEllipse(e, br); col(rgb, 0.9f); rt->DrawEllipse(e, br, 1.6f); }
    else { const D2D1_ROUNDED_RECT q = D2D1::RoundedRect(D2D1::RectF(x - w, y - 11, x + w, y + 11), 4, 4); rt->FillRoundedRectangle(q, br); col(rgb, 0.9f); rt->DrawRoundedRectangle(q, br, 1.6f); }
    text(s, x, y - 0.5f, 15, rgb, 1, 1, DWRITE_FONT_WEIGHT_BOLD, false);
}
float Pen::hints(const std::vector<Hint>& l, float x, float y, int al, float gap)
{
    if (al == 1) { float w = -gap; for (auto& i : l) w += 2 * key_half(i.button) + 7 + width(i.words, 19, DWRITE_FONT_WEIGHT_SEMI_BOLD) + gap; x -= w / 2; }
    for (auto& i : l) { const float h = key_half(i.button); key(x + h, y, i.button, i.rgb, i.button.size() < 2); x += 2 * h + 7;
        text(i.words, x, y - 1, 19, C_LEGEND, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD); x += width(i.words, 19, DWRITE_FONT_WEIGHT_SEMI_BOLD) + gap; }
    return x - gap;
}

Names tm_names(int port)
{
    int kind = cellPad_prompt_kind(); if (port >= 0 && cellPad_keyboard_player(-1) && kind == cellPad_port_kind(1)) kind = cellPad_port_kind((uint32_t)port);      /* keyboard and controller are two players: the page shows the buttons of the one whose page it is */
    auto cap = [](int bit) { const char* n = cellPad_key_name(cellPad_key_for((uint16_t)(1u << bit), 0)); return *n ? std::wstring(n, n + strlen(n)) : std::wstring(L"?"); };
    switch (kind) {
    case 2: case 3: return { L"\u2715", L"\u25cb", L"\u25b3", L"L1", L"R1", 0xE4686B, 0x4DC3A5 };
    case 4: return { L"B", L"A", L"X", L"L", L"R", 0xE8E0D6, 0xE8E0D6 };
    case 1: return { L"A", L"B", L"Y", L"LB", L"RB", 0xE4584C, 0xE2B53A };
    default: return { cap(14), cap(13), cap(12), cap(10), cap(11), 0xE8E0D6, 0xE8E0D6 };       /* the keyboard's keys */
    }
}
std::wstring tm_wide_text(const char* t) { std::wstring w; const int n = t ? MultiByteToWideChar(CP_UTF8, 0, t, -1, nullptr, 0) : 0; if (n > 1) { w.resize(n - 1); MultiByteToWideChar(CP_UTF8, 0, t, -1, &w[0], n); } return w; }

/* TM_PAGE_DUMP=<file.ppm>, for tests: the page as it is drawn now, on grey, once a second at most (pictures of the renderer are taken before a page goes over them). */
static void page_dump(const BYTE* px, uint32_t W, uint32_t H)
{
    static const char* const f = getenv("TM_PAGE_DUMP"); static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (!f || now - last < 1000) return;
    last = now; std::string o = "P6 " + std::to_string(W) + " " + std::to_string(H) + " 255\n"; o.reserve(o.size() + W * H * 3u);
    for (size_t i = 0; i < (size_t)W * H; i++) for (int c = 2; c >= 0; c--) o += (char)std::min(255, px[i * 4 + c] + 96 * (255 - px[i * 4 + 3]) / 255);
    if (FILE* h = fopen(f, "wb")) { fwrite(o.data(), 1, o.size(), h); fclose(h); }
}

bool tm_paint(uint32_t W, uint32_t H, const std::function<void(Pen&)>& paint, const std::function<void(const void*)>& done)
{
    static std::mutex mx; static IWICBitmap* bmp; static ID2D1RenderTarget* rt; static ID2D1SolidColorBrush* br; static uint32_t w, h;      /* kept: making them is half the work of a page */
    std::lock_guard<std::mutex> lk(mx); if (!W || !H || !tm_gfx()) return false;
    auto drop = [&] { if (br) br->Release(); if (rt) rt->Release(); if (bmp) bmp->Release(); br = nullptr; rt = nullptr; bmp = nullptr; return false; };
    if (!bmp || W != w || H != h) {
        const D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        drop(); w = W; h = H;
        if (FAILED(s_wic->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) || FAILED(tm_d2d->CreateWicBitmapRenderTarget(bmp, rp, &rt)) || FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &br))) return drop(); }
    Pen p{ rt, br }; p.W = (float)W; p.H = (float)H; p.k = std::min(p.H / 720, p.W / 1280);      /* whole in any window: black beside it, or above and below */
    p.ox = (p.W - 1280 * p.k) / 2; p.oy = (p.H - 720 * p.k) / 2;
    rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0)); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); p.page(); paint(p);
    if (FAILED(rt->EndDraw())) return drop();
    IWICBitmapLock* k = nullptr; const WICRect rc = { 0, 0, (INT)W, (INT)H }; UINT n = 0; BYTE* px = nullptr; bool ok = false;
    if (SUCCEEDED(bmp->Lock(&rc, WICBitmapLockRead, &k))) { if (SUCCEEDED(k->GetDataPointer(&n, &px)) && n >= W * H * 4u) { page_dump(px, W, H); done(px); ok = true; } k->Release(); }
    return ok;
}

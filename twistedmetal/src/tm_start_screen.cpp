// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The start picture (tm_start_screen.h says what it is and how it is used).
 *
 * All sizes are in units of 1/720 of the window's height, as in the drawing it was made from; colours are mixed as the screen shows them (sRGB values), and
 * turned into light only at the end, for an HDR window. Pictures: ../../branding/start, in the program as resources 101..105.
 */
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <d2d1.h>
#include <dwrite_1.h>
#include <dxgi1_6.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <xinput.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
const wchar_t* tm_page_font(IDWriteFactory* dw);      /* tm_page_draw.cpp */
#include "tm_start_screen.h"
#include "../../ps3recomp/libs/video/rsx_start_hooks.h"
#include "../../ps3recomp/runtime/platform/ps3_stdio.h"
#pragma comment(lib, "d3d11")
#pragma comment(lib, "dxgi")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "d2d1")
#pragma comment(lib, "dwrite")
#pragma comment(lib, "dcomp")
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "windowscodecs")
#pragma comment(lib, "ole32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")
#include "ps3emu/ps3types.h"
extern "C" void rsx_device_gate(int in);
extern "C" {
#include "../../ps3recomp/libs/input/pad_hid.h"
int ps3_savedata_busy(void);          /* cellSaveData.c */
}

namespace {
using Microsoft::WRL::ComPtr;

/* How long each step takes as a rule on a PC that has nothing else to do, ms (our notes, 2026-12-22), until this PC has shown its own times: the piece of
 * the bar each one gets. When a step gets longer or shorter for good, NOTE_VERSION goes up by one: what the PCs have learned until then no longer counts. */
double s_usual[TM_START_STEPS] = { 400, 200, 100, 950 }; constexpr double SHADERS_NEW = 20000;      /* nothing prepared yet */
constexpr double TITLE_TAIL = .19;      /* this last part of TM_START_TITLE has no count (hle_extra.cpp, tm_start_share) */
constexpr int NOTE_VERSION = 2;
const char* const k_step_name[TM_START_STEPS] = { "window and graphics card", "shaders", "the game itself", "its first pictures" };

/* ---- what the others say, and the thread reads once a picture ---- (on the heap: the program may end, and its globals with it, while the thread still draws) */
struct Said { int step = TM_START_OPENING; double began = 0, share = -1; unsigned done = 0, all = 0; std::wstring head, line, ask; bool end = false, fail = false; };
struct Still { int w = 0, h = 0; std::vector<uint8_t> px; };          /* 32-bit, top row first */
struct Note { std::atomic<bool> ready{ false }; bool times = false, fresh = false; std::string path, card, was; };      /* times: this PC's own; fresh: shaders were never prepared for this card and driver */
std::mutex& s_mx = *new std::mutex; Said& s_said = *new Said; Still& s_still = *new Still; Note& s_note = *new Note;
std::atomic<bool> s_on, s_lives, s_words, s_closing, s_asked, s_pressed; bool s_plain; bool s_opened; double s_opened_at; int s_fail_code = 1;
HWND s_wnd; HANDLE s_wnd_there, s_still_there, s_device_there; DWORD s_wnd_thread;

/* the program ends here and now. What it said last gets out first: stdout and stderr lead through a pipe in memory (ps3_stdio.h), and fflush alone ends there: the setup missed the "up" of a start that was fine */
[[noreturn]] void gone(UINT code) { ps3_stdio_flush_crash(); fflush(nullptr); TerminateProcess(GetCurrentProcess(), code); for (;;) Sleep(1000); }
double now_ms()      /* since the program was started */
{
    static double born, tick; LARGE_INTEGER q;
    if (!tick) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); FILETIME c, x, k, u, n; GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u); GetSystemTimePreciseAsFileTime(&n); QueryPerformanceCounter(&q);
        auto v = [](const FILETIME& a) { return (double)((uint64_t)a.dwHighDateTime << 32 | a.dwLowDateTime); }; const double t = 1000.0 / (double)f.QuadPart; born = q.QuadPart * t - (v(n) - v(c)) * 1e-4; tick = t; }
    QueryPerformanceCounter(&q); return q.QuadPart * tick - born;
}
std::wstring wide(const char* t) { std::wstring w; const int n = t ? MultiByteToWideChar(CP_UTF8, 0, t, -1, nullptr, 0) : 0; if (n > 1) { w.resize(n - 1); MultiByteToWideChar(CP_UTF8, 0, t, -1, &w[0], n); } return w; }
std::wstring thousands(unsigned v) { std::wstring s = std::to_wstring(v); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, L","); return s; }

/* ---- pictures ---- */
enum { ART_FACE = 101, ART_FACE_A, ART_WORD, ART_WORD_A, ART_STILL };
bool picture(IWICImagingFactory* wic, int id, REFWICPixelFormatGUID fmt, UINT bpp, int& w, int& h, std::vector<uint8_t>& px)
{
    const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10) /* RT_RCDATA */); const HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr; void* p = g ? LockResource(g) : nullptr; if (!p) return false;
    ComPtr<IWICStream> s; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> f; ComPtr<IWICBitmapSource> b; UINT uw = 0, uh = 0;
    if (FAILED(wic->CreateStream(&s)) || FAILED(s->InitializeFromMemory((BYTE*)p, SizeofResource(nullptr, r))) || FAILED(wic->CreateDecoderFromStream(s.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d)) ||
        FAILED(d->GetFrame(0, &f)) || FAILED(WICConvertBitmapSource(fmt, f.Get(), &b)) || FAILED(b->GetSize(&uw, &uh))) return false;
    w = (int)uw; h = (int)uh; px.resize((size_t)uw * uh * bpp); return SUCCEEDED(b->CopyPixels(nullptr, uw * bpp, (UINT)px.size(), px.data()));
}
constexpr int SHADE_PAD = 8, NOISE = 128;
struct Art { int fw = 0, fh = 0, ww = 0, wh = 0, sw = 0, sh = 0; std::vector<uint8_t> face, word, shade, noise; };      /* colour with its coverage in it; the word's soft shadow at a quarter of the size */
void art(IWICImagingFactory* wic, Art& a)
{
    auto both = [&](int id, int& w, int& h, std::vector<uint8_t>& out) {
        std::vector<uint8_t> c; int cw = 0, ch = 0; if (!picture(wic, id, GUID_WICPixelFormat32bppBGRA, 4, w, h, out) || !picture(wic, id + 1, GUID_WICPixelFormat8bppGray, 1, cw, ch, c) || cw != w || ch != h) { w = h = 0; return; }
        for (size_t i = 0; i < c.size(); i++) out[i * 4 + 3] = c[i]; };
    if (wic) { both(ART_FACE, a.fw, a.fh, a.face); both(ART_WORD, a.ww, a.wh, a.word); }
    if (a.ww) {
        const int sw = a.sw = a.ww / 4 + 2 * SHADE_PAD, sh = a.sh = a.wh / 4 + 2 * SHADE_PAD; std::vector<float> p((size_t)sw * sh), q(p.size());
        for (int y = 0; y < a.wh / 4 * 4; y++) for (int x = 0; x < a.ww / 4 * 4; x++) p[(size_t)(y / 4 + SHADE_PAD) * sw + x / 4 + SHADE_PAD] += a.word[((size_t)y * a.ww + x) * 4 + 3] / 16.0f;
        float k[2 * SHADE_PAD + 1], sum = 0; const float sigma = 6.0f / 430 * a.ww / 4; for (int i = -SHADE_PAD; i <= SHADE_PAD; i++) sum += k[i + SHADE_PAD] = std::exp(-0.5f * i * i / (sigma * sigma));
        auto blur = [&](const std::vector<float>& s, std::vector<float>& d, int dx, int dy) { for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) { float v = 0; for (int i = -SHADE_PAD; i <= SHADE_PAD; i++) { const int X = x + i * dx, Y = y + i * dy; if (X >= 0 && Y >= 0 && X < sw && Y < sh) v += k[i + SHADE_PAD] * s[(size_t)Y * sw + X]; } d[(size_t)y * sw + x] = v / sum; } };
        blur(p, q, 1, 0); blur(q, p, 0, 1); a.shade.resize(p.size()); for (size_t i = 0; i < p.size(); i++) a.shade[i] = (uint8_t)(p[i] + 0.5f);
    }
    /* clouds in four sizes that fit together at the edges: what the fire moves by */
    uint32_t seed = 41; auto R = [&] { seed = (uint32_t)((uint64_t)seed * 16807 % 2147483647); return seed / 2147483647.0f; }; auto S = [](float t) { return t * t * (3 - 2 * t); }; std::vector<float> n((size_t)NOISE * NOISE); float amp = 1;
    for (int cells = 4; cells <= 32; cells *= 2, amp *= .62f) { std::vector<float> g((size_t)cells * cells); for (auto& v : g) v = R();
        for (int y = 0; y < NOISE; y++) for (int x = 0; x < NOISE; x++) { const float fx = (float)x * cells / NOISE, fy = (float)y * cells / NOISE; const int x0 = (int)fx, y0 = (int)fy, x1 = (x0 + 1) % cells, y1 = (y0 + 1) % cells; const float s = S(fx - x0), t = S(fy - y0);
            n[(size_t)y * NOISE + x] += amp * ((g[y0 * cells + x0] * (1 - s) + g[y0 * cells + x1] * s) * (1 - t) + (g[y1 * cells + x0] * (1 - s) + g[y1 * cells + x1] * s) * t); } }
    const auto mm = std::minmax_element(n.begin(), n.end()); const float lo = *mm.first, up = *mm.second - lo; a.noise.resize(n.size()); for (size_t i = 0; i < n.size(); i++) a.noise[i] = (uint8_t)((n[i] - lo) / up * 255 + .5f);
}

/* ---- drawing ---- */
const char k_hlsl[] = R"(
cbuffer C : register(b0) { float4 win; float4 life; float4 bar; float4 fill; float4 quad; float4 uvs; float4 tint; float4 ember[72]; };
/* win: width, height, unit, seconds   life: glow, fire, the noise under the screen's last bit, light (paper white / 80 nits)   bar: x, y, width, height   fill: 0..1, the glint's place
   tint: the picture is shown larger than it is, its mip level, -, how much of it */
Texture2D t0 : register(t0); Texture2D t1 : register(t1); SamplerState s0 : register(s0); SamplerState s1 : register(s1);
float4 vs_all(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
struct Q { float4 pos : SV_Position; float2 uv : TEXCOORD0; float a : TEXCOORD1; };
float4 place(float2 p) { return float4(p / win.xy * float2(2, -2) + float2(-1, 1), 0, 1); }
Q vs_quad(uint i : SV_VertexID) { Q o; const float2 k = float2(i & 1, i >> 1); o.pos = place(lerp(quad.xy, quad.zw, k)); o.uv = lerp(uvs.xy, uvs.zw, k); o.a = 1; return o; }
Q vs_ember(uint i : SV_VertexID, uint n : SV_InstanceID) { Q o; const float4 e = ember[n]; const float2 k = float2(i & 1, i >> 1) * 2 - 1; const float r = e.z + 1; o.pos = place(e.xy + k * r); o.uv = k * r / e.z; o.a = e.w; return o; }
float3 rgb(float r, float g, float b) { return float3(r, g, b) / 255; }
float ramp(float x, float a, float b) { return saturate((x - a) / (b - a)); }
float4 look(float2 uv)
{
    [branch] if (tint.x == 0) return t0.SampleLevel(s0, uv, tint.y);
    /* Catmull-Rom, in five looks */
    float2 n; t0.GetDimensions(n.x, n.y); const float2 p = uv * n, c = floor(p - .5) + .5, f = p - c;
    const float2 w0 = f * (-.5 + f * (1 - .5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (.5 + f * (2 - 1.5 * f)), w3 = f * f * (-.5 + .5 * f), w12 = w1 + w2, a = (c - 1) / n, b = (c + w2 / w12) / n, d = (c + 2) / n;
    const float4 s = t0.SampleLevel(s0, float2(b.x, a.y), 0) * w12.x * w0.y + t0.SampleLevel(s0, float2(a.x, b.y), 0) * w0.x * w12.y + t0.SampleLevel(s0, b, 0) * w12.x * w12.y + t0.SampleLevel(s0, float2(d.x, b.y), 0) * w3.x * w12.y + t0.SampleLevel(s0, float2(b.x, d.y), 0) * w12.x * w3.y;
    return saturate(s / (w12.x * (w0.y + w12.y + w3.y) + (w0.x + w3.x) * w12.y));
}
float cloud(float2 p) { return t1.SampleLevel(s1, p, 0).r; }
float4 ps_scene(float4 pos : SV_Position) : SV_Target
{
    const float2 x = pos.xy, n = x / win.xy; const float u = win.z, T = win.w;
    float3 c = n.y < .55 ? lerp(rgb(10, 3, 3), rgb(22, 5, 4), n.y / .55) : lerp(rgb(22, 5, 4), rgb(7, 3, 3), (n.y - .55) / .45);
    c = lerp(c, rgb(96, 12, 8), .55 * saturate(1 - length((n - float2(.5, 1.08)) / float2(.90, .55)) / .70));
    c = lerp(c, rgb(150, 22, 12), .62 * saturate(1 - length((n - float2(.5, .40)) / float2(.46, .62)) / .72));
    {   /* the fire's light behind the head */
        const float t = length((x - float2(win.x * .5, 169.2 * u)) / (float2(750, 380) * u)); const float4 a = float4(rgb(255, 96, 14), 1) * .50, b = float4(rgb(190, 34, 10), 1) * .28;
        const float4 g = (t < .42 ? lerp(a, b, t / .42) : b * saturate(1 - (t - .42) / .30)) * life.x; c = g.rgb + c * (1 - g.a); }
    float2 h = (x - float2(win.x * .5 - 325 * u, -62 * u)) / (float2(650, 525.85) * u);
    [branch] if (all(h > 0) && all(h < 1)) {
        const float m = min(.35 * ramp(h.x, 0, .07) + .65 * ramp(h.x, .07, .21), .35 * ramp(1 - h.x, 0, .07) + .65 * ramp(1 - h.x, .07, .21)) * lerp(.55, 1, ramp(h.y, .08, .34));
        /* the hair burns: it waves around the face, and light runs up through it */
        const float hair = saturate(length((h - float2(.5, .62)) / float2(.31, .40)) * 3 - 3) * life.y;
        h += (float2(cloud(h * float2(1.6, .8) + float2(.3, T * .21)), cloud(h * float2(1.6, .8) + float2(.7, T * .21))) - .5) * float2(.016, .020) * hair;
        float4 f = look(h);
        const float hot = saturate((f.r - f.b * 1.2) * 1.8 - .3) * hair, w = cloud(h * float2(1.3, .6) + float2(0, T * .17)) * .6 + cloud(h * float2(2.7, 1.3) + float2(.5, T * .31)) * .4;
        f.rgb *= 1 + hot * (w - .5) * float3(.35, 1.05, .6);      /* brighter is yellower, darker is redder */
        c = f.rgb * m + c * (1 - f.a * m); }
    c *= 1 - .80 * saturate((length((n - float2(.5, .40)) / float2(.72, .92)) - .48) / .52);
    /* less than one step of the screen's 8 bits, different at every point: the dark gradients show no bands */
    c += (frac(52.9829189 * frac(dot(x + 5.588238 * (T * 61 % 64), float2(.06711056, .00583715)))) - .5) * life.z;
    return float4(saturate(c), 1);
}
float4 ps_picture(Q i) : SV_Target { return look(i.uv) * tint.w; }
float4 ps_shade(Q i) : SV_Target { return float4(0, 0, 0, t0.SampleLevel(s0, i.uv, 0).r * tint.w); }
float4 ps_ember(Q i) : SV_Target
{
    const float r = length(i.uv), px = fwidth(i.uv.x) * .7; const float4 a = float4(lerp(rgb(255, 233, 176), rgb(255, 154, 46), saturate(r / .636)), 1);
    return a * saturate(1 - (r - .636) / .424) * saturate((1 + px - r) / (2 * px)) * i.a;
}
float4 ps_bar(Q i) : SV_Target
{
    const float u = win.z; const float2 p = i.pos.xy - bar.xy, s = bar.zw;
    const float slant = 7 * u / s.y, cover = saturate(min(p.x - slant * p.y, s.x - p.x - slant * p.y) / sqrt(1 + slant * slant) + .5);
    float4 c = float4(1, 1, 1, 1) * .09; if (p.y < 1 || p.y > s.y - 1 || p.x < 1 || p.x > s.x - 1) return (float4(1, 1, 1, 1) * .17 + c * .83) * cover * tint.w;
    const float2 q = p - 1, a = s - 2; const float end = a.x * fill.x, v = q.y / a.y;
    if (end > 0) {
        const float d = (q.x - end) / (9 * u), up = q.y / (9 * u), dn = (a.y - q.y) / (9 * u);      /* its light on what is still to come */
        const float g = .8 * .5 * (1 - sign(d) * sqrt(1 - exp(-.6366 * d * d))) * .5 * (sqrt(1 - exp(-.6366 * up * up)) + sqrt(1 - exp(-.6366 * dn * dn))) * saturate(end / (18 * u)); c = float4(rgb(255, 80, 30), 1) * g + c * (1 - g);
        float3 f = v < .45 ? lerp(rgb(255, 106, 58), rgb(210, 38, 28), v / .45) : lerp(rgb(210, 38, 28), rgb(142, 19, 13), (v - .45) / .55);
        f = lerp(f, rgb(255, 214, 140), .95 * saturate(1 - (end - q.x) / max(min(70 * u, end), 1)));
        const float l = (q.x - fill.y) / (26 * u); f += (1 - f) * float3(1, .82, .60) * .30 * exp(-l * l);      /* a glint runs along it: alive also when little moves */
        c = lerp(c, float4(f, 1), saturate(end - q.x + .5)); }
    return c * cover * tint.w;
}
float4 ps_light(float4 pos : SV_Position) : SV_Target { const float3 c = saturate(t0.Load(int3(pos.xy, 0)).rgb); return float4((c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4)) * life.w, 1); }
)";
struct Consts { float win[4], life[4], bar[4], fill[4], quad[4], uvs[4], tint[4], ember[72][4]; };
enum { VS_ALL, VS_QUAD, VS_EMBER, PS_SCENE, PS_PICTURE, PS_SHADE, PS_EMBER, PS_BAR, PS_LIGHT, N_SHADERS };
typedef ComPtr<ID3DBlob> Code[N_SHADERS];
void shaders(Code& code)
{
    static const char* const k_name[N_SHADERS] = { "vs_all", "vs_quad", "vs_ember", "ps_scene", "ps_picture", "ps_shade", "ps_ember", "ps_bar", "ps_light" };
    for (int i = 0; i < N_SHADERS; i++) { ComPtr<ID3DBlob> err; if (FAILED(D3DCompile(k_hlsl, sizeof k_hlsl - 1, "start", nullptr, nullptr, k_name[i], i < PS_SCENE ? "vs_4_0" : "ps_4_0", 0, 0, &code[i], &err))) fprintf(stderr, "[start] %s: %s\n", k_name[i], err ? (const char*)err->GetBufferPointer() : "?"); }
}

/* A piece of text: drawn anew only when it changes, then shown as a picture; a changed one goes and comes softly. Numbers run, so all their signs are drawn once and put
 * together: whoever asks Windows for memory while the renderer comes up (it takes its gigabyte in these moments) waits 0.1 s and more, and the whole picture stands still. */
enum { LEFT, RIGHT, MIDDLE }; constexpr wchar_t k_signs[] = L"0123456789%,of "; constexpr int N_SIGNS = 15;
struct Text { float size, base; uint32_t rgb; bool bold, soft; float space; int side; bool num; std::wstring is; float a; bool stale; float wide[N_SIGNS]; };
enum { T_HEAD, T_PERCENT, T_LINE, T_COUNT, T_ASK, T_MARK, N_TEXTS };

struct Picture {
    Art art; Code code;
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGIAdapter> adapter; bool hdr = false; float paper = 200;
    ComPtr<IDXGISwapChain1> swap; ComPtr<ID3D11RenderTargetView> back, mix; ComPtr<ID3D11ShaderResourceView> mix_v;
    ComPtr<IDCompositionDevice> dc; ComPtr<IDCompositionTarget> target; ComPtr<IDCompositionVisual> visual; ComPtr<IDCompositionEffectGroup> effect;
    ComPtr<ID3D11VertexShader> vs[PS_SCENE]; ComPtr<ID3D11PixelShader> ps[N_SHADERS]; ComPtr<ID3D11Buffer> cb; ComPtr<ID3D11BlendState> over; ComPtr<ID3D11SamplerState> clamp, wrap; ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11ShaderResourceView> face, word, shade, noise, texts; ComPtr<ID3D11Texture2D> page;
    IWICImagingFactory* wic = nullptr; ComPtr<ID2D1Factory> d2f; ComPtr<IWICBitmap> sheet; ComPtr<ID2D1RenderTarget> d2; ComPtr<ID2D1SolidColorBrush> brush; ComPtr<IDWriteFactory> dw; std::wstring font;
    int w = 0, h = 0, tw = 0, row = 0, cell = 0; float u = 1; Consts k = {};
    Text t[N_TEXTS] = { { 24, 605, 0xF2ECE4, true, true, .012f, LEFT }, { 30, 605, 0xFFFFFF, true, false, .012f, RIGHT, true }, { 17, 665, 0xCFC6BC, false, true, .01f, LEFT }, { 17, 665, 0xA99E93, false, false, .01f, RIGHT, true }, { 17, 699, 0xF2ECE4, true, true, .04f, MIDDLE }, { 14, 699, 0xCFC6BC, true, false, .02f, RIGHT } };
    struct Ember { float x, y, size, a; } ember[70];

    bool device()
    {
        const UINT fl = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;      /* one thread, no more */
        rsx_device_gate(1);     /* never in the same moment as the renderer's: the driver does not bear it (rsx_live_draw.c) */
        const bool made = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, fl, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx)) ||
            SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, fl, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
        rsx_device_gate(0); if (!made) return false;
        ComPtr<IDXGIDevice1> dx; if (FAILED(dev.As(&dx)) || FAILED(dx->GetAdapter(&adapter))) return false;
        dx->SetMaximumFrameLatency(1); dx->SetGPUThreadPriority(7); return true;      /* very little work, but on time */
    }
    ComPtr<ID3D11ShaderResourceView> texture(const std::vector<uint8_t>& px, int x_, int y_, DXGI_FORMAT f, int bpp, bool mips)
    {
        ComPtr<ID3D11ShaderResourceView> v; if (px.empty() || !x_) return v; D3D11_TEXTURE2D_DESC d = {}; d.Width = x_; d.Height = y_; d.MipLevels = mips ? 0 : 1; d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (mips ? D3D11_BIND_RENDER_TARGET : 0); d.MiscFlags = mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
        ComPtr<ID3D11Texture2D> x; if (FAILED(dev->CreateTexture2D(&d, nullptr, &x)) || FAILED(dev->CreateShaderResourceView(x.Get(), nullptr, &v))) return nullptr;
        ctx->UpdateSubresource(x.Get(), 0, nullptr, px.data(), x_ * bpp, 0); if (mips) ctx->GenerateMips(v.Get()); return v;
    }
    bool make()
    {
        for (int i = 0; i < N_SHADERS; i++) { if (!code[i]) return false; const void* p = code[i]->GetBufferPointer(); const SIZE_T n = code[i]->GetBufferSize(); if (FAILED(i < PS_SCENE ? dev->CreateVertexShader(p, n, nullptr, &vs[i]) : dev->CreatePixelShader(p, n, nullptr, &ps[i]))) return false; }
        D3D11_BUFFER_DESC b = { sizeof(Consts), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 }; D3D11_BLEND_DESC bl = {}; auto& r = bl.RenderTarget[0]; r.BlendEnable = TRUE; r.SrcBlend = r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; r.BlendOp = r.BlendOpAlpha = D3D11_BLEND_OP_ADD; r.RenderTargetWriteMask = 15;
        D3D11_SAMPLER_DESC s = {}; s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.MaxLOD = D3D11_FLOAT32_MAX; D3D11_SAMPLER_DESC sw = s; sw.AddressU = sw.AddressV = D3D11_TEXTURE_ADDRESS_WRAP; D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = D3D11_CULL_NONE; ra.DepthClipEnable = TRUE;
        if (FAILED(dev->CreateBuffer(&b, nullptr, &cb)) || FAILED(dev->CreateBlendState(&bl, &over)) || FAILED(dev->CreateSamplerState(&s, &clamp)) || FAILED(dev->CreateSamplerState(&sw, &wrap)) || FAILED(dev->CreateRasterizerState(&ra, &raster))) return false;
        face = texture(art.face, art.fw, art.fh, DXGI_FORMAT_B8G8R8A8_UNORM, 4, true); word = texture(art.word, art.ww, art.wh, DXGI_FORMAT_B8G8R8A8_UNORM, 4, true); shade = texture(art.shade, art.sw, art.sh, DXGI_FORMAT_R8_UNORM, 1, false); noise = texture(art.noise, NOISE, NOISE, DXGI_FORMAT_R8_UNORM, 1, false);
        art.face = {}; art.word = {}; art.shade = {}; art.noise = {};
        uint32_t seed = 7; auto R = [&] { seed = (uint32_t)((uint64_t)seed * 16807 % 2147483647); return seed / 2147483647.0f; };
        for (auto& e : ember) { const float q = R(); e.size = .6f + q * R() * 3.4f; e.x = .5f + (R() - .5f) * .88f; e.y = R() * .92f; e.a = .18f + R() * .62f; }
        return true;
    }
    /* The layer over the window. In HDR only when the game asks for it and the screen is in it: white as bright as in the game's menus. */
    bool layer(HWND wnd)
    {
        const char *e = getenv("LD_HDR"), *pw = getenv("LD_HDR_PAPER"); hdr = false; if (pw && *pw) paper = std::clamp((float)atof(pw), 40.0f, 1000.0f);
        if (e && *e && strcmp(e, "0")) { const HMONITOR m = MonitorFromWindow(wnd, MONITOR_DEFAULTTOPRIMARY); ComPtr<IDXGIFactory1> f; ComPtr<IDXGIAdapter1> ad;
            if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) for (UINT i = 0; f->EnumAdapters1(i, ad.ReleaseAndGetAddressOf()) == S_OK; i++) { ComPtr<IDXGIOutput> o; for (UINT j = 0; ad->EnumOutputs(j, o.ReleaseAndGetAddressOf()) == S_OK; j++) { ComPtr<IDXGIOutput6> o6; DXGI_OUTPUT_DESC1 d; if (SUCCEEDED(o.As(&o6)) && SUCCEEDED(o6->GetDesc1(&d)) && d.Monitor == m) hdr = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; } } }
        RECT r = {}; GetClientRect(wnd, &r); w = std::max(8L, r.right); h = std::max(8L, r.bottom);
        ComPtr<IDXGIFactory2> f; ComPtr<IDXGIDevice> dx; if (FAILED(adapter->GetParent(IID_PPV_ARGS(&f))) || FAILED(dev.As(&dx))) return false;
        DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = w; d.Height = h; d.Format = hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.Scaling = DXGI_SCALING_STRETCH; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        if (FAILED(f->CreateSwapChainForComposition(dev.Get(), &d, nullptr, &swap))) return false;
        if (hdr) { ComPtr<IDXGISwapChain3> s3; if (FAILED(swap.As(&s3)) || FAILED(s3->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709))) return false; }
        return SUCCEEDED(DCompositionCreateDevice(dx.Get(), IID_PPV_ARGS(&dc))) && SUCCEEDED(dc->CreateTargetForHwnd(wnd, TRUE, &target)) && SUCCEEDED(dc->CreateVisual(&visual)) && SUCCEEDED(visual->SetContent(swap.Get())) &&
               SUCCEEDED(dc->CreateEffectGroup(&effect)) && SUCCEEDED(visual->SetEffect(effect.Get())) && SUCCEEDED(target->SetRoot(visual.Get())) && sized();
    }
    bool sized()      /* everything that hangs on the window's size */
    {
        ComPtr<ID3D11Texture2D> b, x; if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&b))) || FAILED(dev->CreateRenderTargetView(b.Get(), nullptr, &back))) return false;
        if (hdr) { D3D11_TEXTURE2D_DESC d; b->GetDesc(&d); d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = 0; if (FAILED(dev->CreateTexture2D(&d, nullptr, &x)) || FAILED(dev->CreateRenderTargetView(x.Get(), nullptr, &mix)) || FAILED(dev->CreateShaderResourceView(x.Get(), nullptr, &mix_v))) return false; }
        u = std::min(h / 720.0f, w / 700.0f); row = (int)std::ceil(48 * u); cell = std::max(20, (int)std::ceil(60 * u)); tw = cell * N_SIGNS; for (auto& q : t) q.stale = true;      /* the texts' picture: one under the other; the sheet: one of them */
        D3D11_TEXTURE2D_DESC d = {}; d.Width = tw; d.Height = row * N_TEXTS; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        return SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &page)) && SUCCEEDED(dev->CreateShaderResourceView(page.Get(), nullptr, &texts)) && sheet_of(tw, row);
    }
    bool follow(int nw, int nh) { w = nw; h = nh; ctx->ClearState(); back.Reset(); ctx->Flush(); return SUCCEEDED(swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0)) && sized(); }

    bool sheet_of(int x, int y)
    {
        return SUCCEEDED(wic->CreateBitmap(x, y, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &sheet)) && SUCCEEDED(d2f->CreateWicBitmapRenderTarget(sheet.Get(), D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &d2)) &&
            SUCCEEDED(d2->CreateSolidColorBrush(D2D1::ColorF(0), &brush));
    }
    float put(const Text& x, const wchar_t* s, size_t n, int side, float at)      /* on the sheet; at: its left end, right end or middle. Returns its width */
    {
        ComPtr<IDWriteTextFormat> f; ComPtr<IDWriteTextLayout> l; ComPtr<IDWriteTextLayout1> l1; ComPtr<IDWriteTypography> ty; const DWRITE_TEXT_RANGE all = { 0, (UINT32)n }; DWRITE_LINE_METRICS lm = {}; UINT32 lines = 0; DWRITE_TEXT_METRICS m = {}; const float em = std::max(x.size * u, 11.5f);      /* readable in the smallest window too */
        if (!n || FAILED(dw->CreateTextFormat(font.c_str(), nullptr, x.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_SEMI_CONDENSED, em, L"en-us", &f)) || FAILED(dw->CreateTextLayout(s, all.length, f.Get(), 4000, 200, &l))) return 0;
        l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); if (SUCCEEDED(l.As(&l1))) l1->SetCharacterSpacing(0, x.space * em, 0, all); if (SUCCEEDED(dw->CreateTypography(&ty))) { ty->AddFontFeature({ DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1 }); l->SetTypography(ty.Get(), all); }
        l->GetLineMetrics(&lm, 1, &lines); l->GetMetrics(&m); const float wide = m.widthIncludingTrailingWhitespace, left = side == LEFT ? at : side == RIGHT ? at - wide : at - wide / 2, top = std::round(36 * u) - lm.baseline;
        if (x.bold) { brush->SetColor(D2D1::ColorF(0, .6f)); d2->DrawTextLayout(D2D1::Point2F(left, top + 2 * u), l.Get(), brush.Get()); } brush->SetColor(D2D1::ColorF(x.rgb)); d2->DrawTextLayout(D2D1::Point2F(left, top), l.Get(), brush.Get()); return wide;
    }
    bool letters()      /* once through all that draws the texts: the first use loads half a dozen DLLs, and later on that waits behind the renderer's (up to 2.5 s) */
    {
        if (!wic || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2f.GetAddressOf())) || FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf()))) return false;
        font = tm_page_font(dw.Get());
        if (!sheet_of(64, 64)) return false; d2->BeginDraw(); put(t[T_HEAD], L"S", 1, LEFT, 0); d2->EndDraw(); return true;
    }
    void write()      /* the texts that changed */
    {
        for (int i = 0; i < N_TEXTS; i++) { Text& x = t[i]; if (!x.stale) continue; x.stale = false; d2->BeginDraw(); d2->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); d2->Clear(D2D1::ColorF(0, 0));
            if (x.num) for (int c = 0; c < N_SIGNS; c++) x.wide[c] = std::round(put(x, k_signs + c, 1, LEFT, (float)(c * cell + cell / 8))); else put(x, x.is.c_str(), x.is.size(), x.side, (x.side == LEFT ? 130 : x.side == RIGHT ? 770 : 450) * u);
            d2->EndDraw(); ComPtr<IWICBitmapLock> held; UINT pitch = 0, bytes = 0; BYTE* px = nullptr; const D3D11_BOX to = { 0, (UINT)(row * i), 0, (UINT)tw, (UINT)(row * (i + 1)), 1 };
            if (SUCCEEDED(sheet->Lock(nullptr, WICBitmapLockRead, &held)) && SUCCEEDED(held->GetStride(&pitch)) && SUCCEEDED(held->GetDataPointer(&bytes, &px))) ctx->UpdateSubresource(page.Get(), 0, &to, px, pitch, 0); }
    }
    void send() { D3D11_MAPPED_SUBRESOURCE m; if (SUCCEEDED(ctx->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &k, sizeof k); ctx->Unmap(cb.Get(), 0); } }
    void shown_at(float texels) { k.tint[0] = texels < .98f; k.tint[1] = std::max(0.0f, std::log2(texels) - .4f); }      /* so many of the picture's points to one of the screen */
    void quad(int p, ID3D11ShaderResourceView* v, float x0, float y0, float x1, float y1, float a, float v0 = 0, float v1 = 1, float texels = 1, float u0 = 0, float u1 = 1)
    {
        const float q[4] = { x0, y0, x1, y1 }, s[4] = { u0, v0, u1, v1 }; memcpy(k.quad, q, 16); memcpy(k.uvs, s, 16); shown_at(texels); k.tint[3] = a; send();
        ctx->VSSetShader(vs[VS_QUAD].Get(), nullptr, 0); ctx->PSSetShader(ps[p].Get(), nullptr, 0); ctx->PSSetShaderResources(0, 1, &v); ctx->Draw(4, 0);
    }
    /* time: seconds since the first picture; done: the bar, 0..1, below 0: none */
    void draw(float time, float done)
    {
        write();
        const float in = std::min(1.0f, time / 1.2f), full[4] = { (float)w, (float)h, u, time }; memcpy(k.win, full, 16);      /* the first picture is the still: its life begins softly */
        k.life[0] = 1 + in * (.13f * std::sin(time * 1.37f) + .05f * std::sin(time * 3.31f)); k.life[1] = in; k.life[2] = hdr ? 0 : 1 / 255.0f; k.life[3] = paper / 80; shown_at(art.fw / (650 * u));
        for (int i = 0; i < 70; i++) { const Ember& e = ember[i]; const float ph = i * 2.399f, way = 1.08f; float y = e.y - time * (14 + 15 * e.size) / 720; y -= way * std::floor((y + .04f) / way);
            const float x = e.x * w + 7 * u * (std::sin(time * (.5f + .13f * (i % 5)) + ph) - std::sin(ph)), r = e.size * u / 2, rr = std::max(r, .62f), a = e.a * (1 + in * .3f * std::sin(time * (2.1f + .37f * (i % 7)) + ph)) * std::min(1.0f, (1.04f - y) / .10f) * std::min(1.0f, (y + .04f) / .05f);
            const float v[4] = { x, y * h, rr, a * r * r / (rr * rr) }; memcpy(k.ember[i], v, 16); }
        ID3D11RenderTargetView* rt = hdr ? mix.Get() : back.Get(); const D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 }; ID3D11SamplerState* sm[2] = { clamp.Get(), wrap.Get() }; ID3D11ShaderResourceView* sv[2] = { face.Get(), noise.Get() };
        ctx->ClearState(); ctx->OMSetRenderTargets(1, &rt, nullptr); ctx->RSSetViewports(1, &vp); ctx->RSSetState(raster.Get()); ctx->VSSetConstantBuffers(0, 1, cb.GetAddressOf()); ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf()); ctx->PSSetSamplers(0, 2, sm); ctx->PSSetShaderResources(0, 2, sv);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->VSSetShader(vs[VS_ALL].Get(), nullptr, 0); ctx->PSSetShader(ps[PS_SCENE].Get(), nullptr, 0); send(); ctx->Draw(3, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ctx->OMSetBlendState(over.Get(), nullptr, ~0u); ctx->VSSetShader(vs[VS_EMBER].Get(), nullptr, 0); ctx->PSSetShader(ps[PS_EMBER].Get(), nullptr, 0); ctx->DrawInstanced(4, 70, 0, 0);
        const float cx = w * .5f;
        if (word) { const float z = 430 * u / art.ww, x0 = cx - 215 * u, y0 = 470 * u + (71 * u - art.wh * z) / 2, p = SHADE_PAD * 4 * z; quad(PS_SHADE, shade.Get(), x0 - p, y0 + 3 * u - p, x0 - p + art.sw * 4 * z, y0 + 3 * u - p + art.sh * 4 * z, 1); quad(PS_PICTURE, word.Get(), x0, y0, x0 + 430 * u, y0 + art.wh * z, 1, 0, 1, 1 / z); }
        const float bx = std::round(cx - 320 * u), bw = std::round(640 * u), tx = bx - std::round(130 * u);
        for (int i = 0; i < N_TEXTS; i++) { const Text& x = t[i]; if (x.a <= 0 || x.is.empty()) continue; const float y = std::round(x.base * u) - std::round(36 * u), v0 = (float)i / (int)N_TEXTS, v1 = (float)(i + 1) / (int)N_TEXTS;
            if (i == T_MARK) { const float at = w - std::round(22 * u) - std::round(770 * u); quad(PS_PICTURE, texts.Get(), at, y, at + tw, y + row, x.a, v0, v1); continue; }      /* in the corner */
            if (!x.num) { quad(PS_PICTURE, texts.Get(), tx, y, tx + tw, y + row, x.a, v0, v1); continue; }
            const auto sign = [](wchar_t c) { const wchar_t* p = wcschr(k_signs, c); return p && c ? (int)(p - k_signs) : N_SIGNS - 1; }; float at = tx + std::round(770 * u) - cell / 8; for (const wchar_t c : x.is) at -= x.wide[sign(c)];
            for (const wchar_t c : x.is) { const int n = sign(c); if (c != L' ') quad(PS_PICTURE, texts.Get(), at, y, at + cell, y + row, x.a, v0, v1, 1, (float)n / N_SIGNS, (float)(n + 1) / N_SIGNS); at += x.wide[n]; } }
        if (done >= 0) { const float by = std::round(623 * u), bh = std::max(4.0f, std::round(14 * u)), b[4] = { bx, by, bw, bh }, f[4] = { done, -60 * u + (bw + 120 * u) * std::fmod(time, 2.7f) / 1.5f, 0, 0 }; memcpy(k.bar, b, 16); memcpy(k.fill, f, 16); quad(PS_BAR, nullptr, bx, by, bx + bw, by + bh, 1); }
        if (hdr) { rt = back.Get(); ctx->OMSetRenderTargets(1, &rt, nullptr); ctx->OMSetBlendState(nullptr, nullptr, ~0u); ctx->PSSetShaderResources(0, 1, mix_v.GetAddressOf()); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->VSSetShader(vs[VS_ALL].Get(), nullptr, 0); ctx->PSSetShader(ps[PS_LIGHT].Get(), nullptr, 0); ctx->Draw(3, 0); }
    }
    void fade(double seconds, bool out)      /* the desktop does it by itself, picture by picture, softly at both ends */
    {
        ComPtr<IDCompositionAnimation> a; const float T = (float)seconds, s = out ? -1.0f : 1.0f; if (SUCCEEDED(dc->CreateAnimation(&a)) && SUCCEEDED(a->AddCubic(0, out ? 1.0f : 0.0f, 0, s * 3 / (T * T), -s * 2 / (T * T * T))) && SUCCEEDED(a->End(seconds, out ? 0.0f : 1.0f))) effect->SetOpacity(a.Get());
        dc->Commit();
    }
    void away() { target->SetRoot(nullptr); dc->Commit(); dc->WaitForCommitCompletion(); }
};

/* ---- the bar ---- */
struct Bar {
    double at = 0, speed = 0, rate = 0, last_share = -1, last_t = 0, first_t = 0, moved = 0, pace = 1, end_from = -1, end_at = 0, end_v = 0; int step = TM_START_OPENING;
    double usual(int i) const { return i == TM_START_SHADERS && s_note.fresh ? SHADERS_NEW : s_usual[i] * pace; }
    double after(int i, double went) const { return i != TM_START_GAME || step > TM_START_SHADERS ? usual(i) : std::max(300.0, usual(i) - std::max(0.0, std::max(usual(TM_START_SHADERS), step == TM_START_SHADERS ? went : 0) - s_usual[TM_START_SHADERS] * pace)); }      /* the game has been loading beside the shaders */
    double left(const Said& s, double now)      /* ms until the start is over, as far as one can tell */
    {
        if (s.step != step) { if (step == TM_START_OPENING && !s_note.times) pace = std::clamp(std::sqrt((s.began - s_opened_at) / s_usual[0]), .7, 2.5);      /* a PC that was slow so far will be slow again */
            step = s.step; rate = 0; last_share = -1; }
        const double went = now - s.began, u = usual(step); double rest = std::max({ u - went, (s_note.times ? .25 : .75) * went, went - .9 * u });      /* the less is known, and the later it gets, the longer it may still take: the bar goes on, slower */
        if (s.share >= 0) {      /* what the last moments made of it says how fast it goes; where it began does not */
            if (last_share < 0) { last_share = s.share; last_t = first_t = moved = now; }
            else if (now - last_t > 100) { const double r = std::max(0.0, s.share - last_share) / (now - last_t), k = rate > 0 ? 1 - std::exp(-(now - last_t) / 1500) : 1; rate += (r - rate) * k; if (r > 0) moved = now; last_t = now; last_share = s.share; }
            if (rate > 0) { const double k = std::min(1.0, (now - first_t) / 700); const double tail = step == TM_START_TITLE ? TITLE_TAIL : 0; rest = rest * (1 - k) + k * std::min(std::max(60000.0, 3 * went), std::max(0.0, 1 - tail - s.share) / rate + tail * u); }
            rest = std::max(rest, 1.5 * (now - moved)); }      /* nothing comes: it may well take that long again */
        for (int i = step + 1; i < TM_START_STEPS; i++) rest += std::max(after(i, went), i == TM_START_TITLE ? .08 * (now - s_opened_at) : 0);      /* a piece is left for the last step after the longest preparation too */
        return rest;
    }
    void run(const Said& s, double now, double dt)
    {
        if (s.end) {      /* to the end, from the speed it has: in 0.2 s, longer when much is left */
            if (end_from < 0) { end_from = now - dt; end_at = at; end_v = speed; } const double T = 180 + 700 * (1 - end_at), x = std::min(1.0, (now - end_from) / T), q = 1 - x;
            at = std::max(at, (1 + 2 * x) * q * q * end_at + x * q * q * std::min(T * end_v, 3 * (1 - end_at)) + x * x * (3 - 2 * x)); return; }
        const double want = (1 - at) / std::max(150.0, left(s, now)); speed += (want - speed) * (1 - std::exp(-dt / 300)); at = std::min(at + speed * dt, .995);
    }
};

/* ---- the note beside the shaders: the graphics card and driver they were made for, and how long the last starts took here ---- */
void note_read()
{
    ComPtr<IDXGIFactory6> f; ComPtr<IDXGIAdapter1> a; DXGI_ADAPTER_DESC1 d; LARGE_INTEGER v = {};
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) for (UINT i = 0; SUCCEEDED(f->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(a.ReleaseAndGetAddressOf()))); i++)
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) { char b[96]; a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v); snprintf(b, sizeof b, "%04X:%04X driver %u.%u.%u.%u", d.VendorId, d.DeviceId, HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart)); s_note.card = b; break; }
    const char* e = getenv("RSX_SHADER_CACHE_DIR"); if (e && *e) s_note.path = std::string(e) + "\\start_note.txt";
    if (FILE* n = s_note.path.empty() ? nullptr : fopen(s_note.path.c_str(), "r")) {
        char b[128] = "", c[128] = ""; if (fgets(b, sizeof b, n)) { b[strcspn(b, "\r\n")] = 0; s_note.was = b; } double q[TM_START_STEPS] = {};
        int v = 0; if (fgets(c, sizeof c, n) && sscanf(c, "v%d %lf %lf %lf %lf", &v, &q[0], &q[1], &q[2], &q[3]) == 1 + TM_START_STEPS && v == NOTE_VERSION) { s_note.times = true; for (int i = 0; i < TM_START_STEPS; i++) if (q[i] >= 50 && q[i] <= 60000) s_usual[i] = q[i]; } fclose(n); }
    s_note.fresh = s_note.was.empty() || s_note.was != s_note.card; s_note.ready = true;
}
void note_write()
{
    if (s_note.path.empty()) return; std::string t = s_note.was + "\nv" + std::to_string(NOTE_VERSION); for (const double v : s_usual) t += " " + std::to_string((int)v); t += "\n";
    if (FILE* f = fopen(s_note.path.c_str(), "w")) { fwrite(t.data(), 1, t.size(), f); fclose(f); }
}

bool pad_down(int& there)      /* a controller's lower button or Start; there: the kind of controller that is connected (PAD_KIND_x) */
{
    static DWORD(WINAPI * get)(DWORD, XINPUT_STATE*); static bool tried, was; static int found; static double at, empty[4];
    if (!tried) { tried = true; pad_hid_start(); if (const HMODULE m = LoadLibraryExW(L"XInput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) get = (decltype(get))(void*)GetProcAddress(m, "XInputGetState"); }
    const double t = now_ms(); if (t - at < 30) { there = found; return was; } at = t; was = false; found = PAD_KIND_NONE; pad_hid_state h; int kind;
    for (DWORD i = 0; get && i < 4; i++) { XINPUT_STATE x = {}; if (t < empty[i]) continue; if (get(i, &x)) empty[i] = t + 2000 + 300 * i; else { found = PAD_KIND_XBOX; was |= (x.Gamepad.wButtons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_START)) != 0; } }      /* asking for one that is not there is slow */
    for (int i = 0; i < PAD_HID_SLOTS; i++) if (pad_hid_get(i, &h, &kind)) { found = kind; was |= (h.buttons & (HIDPAD_A | HIDPAD_START)) != 0; }
    there = found; return was;
}
std::wstring asked(const std::wstring& ask, int pad)      /* %s: the key, and the button of the controller that is there */
{
    std::wstring s = ask; const size_t i = s.find(L"%s"); if (i != s.npos) s.replace(i, 2, pad == PAD_KIND_NONE ? L"ENTER" : pad == PAD_KIND_XBOX ? L"ENTER OR A" : pad == PAD_KIND_NSW ? L"ENTER OR B" : L"ENTER OR CROSS"); return s;
}

/* The picture does not live (Wine cannot lay one over the window) or shall not (TM_START_SCREEN=2, the launcher's careful way): the window says by plain means what it is doing, on the still or on black.
   Not any more once the game shows its own pictures there. */
void words(HDC dc, int W, int H)
{
    Said s; { std::lock_guard<std::mutex> l(s_mx); s = s_said; } if (s.step >= TM_START_TITLE || s.end) return; static int pad = PAD_KIND_NONE; if (s_asked) pad_down(pad);
    const float u = std::min(H / 720.0f, W / 900.0f); int y = H - (int)(150 * u); SetBkMode(dc, TRANSPARENT); SetTextAlign(dc, TA_CENTER | TA_TOP);
    const auto say = [&](const std::wstring& t, int size, int weight, COLORREF c) {
        const HFONT f = CreateFontW(-(int)(size * u), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI"), was = (HFONT)SelectObject(dc, f);
        SetTextColor(dc, 0); TextOutW(dc, W / 2 + 1, y + 1, t.c_str(), (int)t.size()); SetTextColor(dc, c); TextOutW(dc, W / 2, y, t.c_str(), (int)t.size()); SelectObject(dc, was); DeleteObject(f); y += (int)(size * 1.4f * u); };
    say(s.head.empty() ? L"STARTING" : s.head, 26, FW_BOLD, RGB(242, 236, 228)); const bool late = s.step >= TM_START_GAME && now_ms() - s.began > 60000;
    if (s.all) say(thousands(s.done) + L" of " + thousands(s.all), 17, FW_NORMAL, RGB(207, 198, 188));
    if (late || !s.line.empty()) say(late ? L"This takes longer than usual. If it does not go on, close the window and start again." : s.line, 17, FW_NORMAL, RGB(207, 198, 188));
    if (!s.ask.empty()) say(asked(s.ask, pad), 17, FW_BOLD, RGB(242, 236, 228));
}

/* NVIDIA's mark, small in the corner, for as long as its DLSS lies beside the program: its licence asks for it on the start picture (RTX SDKs License, 7.1 b, 7.2 c). Without the file no word of it. */
std::wstring nvidia_mark()
{
    wchar_t at[MAX_PATH]; GetModuleFileNameW(nullptr, at, MAX_PATH); if (wchar_t* e = wcsrchr(at, L'\\')) wcscpy(e + 1, L"nvngx_dlss.dll");
    const HMODULE n = GetModuleHandleA("ntdll.dll"); return GetFileAttributesW(at) == INVALID_FILE_ATTRIBUTES || (n && GetProcAddress(n, "wine_get_version")) ? L"" : L"NVIDIA RTX\u2122";
}

DWORD WINAPI thread(LPVOID)
{
    SetThreadDescription(GetCurrentThread(), L"start-picture"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> wic; if (!s_plain) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)); if (wic && !picture(wic.Get(), ART_STILL, GUID_WICPixelFormat32bppBGR, 4, s_still.w, s_still.h, s_still.px)) s_still.w = 0;
    const double t_still = now_ms(); double t_art = 0, t_abc = 0, t_code = 0; bool abc = false; SetEvent(s_still_there); if (WaitForSingleObject(s_wnd_there, 0) == WAIT_OBJECT_0) InvalidateRect(s_wnd, nullptr, FALSE);      /* the window did not wait for it */
    auto p = std::make_unique<Picture>(); p->wic = wic.Get(); std::thread more([&] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); note_read(); if (!s_plain) art(wic.Get(), p->art); t_art = now_ms(); CoUninitialize(); }), text([&] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); abc = !s_plain && p->letters(); t_abc = now_ms(); CoUninitialize(); }), code([&] { if (!s_plain) shaders(p->code); t_code = now_ms(); });
    bool ok = !s_plain && p->device(); SetEvent(s_device_there); const double t_dev = now_ms(); more.join(); text.join(); code.join(); ok = ok && abc && p->make(); const double t_make = now_ms();
    while (ok && !s_closing && WaitForSingleObject(s_wnd_there, 100) != WAIT_OBJECT_0) { std::lock_guard<std::mutex> l(s_mx); if (s_said.end) ok = false; }
    ok = ok && !s_closing && p->layer(s_wnd); const double t_layer = now_ms();
    Bar bar; double t0 = 0, last = 0, beat = 0, clock = 0, out = 0, gap = 0, shown = 0, counted = 0, step_began = s_opened_at, took[TM_START_STEPS] = {}; unsigned frames = 0; bool slow = false, slow_shaders = false, pad_was = true; int step = TM_START_OPENING, pad = PAD_KIND_NONE; const std::wstring mark = nvidia_mark();
    while (ok && !s_closing) {
        Said s; { std::lock_guard<std::mutex> l(s_mx); s = s_said; }
        if (s.end && !frames) break;      /* the game was faster */
        RECT r; if (!IsWindow(s_wnd)) break;
        if (IsIconic(s_wnd) || !GetClientRect(s_wnd, &r) || r.right < 8 || r.bottom < 8) { if (s.end) break; Sleep(40); last = 0; continue; }
        if ((r.right != p->w || r.bottom != p->h) && !p->follow(r.right, r.bottom)) break;
        /* the clock goes in steps of the screen's own rhythm when the pictures come in it: an even motion, whatever the moment this thread was woken */
        const double now = now_ms(); double dt = last ? now - last : 0; last = now; if (frames > 2) gap = std::max(gap, dt); if (dt > 1 && dt < 50) { beat = beat ? beat + (dt - beat) * .05 : dt; if (std::fabs(dt - beat) < beat * .5) dt = beat; } dt = std::min(dt, 100.0);
        if (!frames) t0 = now; else { clock += dt; const double off = now - t0 - clock; if (std::fabs(off) > 150) t0 += off; else clock += off * .02; }
        if (s.step != step) { took[step] = s.began - step_began; step = s.step; step_began = s.began; slow = false; }
        const double went = now - s.began; if (!slow && !s.head.empty() && (went > 1000 || (went > 400 && s.share >= 0 && s.share < .3))) { slow = true; slow_shaders |= step == TM_START_SHADERS; }
        if (frames) bar.run(s, now, dt);
        if (s_asked) { const bool d = pad_down(pad); if (d && !pad_was && GetForegroundWindow() == s_wnd) s_pressed = true; pad_was = d; }
        Text* const t = p->t; const size_t nl = s.fail ? s.line.find(L'\n') : std::wstring::npos;
        if (s.fail && t[T_LINE].side != MIDDLE) { t[T_HEAD].side = t[T_LINE].side = t[T_COUNT].side = MIDDLE; t[T_HEAD].base = 610; t[T_LINE].base = 639; t[T_COUNT].base = 660; t[T_COUNT].rgb = t[T_LINE].rgb; t[T_COUNT].soft = true; t[T_COUNT].num = false; for (int i = 0; i < N_TEXTS; i++) t[i].stale = true; }
        const bool late = step >= TM_START_GAME && went > 60000 && !s.end;      /* it may never come */
        const std::wstring want[N_TEXTS] = { slow || s.fail ? s.head : L"STARTING", s.fail ? L"" : std::to_wstring((int)(bar.at * 100)) + L"%", s.fail ? s.line.substr(0, nl) : late ? L"This takes longer than usual. If it does not go on, close the window and start again." : slow ? s.line : L"", nl != std::wstring::npos ? s.line.substr(nl + 1) : slow && s.all && !s.fail ? thousands(s.done) + L" of " + thousands(s.all) : L"", asked(s.ask, pad), mark };
        for (int i = 0; i < N_TEXTS; i++) { Text& x = t[i];
            if (x.is == want[i]) { x.a = x.soft && frames ? std::min(1.0f, x.a + (float)dt / 160) : 1; continue; }
            if (x.soft && frames && !x.is.empty() && x.a > 0) { x.a = std::max(0.0f, x.a - (float)dt / 120); continue; }
            if (i == T_COUNT) { if (!x.is.empty() && !want[i].empty() && now - counted < 45) continue; counted = now; }      /* numbers that run: twenty a second are plenty */
            x.is = want[i]; x.stale |= !x.num; x.a = x.soft && frames ? 0.0f : 1.0f; }
        p->draw((float)(clock / 1000), s.fail ? -1 : (float)bar.at); const HRESULT hr = p->swap->Present(1, 0); if (FAILED(hr)) { fprintf(stderr, "[start] the picture stops: Present 0x%08lX\n", hr); break; }
        if (!frames++) { p->fade(.12, false); s_lives = true; shown = now_ms(); fprintf(stderr, "[start] %6.0f ms: the picture lives, %dx%d%s (ready: still %.0f, device %.0f, art %.0f, letters %.0f, shaders %.0f, all %.0f, layer %.0f)\n", shown, p->w, p->h, p->hdr ? ", HDR" : "", t_still, t_dev, t_art, t_abc, t_code, t_make, t_layer); }
        if (s.end && !out && bar.at >= 1) { out = now_ms(); p->fade(.45, true); }
        if (out && now_ms() - out > 480) break;
        if (now_ms() - now < 1.0) Sleep(2);      /* a screen that does not hold us back */
    }
    if (frames) p->away(); s_lives = false; const double t_end = now_ms(); p.reset(); wic.Reset();
    fprintf(stderr, "[start] %6.0f ms: the picture is gone (%u drawn in %.1f s, longest gap %.1f ms)\n", t_end, frames, frames ? (t_end - shown) / 1000 : 0.0, gap); fflush(stderr);
    if (!out && s_wnd) InvalidateRect(s_wnd, nullptr, FALSE);
    s_words = !out; std::wstring said; double at = 0;
    for (bool still = !out; still && !s_closing; Sleep(20)) {      /* it could not be made, or its device was lost: the window keeps the still, with words on it, until the game draws */
        Said s; { std::lock_guard<std::mutex> l(s_mx); s = s_said; } still = !s.end; if (s.step >= TM_START_TITLE || WaitForSingleObject(s_wnd_there, 0) != WAIT_OBJECT_0) continue;
        if (s_asked) { const bool d = pad_down(pad); if (d && !pad_was && GetForegroundWindow() == s_wnd) s_pressed = true; pad_was = d; }
        const double now = now_ms(); if (now - at < 300) continue; at = now; const std::wstring is = s.head + L"|" + s.line + L"|" + s.ask + L"|" + std::to_wstring(s.done) + (s.step >= TM_START_GAME && now - s.began > 60000 ? L"|late" : L""); if (is != said) { said = is; InvalidateRect(s_wnd, nullptr, FALSE); } }
    s_words = false;
    s_on = false;
    if (out > 0 && step == TM_START_TITLE) {      /* what this start took, for the next one's bar; a slower one counts less */
        took[step] = out - step_began; for (int i = 0; i < TM_START_STEPS; i++) if (took[i] > 0 && !(slow_shaders && (i == TM_START_SHADERS || i == TM_START_GAME))) s_usual[i] += (took[i] - s_usual[i]) * (!s_note.times ? 1 : took[i] < s_usual[i] ? .7 : .35); note_write(); }
    CoUninitialize(); return 0;
}

/* ---- a start that nobody sees (TM_CHECK, tm_prepare.h): its steps go to stdout, and it ends when the title's first screen to read is on the window ---- */
bool s_check; std::atomic<bool> s_check_up;
void check_step(int done) { static int at; if (done > at) { at = done; printf("start %d %d %s\n", done, TM_START_STEPS, k_step_name[done - 1]); fflush(stdout); } }
void check_open()
{
    s_check = true; _putenv_s("PS3_MUTE", "1"); _putenv_s("PS3_FULLSCREEN", "0"); _putenv_s("LD_PSO_PREWARM", "1");      /* what the title draws later is not waited for, and not noted as made */
    g_rsx_start.window = [](void*) {};      /* it stays hidden */
    g_rsx_start.pipelines = [](unsigned done, unsigned all, double) { check_step(all ? TM_START_SHADERS : TM_START_GAME); static unsigned was = ~0u; if (all && done != was) { was = done; printf("shaders %u %u\n", done, all); fflush(stdout); } };
    g_rsx_start.presented = [](unsigned draws) { check_step(TM_START_TITLE); static int n; if (s_check_up && draws && ++n == 3) { check_step(TM_START_STEPS); printf("up\n"); gone(0); } };
}

/* ---- the window's side (its own thread) ---- */
int on_paint(void* w, void* hdc)
{
    HDC dc = (HDC)hdc; RECT r; if (!GetClientRect((HWND)w, &r) || r.right <= 0 || r.bottom <= 0) return 1; const int W = r.right, H = r.bottom;
    if (s_on && s_words && !s_lives) {      /* drawn beside the window first: it does not flicker */
        if (const HDC m = CreateCompatibleDC(dc)) { const HBITMAP b = CreateCompatibleBitmap(dc, W, H); const HGDIOBJ was = SelectObject(m, b); s_words = false; on_paint(w, m); s_words = true; words(m, W, H); BitBlt(dc, 0, 0, W, H, m, 0, 0, SRCCOPY); SelectObject(m, was); DeleteObject(b); DeleteDC(m); return 1; } }
    if (!s_on || s_lives || WaitForSingleObject(s_still_there, 0) != WAIT_OBJECT_0 || !s_still.w) { FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
    /* as high as the window; what is left at the sides (or under it, in a narrow window) is its last column or row, drawn out: dark there */
    const float u = std::min(H / 720.0f, W / 700.0f), k = 720 * u / s_still.h; const int dw = (int)std::lround(s_still.w * k), dh = std::min(H, (int)std::lround(720 * u)), x = (W - dw) / 2;
    BITMAPINFO b = {}; b.bmiHeader = { sizeof(BITMAPINFOHEADER), s_still.w, -s_still.h, 1, 32, BI_RGB }; auto put = [&](int dx, int dy, int w_, int h_, int sx, int sy, int sw, int sh) { StretchDIBits(dc, dx, dy, w_, h_, sx, sy, sw, sh, s_still.px.data(), &b, DIB_RGB_COLORS, SRCCOPY); };
    SetStretchBltMode(dc, COLORONCOLOR); if (x > 0) { put(0, 0, x, dh, 0, 0, 1, s_still.h); put(x + dw, 0, W - x - dw, dh, s_still.w - 1, 0, 1, s_still.h); } if (dh < H) put(0, dh, W, H - dh, 0, 0, s_still.w, 1);
    SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, nullptr); put(x, 0, dw, dh, 0, 0, s_still.w, s_still.h); return 1;
}
void on_window(void* w)
{
    const HWND h = (HWND)w; BOOL hide = TRUE, dark = TRUE; WaitForSingleObject(s_still_there, 300); s_wnd_thread = GetCurrentThreadId();
    DwmSetWindowAttribute(h, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);      /* a dark picture wants a dark title bar */
    DwmSetWindowAttribute(h, DWMWA_CLOAK, &hide, sizeof hide); ShowWindow(h, SW_SHOWDEFAULT);      /* as the starter wants its first window; left for later, "hidden" (a script's way) would hide it at the first Alt+Enter */
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW); UpdateWindow(h); GdiFlush(); hide = FALSE; DwmSetWindowAttribute(h, DWMWA_CLOAK, &hide, sizeof hide);      /* on the screen only once it is painted */
    fprintf(stderr, "[start] %6.0f ms: the window (the program began at %.0f)\n", now_ms(), s_opened_at); s_wnd = h; SetEvent(s_wnd_there);
}
int on_key(unsigned vk, int again)
{
    if (!s_on) return 0; const bool go = vk == VK_RETURN || vk == VK_SPACE; if (go && s_asked && !again) s_pressed = true;
    return go || vk == VK_ESCAPE;      /* none of them ends the start by accident; Alt+Enter and F11 go on to tm_mouse.cpp */
}
int on_close(void* w)      /* nothing of the game runs yet that wants a goodbye: gone at once */
{
    if (!s_on) return 0; s_closing = true; ShowWindow((HWND)w, SW_HIDE); fprintf(stderr, "[start] %6.0f ms: closed while starting\n", now_ms());
    for (int i = 0; i < 200 && ps3_savedata_busy(); i++) Sleep(10);
    gone(s_said.fail ? (UINT)s_fail_code : 0); return 1;
}
void on_pipelines(unsigned done, unsigned all, double share)      /* 0, 0: the start goes on, whether all are made or not */
{
    static bool begun; if (!s_on) return; if (!all) { tm_start_key(nullptr); tm_start_step(TM_START_GAME); return; }
    if (!begun) { begun = true; for (int i = 0; i < 100 && !s_note.ready; i++) Sleep(5);
        tm_start_step(TM_START_SHADERS); tm_start_text("PREPARING SHADERS", s_note.was.empty() && !s_note.times ? "First start: this happens only once." : !s_note.was.empty() && s_note.was != s_note.card ? "Your graphics driver is new: preparing them again." : "This can take a moment."); }
    { std::lock_guard<std::mutex> l(s_mx); s_said.done = done; s_said.all = all; } tm_start_share(share); if (done >= all && !s_note.card.empty()) s_note.was = s_note.card;
}
int on_now(int ask) { if (!s_on) return 0; tm_start_key(ask ? "PRESS %s TO PLAY NOW" : nullptr); return tm_start_key_pressed(); }      /* 1: he does not want to wait for them */
void on_presented(unsigned draws)      /* first black pictures, then the title's logo with a clock that often stands still. The start is over with its first screen to read (hle_extra.cpp says so), and 20 s after the logo should nobody have said it */
{
    static double logo; if (!s_on) return; tm_start_step(TM_START_TITLE); if (!draws) return; const double t = now_ms(); if (!logo) logo = t; else if (t - logo > 20000) tm_start_end();
}
}

void tm_start_open(void)
{
    if (const char* c = getenv("TM_CHECK"); c && atoi(c)) { check_open(); return; }
    s_opened = true; g_rsx_start.paint = on_paint; const char* e = getenv("TM_START_SCREEN"); if (e && !atoi(e)) return;      /* the window is black */ s_plain = e && atoi(e) == 2;
    if (const auto f = (BOOL(WINAPI*)(HANDLE))(void*)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext")) { const char* d = getenv("PS3_DPI_AWARE"); if (!d || atoi(d)) f((HANDLE)(INT_PTR)-4); }      /* before anything here asks for a size (rsx_null_backend.c) */
    s_wnd_there = CreateEventW(nullptr, TRUE, FALSE, nullptr); s_still_there = CreateEventW(nullptr, TRUE, FALSE, nullptr); s_device_there = CreateEventW(nullptr, TRUE, FALSE, nullptr); s_said.began = s_opened_at = now_ms(); s_on = true;
    g_rsx_start.window = on_window; g_rsx_start.key = on_key; g_rsx_start.close = on_close; g_rsx_start.pipelines = on_pipelines; g_rsx_start.now = on_now; g_rsx_start.presented = on_presented;
    if (const HANDLE h = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(h); else { SetEvent(s_still_there); s_on = false; }
}
int tm_start_on(void) { return s_on; }
void tm_start_device_wait(unsigned ms) { if (s_on && s_device_there) WaitForSingleObject(s_device_there, ms); }
void tm_start_step(tm_start_step_id step)
{
    if (!s_on) return; const double t = now_ms(); { std::lock_guard<std::mutex> l(s_mx); if ((int)step <= s_said.step || s_said.fail) return; s_said.step = step; s_said.began = t; s_said.share = -1; s_said.done = s_said.all = 0; s_said.head.clear(); s_said.line.clear(); }
    fprintf(stderr, "[start] %6.0f ms: %s\n", t, k_step_name[step]);
}
void tm_start_share(double done) { std::lock_guard<std::mutex> l(s_mx); s_said.share = std::clamp(done, std::max(0.0, s_said.share), 1.0); }
void tm_start_count(unsigned done, unsigned all) { { std::lock_guard<std::mutex> l(s_mx); s_said.done = done; s_said.all = all; } tm_start_share(all ? std::min(1.0, (double)done / all) : 0); }
void tm_start_text(const char* head, const char* line) { std::lock_guard<std::mutex> l(s_mx); if (s_said.fail) return; s_said.head = wide(head); s_said.line = wide(line); }
void tm_start_key(const char* ask) { std::lock_guard<std::mutex> l(s_mx); const std::wstring w = wide(ask); if (w == s_said.ask) return; s_said.ask = w; s_pressed = false; s_asked = !w.empty(); }
int  tm_start_key_pressed(void) { return s_pressed.exchange(false); }
void tm_start_end(void) { if (s_check) { s_check_up = true; return; } { std::lock_guard<std::mutex> l(s_mx); if (s_said.end || s_said.fail) return; s_said.end = true; } if (s_on) fprintf(stderr, "[start] %6.0f ms: the game's picture\n", now_ms()); }
void tm_start_fail(const char* head, const char* line, int code)
{
    s_fail_code = code; fprintf(stderr, "[start] %s: %s\n", head, line); fflush(stderr); if (s_check) { printf("failed %s: %s\n", head, line); gone((UINT)code); }
    if (!s_opened) return;
    { std::lock_guard<std::mutex> l(s_mx); s_said.fail = true; s_said.end = false; s_said.head = wide(head); s_said.line = wide(line); } tm_start_key("PRESS %s TO CLOSE");
    const auto wait = [] { MSG m; MsgWaitForMultipleObjects(0, nullptr, FALSE, 30, QS_ALLINPUT); while (GetCurrentThreadId() == s_wnd_thread && PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); } };
    for (const double t = now_ms(); s_on && !s_lives && !s_words && now_ms() - t < 4000;) wait();      /* a start can fail before the picture is there */
    if (!s_lives) MessageBoxW(nullptr, (wide(head) + L"\n\n" + wide(line)).c_str(), L"Calypso - Twisted Metal", MB_ICONWARNING); else while (s_lives && IsWindow(s_wnd) && !tm_start_key_pressed()) wait();
    gone((UINT)code);
}
#else
#include <stdio.h>
#include "tm_start_screen.h"
/* no picture yet */
int  tm_start_on(void) { return 0; }
void tm_start_device_wait(unsigned) {}
void tm_start_share(double) {}
void tm_start_end(void) {}
void tm_start_fail(const char* head, const char* line, int) { fprintf(stderr, "[start] %s: %s\n", head, line); }
#endif

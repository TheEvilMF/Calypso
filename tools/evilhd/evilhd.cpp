// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// evilhd: builds Calypso's "Evil HD" texture pack on the player's own PC, from the textures the game itself loaded
// (the renderer's LD_TEX_DUMP files: DXT1/3/5 level 0, named <content hash>_<w>x<h>.dds).
//
//   evilhd bake <dump dir> <pack dir> [--esrgan <realesrgan-ncnn-vulkan.exe>] [--work <dir>] [--grain 0.8] [--clean 1]
//   --clean 1: afterwards, delete the dumps the pack now covers (made, or ruled out as even)
//   --tile 256: how large a piece of a picture the upscaler takes at once (smaller = less memory of the graphics card)
//   --uses <uses.txt>: what each texture is for (evilhd_from_files.py), --originals <dir>: where the originals of their normal maps lie
//   --x4 <dir>: keep the upscaler's pictures there and use them again (for tests of the recipe)
//   --quiet 1: beside other work: half of the processor's threads, the graphics card's lowest priority
//   --part 40: so many textures in one go, then the next ones: what is made stays when it is ended in the middle
//   EVILHD_WAY=own: Direct3D instead of Real-ESRGAN's program (dxup.h); EVILHD_WARP=1: on the processor
//   Ends with 0 = all made, 1 = some not (or files are there but none could be looked at), 3 = the upscaler made nothing at all.
//   evilhd try <realesrgan-ncnn-vulkan.exe> <work dir>: does the upscaler run on this PC? 0 = yes, 3 = no
//   evilhd check <dump dir> <pack dir>: how far each pack picture is from its original (one line each)
//
// For every dumped texture not yet in the pack:
//   1. decode the DXT blocks. Surfaces of the world and the cars, and their normal maps (purple: red and blue high and alike, green lower):
//      recipe3.h, and the masks (numbers there). The rest, HUD and menus, as follows (the HUD's symbols want BC7 in mode 6 and exactly 2x);
//   2. Real-ESRGAN x4plus makes a 4x picture (alpha too);
//   3. the finish: the 4x picture boxed down to 2x, plus <grain> x the original's own grain
//      (the original minus its 3x3 blur, both scaled to 2x) so surfaces keep their texture instead of looking painted;
//      then the original's own colours, averaged over small patches (the upscaler shifts them);
//   4. BC7 with all mip levels (DX10 .dds) into the pack, where the renderer (LD_EVIL_HD=<pack dir>) finds it by name.
// Every path is UTF-8 inside and wide towards Windows: folders with foreign letters work.
// PNGs go through Windows' own imaging component (WIC). Nothing leaves the PC.
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <winioctl.h>
#include <wincodec.h>
#include <io.h>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <map>
#include "bc7_enc.h"
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

struct Image { uint32_t w = 0, h = 0; std::vector<uint8_t> px; };   // RGBA8, rows packed

static std::wstring widen(const std::string& s)
{
    std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L' ');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size()); return w;
}
static std::string narrow(const wchar_t* w)
{
    std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr), ' ');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], (int)s.size(), nullptr, nullptr); s.pop_back(); return s;
}
static std::vector<uint8_t> read_file(const std::string& p)
{
    std::vector<uint8_t> d; FILE* f = _wfopen(widen(p).c_str(), L"rb"); if (!f) return d;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 0) { d.resize((size_t)n); if (fread(d.data(), 1, d.size(), f) != d.size()) d.clear(); }
    fclose(f); return d;
}
/* Under another name first, on the disc before it is renamed: whole files only, also after a power cut. */
static bool write_file(const std::string& p, const void* d, size_t n)
{
    const std::wstring to = widen(p), tmp = to + L".tmp"; FILE* f = _wfopen(tmp.c_str(), L"wb"); if (!f) return false;
    bool ok = fwrite(d, 1, n, f) == n && !fflush(f) && !_commit(_fileno(f)); if (fclose(f)) ok = false;
    ok = ok && MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
static bool exists(const std::string& p) { return GetFileAttributesW(widen(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool remove_file(const std::string& p) { return DeleteFileW(widen(p).c_str()) != 0; }
static void make_dir(const std::string& p) { CreateDirectoryW(widen(p).c_str(), nullptr); }

// ---- DXT decode ---------------------------------------------------------------------------------------------
static void c565(int c, int& r, int& g, int& b) { r = (c >> 11 & 31) * 255 / 31; g = (c >> 5 & 63) * 255 / 63; b = (c & 31) * 255 / 31; }
static bool decode_dds(const std::vector<uint8_t>& d, Image& im)
{
    if (d.size() < 128 || memcmp(d.data(), "DDS ", 4)) return false;
    uint32_t h, w; memcpy(&h, &d[12], 4); memcpy(&w, &d[16], 4);
    const std::string fcc((const char*)&d[84], 4);
    const int bs = fcc == "DXT1" ? 8 : (fcc == "DXT3" || fcc == "DXT5") ? 16 : 0;
    if (!bs || !w || !h) return false;
    const uint32_t bw = std::max(1u, (w + 3) / 4), bh = std::max(1u, (h + 3) / 4);
    if (d.size() < 128 + (size_t)bw * bh * bs) return false;
    im.w = w; im.h = h; im.px.assign((size_t)w * h * 4, 0);
    size_t pos = 128; int pr[4], pg[4], pb[4], al[8];
    for (uint32_t by = 0; by < bh; by++) for (uint32_t bx = 0; bx < bw; bx++, pos += bs) {
        const uint8_t* b = &d[pos]; const uint8_t* cb = b + (bs - 8);
        uint64_t abits = 0, a3 = 0;
        if (fcc == "DXT5") { al[0] = b[0]; al[1] = b[1];
            if (al[0] > al[1]) for (int i = 0; i < 6; i++) al[2 + i] = ((6 - i) * al[0] + (i + 1) * al[1]) / 7;
            else { for (int i = 0; i < 4; i++) al[2 + i] = ((4 - i) * al[0] + (i + 1) * al[1]) / 5; al[6] = 0; al[7] = 255; }
            for (int i = 0; i < 6; i++) abits |= (uint64_t)b[2 + i] << (8 * i); }
        if (fcc == "DXT3") for (int i = 0; i < 8; i++) a3 |= (uint64_t)b[i] << (8 * i);
        const int c0 = cb[0] | cb[1] << 8, c1 = cb[2] | cb[3] << 8; const uint32_t idx = cb[4] | cb[5] << 8 | cb[6] << 16 | (uint32_t)cb[7] << 24;
        c565(c0, pr[0], pg[0], pb[0]); c565(c1, pr[1], pg[1], pb[1]); const bool four = c0 > c1 || bs == 16;
        if (four) { pr[2] = (2 * pr[0] + pr[1]) / 3; pg[2] = (2 * pg[0] + pg[1]) / 3; pb[2] = (2 * pb[0] + pb[1]) / 3;
                    pr[3] = (pr[0] + 2 * pr[1]) / 3; pg[3] = (pg[0] + 2 * pg[1]) / 3; pb[3] = (pb[0] + 2 * pb[1]) / 3; }
        else { pr[2] = (pr[0] + pr[1]) / 2; pg[2] = (pg[0] + pg[1]) / 2; pb[2] = (pb[0] + pb[1]) / 2; pr[3] = pg[3] = pb[3] = 0; }
        for (int py = 0; py < 4; py++) for (int px = 0; px < 4; px++) {
            const uint32_t x = bx * 4 + px, y = by * 4 + py; if (x >= w || y >= h) continue;
            const int k = py * 4 + px, i = (int)(idx >> (2 * k) & 3);
            const int a = fcc == "DXT5" ? al[abits >> (3 * k) & 7] : fcc == "DXT3" ? (int)(a3 >> (4 * k) & 15) * 17 : (!four && i == 3 ? 0 : 255);
            uint8_t* o = &im.px[((size_t)y * w + x) * 4]; o[0] = (uint8_t)pr[i]; o[1] = (uint8_t)pg[i]; o[2] = (uint8_t)pb[i]; o[3] = (uint8_t)a;
        }
    }
    return true;
}
static bool is_normal_map(const Image& im)
{
    double r = 0, g = 0, b = 0; const size_t n = (size_t)im.w * im.h;
    for (size_t i = 0; i < n; i++) { r += im.px[i * 4]; g += im.px[i * 4 + 1]; b += im.px[i * 4 + 2]; }
    r /= n; g /= n; b /= n;
    return r > 120 && b > 120 && std::fabs(r - b) < 50 && g < 0.82 * std::min(r, b);
}

// ---- PNG through WIC ----------------------------------------------------------------------------------------
static IWICImagingFactory* wic()
{
    static IWICImagingFactory* f = nullptr;
    if (!f) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    return f;
}
static void swap_rb(std::vector<uint8_t>& px) { for (size_t i = 0; i + 3 < px.size(); i += 4) std::swap(px[i], px[i + 2]); }
/* BGRA on the wire: every WIC PNG encoder and converter takes it (RGBA is not universal) */
static bool write_png(const std::string& path, const Image& im0)
{
    Image im = im0; swap_rb(im.px);
    IWICStream* st = nullptr; IWICBitmapEncoder* enc = nullptr; IWICBitmapFrameEncode* fr = nullptr; bool ok = false;
    if (SUCCEEDED(wic()->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(widen(path).c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(wic()->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(im.w, im.h))) {
        WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(fr->SetPixelFormat(&pf)) && pf == GUID_WICPixelFormat32bppBGRA &&
            SUCCEEDED(fr->WritePixels(im.h, im.w * 4, (UINT)im.px.size(), (BYTE*)im.px.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit()))
            ok = true;
    }
    if (fr) fr->Release(); if (enc) enc->Release(); if (st) st->Release();
    return ok;
}
static bool read_png(const std::string& path, Image& im)
{
    IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICFormatConverter* cv = nullptr; bool ok = false;
    if (SUCCEEDED(wic()->CreateDecoderFromFilename(widen(path).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(wic()->CreateFormatConverter(&cv)) &&
        SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0; cv->GetSize(&w, &h); im.w = w; im.h = h; im.px.resize((size_t)w * h * 4);
        ok = SUCCEEDED(cv->CopyPixels(nullptr, w * 4, (UINT)im.px.size(), im.px.data()));
        if (ok) swap_rb(im.px);
    }
    if (cv) cv->Release(); if (fr) fr->Release(); if (dec) dec->Release();
    return ok;
}

// ---- the finish: 4x boxed to 2x + grain of the original ---------------------------------------------------------
static double bil(const Image& im, const std::vector<uint8_t>& p, double x, double y, int c)
{
    x = std::max(0.0, std::min(im.w - 1.001, x)); y = std::max(0.0, std::min(im.h - 1.001, y));
    const int x0 = (int)x, y0 = (int)y; const double fx = x - x0, fy = y - y0;
    auto at = [&](int xx, int yy) { return (double)p[((size_t)yy * im.w + xx) * 4 + c]; };
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}
static Image finish(const Image& o, const Image& x4, double grain)
{
    const uint32_t w = o.w, h = o.h, W = w * 2, H = h * 2;
    std::vector<uint8_t> blur(o.px.size());
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) for (int c = 0; c < 4; c++) {
        int s = 0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const int yy = std::max(0, std::min((int)h - 1, (int)y + dy)), xx = std::max(0, std::min((int)w - 1, (int)x + dx));
            s += o.px[((size_t)yy * w + xx) * 4 + c]; }
        blur[((size_t)y * w + x) * 4 + c] = (uint8_t)(s / 9); }
    Image r; r.w = W; r.h = H; r.px.resize((size_t)W * H * 4);
    std::vector<float> f((size_t)W * H * 4);
    const uint32_t XW = x4.w;
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) {
        const double sx = (x + 0.5) / 2 - 0.5, sy = (y + 0.5) / 2 - 0.5;
        for (int c = 0; c < 4; c++) {
            auto q = [&](uint32_t xx, uint32_t yy) { return (double)x4.px[((size_t)std::min(yy, x4.h - 1) * XW + std::min(xx, XW - 1)) * 4 + c]; };
            const double box = (q(2 * x, 2 * y) + q(2 * x + 1, 2 * y) + q(2 * x, 2 * y + 1) + q(2 * x + 1, 2 * y + 1)) / 4.0;
            const double v = c == 3 ? box : box + grain * (bil(o, o.px, sx, sy, c) - bil(o, blur, sx, sy, c));
            f[((size_t)y * W + x) * 4 + c] = (float)v;
        }
    }
    // The upscaler does not keep a picture's average colour (up to 13 of 255 off, a different amount per channel: a warm
    // road came out grey). What it is off by around each pixel -- the original minus the new picture brought back to the
    // original's size, averaged over 9x9 so that only the tint is corrected, not the added detail -- is put back.
    const int R = 4; const size_t N = (size_t)w * h;
    std::vector<float> d(N * 3), t(N * 3);
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
        auto q = [&](uint32_t xx, uint32_t yy) { return std::max(0.0f, std::min(255.0f, f[((size_t)yy * W + xx) * 4 + c])); };
        d[((size_t)y * w + x) * 3 + c] = (float)o.px[((size_t)y * w + x) * 4 + c] -
            (q(2 * x, 2 * y) + q(2 * x + 1, 2 * y) + q(2 * x, 2 * y + 1) + q(2 * x + 1, 2 * y + 1)) / 4.0f; }
    auto line = [&](const std::vector<float>& in, std::vector<float>& to, size_t at, size_t step, int n) {   // running mean
        double s = 0; for (int k = -R; k <= R; k++) s += in[at + step * std::max(0, std::min(n - 1, k))];
        for (int k = 0; k < n; k++) { to[at + step * k] = (float)(s / (2 * R + 1));
            s += in[at + step * std::min(n - 1, k + R + 1)] - in[at + step * std::max(0, k - R)]; } };
    for (uint32_t y = 0; y < h; y++) for (int c = 0; c < 3; c++) line(d, t, (size_t)y * w * 3 + c, 3, (int)w);
    for (uint32_t x = 0; x < w; x++) for (int c = 0; c < 3; c++) line(t, d, (size_t)x * 3 + c, (size_t)w * 3, (int)h);
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) {
        const float sx = std::max(0.0f, std::min((float)w - 1, (x + 0.5f) / 2 - 0.5f)), sy = std::max(0.0f, std::min((float)h - 1, (y + 0.5f) / 2 - 0.5f));
        const uint32_t x0 = (uint32_t)sx, y0 = (uint32_t)sy, x1 = std::min(w - 1, x0 + 1), y1 = std::min(h - 1, y0 + 1);
        const float fx = sx - x0, fy = sy - y0;
        for (int c = 0; c < 4; c++) {
            float v = f[((size_t)y * W + x) * 4 + c];
            if (c < 3) { auto e = [&](uint32_t xx, uint32_t yy) { return d[((size_t)yy * w + xx) * 3 + c]; };
                v += (e(x0, y0) * (1 - fx) + e(x1, y0) * fx) * (1 - fy) + (e(x0, y1) * (1 - fx) + e(x1, y1) * fx) * fy; }
            r.px[((size_t)y * W + x) * 4 + c] = (uint8_t)std::max(0.0f, std::min(255.0f, std::round(v)));
        }
    }
    return r;
}

// ---- BC7 .dds with mips ------------------------------------------------------------------------------------------
static Image half(const Image& lv)
{
    Image n; n.w = std::max(1u, lv.w / 2); n.h = std::max(1u, lv.h / 2); n.px.resize((size_t)n.w * n.h * 4);
    for (uint32_t y = 0; y < n.h; y++) for (uint32_t x = 0; x < n.w; x++) for (int c = 0; c < 4; c++) {
        const uint32_t x0 = std::min(lv.w - 1, 2 * x), x1 = std::min(lv.w - 1, 2 * x + 1), y0 = std::min(lv.h - 1, 2 * y), y1 = std::min(lv.h - 1, 2 * y + 1);
        n.px[((size_t)y * n.w + x) * 4 + c] = (uint8_t)((lv.px[((size_t)y0 * lv.w + x0) * 4 + c] + lv.px[((size_t)y0 * lv.w + x1) * 4 + c] +
                                                          lv.px[((size_t)y1 * lv.w + x0) * 4 + c] + lv.px[((size_t)y1 * lv.w + x1) * 4 + c] + 2) / 4); }
    return n;
}
// original: the levels smaller than it go back to it, each a little more (what makes the ground deep near by would only glitter far away)
static bool write_bc7(const std::string& path, const Image& top, const Image* original = nullptr, float keep = .8f)
{
    uint32_t mips = 1; for (uint32_t m = std::max(top.w, top.h); m > 1; m >>= 1) mips++;
    std::vector<uint8_t> out(148, 0);
    const uint32_t hdr[7] = {124, 0x1007 | 0x20000 | 0x80000, top.h, top.w, ((top.w + 3) / 4) * 16 * ((top.h + 3) / 4), 0, mips};
    memcpy(&out[0], "DDS ", 4); memcpy(&out[4], hdr, sizeof hdr);
    { const uint32_t pf[3] = {32, 4, 0x30315844u}; memcpy(&out[4 + 18 * 4], pf, sizeof pf); }
    { const uint32_t caps = 0x1000 | 0x400000 | 0x8; memcpy(&out[4 + 26 * 4], &caps, 4); }
    { const uint32_t dx10[5] = {98, 3, 0, 1, 0}; memcpy(&out[128], dx10, sizeof dx10); }
    Image lv = top, o; float mine = 1;
    for (uint32_t m = 0; m < mips; m++) {
        std::vector<uint8_t> blocks((size_t)((lv.w + 3) / 4) * ((lv.h + 3) / 4) * 16);
        if (original && lv.w == original->w && lv.h == original->h) o = *original;
        Image both; if (mine < 1) { both = lv; for (size_t i = 0; i < both.px.size(); i++) if (i % 4 != 3) both.px[i] = (uint8_t)std::lround(mine * lv.px[i] + (1 - mine) * o.px[i]); }
        encode_rows((mine < 1 ? both : lv).px.data(), lv.w, lv.h, lv.w * 4, 0, (lv.h + 3) / 4, blocks.data());
        out.insert(out.end(), blocks.begin(), blocks.end());
        if (lv.w == 1 && lv.h == 1) break;
        lv = half(lv); if (o.w) { o = half(o); mine *= keep; }
    }
    return write_file(path, out.data(), out.size());
}

#include "recipe3.h"

static std::vector<std::string> list(const std::string& dir, const char* pat)
{
    std::vector<std::string> v; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(widen(dir + "\\" + pat).c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do v.push_back(narrow(fd.cFileName)); while (FindNextFileW(h, &fd)); FindClose(h); }
    return v;
}

// ---- check: every pack picture against its original --------------------------------------------------------------
// One mip level of a pack file (BC7 as write_bc7 makes it: mode 6 only).
static bool read_bc7(const std::vector<uint8_t>& d, uint32_t level, Image& im)
{
    if (d.size() < 148 || memcmp(d.data(), "DDS ", 4) || memcmp(&d[84], "DX10", 4)) return false;
    uint32_t h, w, mips; memcpy(&h, &d[12], 4); memcpy(&w, &d[16], 4); memcpy(&mips, &d[28], 4);
    if (level >= mips) return false;
    size_t at = 148;
    for (uint32_t m = 0; m < level; m++) { at += (size_t)((w + 3) / 4) * ((h + 3) / 4) * 16; w = std::max(1u, w / 2); h = std::max(1u, h / 2); }
    if (at + (size_t)((w + 3) / 4) * ((h + 3) / 4) * 16 > d.size()) return false;
    im.w = w; im.h = h; im.px.assign((size_t)w * h * 4, 0);
    for (uint32_t by = 0; by < (h + 3) / 4; by++) for (uint32_t bx = 0; bx < (w + 3) / 4; bx++, at += 16) {
        uint64_t v[2]; memcpy(v, &d[at], 16);
        if ((v[0] & 0x7F) != 0x40) return false;
        int pos = 7; auto get = [&](int n) { uint64_t x = pos < 64 ? v[0] >> pos : v[1] >> (pos - 64); if (pos < 64 && pos + n > 64) x |= v[1] << (64 - pos); pos += n; return (int)(x & ((1u << n) - 1)); };
        int e[2][4]; for (int c = 0; c < 4; c++) { e[0][c] = get(7) * 2; e[1][c] = get(7) * 2; }
        const int p0 = get(1), p1 = get(1); for (int c = 0; c < 4; c++) { e[0][c] |= p0; e[1][c] |= p1; }
        for (int i = 0; i < 16; i++) { const int k = kWeights[get(i ? 4 : 3)]; const uint32_t x = bx * 4 + i % 4, y = by * 4 + i / 4; if (x >= w || y >= h) continue;
            for (int c = 0; c < 4; c++) im.px[((size_t)y * w + x) * 4 + c] = (uint8_t)(((64 - k) * e[0][c] + k * e[1][c] + 32) >> 6); }
    }
    return true;
}
// Prints a line for each picture: <name> <mean difference per channel r g b a> <largest difference of an 8x8 patch: colour, alpha> <share of
// texels that are see-through in one and solid in the other> [normal map]. The pack's level 1 has the original's size.
static int check(const std::string& dumps, const std::string& pack)
{
    std::atomic<size_t> next{0}, bad{0}; const auto files = list(pack, "*.dds"); std::vector<std::string> line(files.size());
    std::vector<std::thread> th;
    for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency() / 3); t++) th.emplace_back([&] {
        for (size_t i; (i = next++) < files.size(); ) {
            const auto src = read_file(dumps + "\\" + files[i]); if (src.empty()) { line[i] = files[i] + " no original"; continue; }
            Image o, n; char b[400];
            if (!decode_dds(src, o) || !read_bc7(read_file(pack + "\\" + files[i]), 1, n) || o.w != n.w || o.h != n.h) { line[i] = files[i] + " UNREADABLE"; bad++; continue; }
            double mean[4] = {0, 0, 0, 0}, worst[2] = {0, 0}; size_t cut = 0; const size_t N = (size_t)o.w * o.h;
            for (uint32_t y = 0; y < o.h; y += 8) for (uint32_t x = 0; x < o.w; x += 8) {
                int s[4] = {0, 0, 0, 0}, m = 0;
                for (uint32_t yy = y; yy < std::min(o.h, y + 8); yy++) for (uint32_t xx = x; xx < std::min(o.w, x + 8); xx++, m++) {
                    const uint8_t* a = &o.px[((size_t)yy * o.w + xx) * 4], *q = &n.px[((size_t)yy * o.w + xx) * 4];
                    for (int c = 0; c < 4; c++) s[c] += q[c] - a[c];
                    if ((a[3] < 64 && q[3] > 192) || (a[3] > 192 && q[3] < 64)) cut++; }
                for (int c = 0; c < 4; c++) { mean[c] += s[c]; double& w = worst[c == 3]; w = std::max(w, std::fabs((double)s[c] / m)); } }
            snprintf(b, sizeof b, "%s %.1f %.1f %.1f %.1f %.1f %.1f %.4f%s", files[i].c_str(), mean[0] / N, mean[1] / N, mean[2] / N, mean[3] / N, worst[0], worst[1], (double)cut / N, is_normal_map(o) ? " normal map" : "");
            line[i] = b;
        } });
    for (auto& t : th) t.join();
    for (auto& l : line) puts(l.c_str());
    return bad ? 1 : 0;
}

// The 4x picture brought back to the original's size is the original, a little tinted (13 of 255 at most). A graphics card without
// memory gives black or torn pictures and no error: those are not taken.
static thread_local double g_off;      // how far the last one was off, of 255
static bool same_picture(const Image& o, const Image& x4)
{
    double off = 0;
    for (uint32_t y = 0; y < o.h; y++) for (uint32_t x = 0; x < o.w; x++) for (int c = 0; c < 3; c++) {
        int s = 0; for (int k = 0; k < 16; k++) s += x4.px[((size_t)(y * 4 + k / 4) * x4.w + x * 4 + k % 4) * 4 + c];
        off += std::abs(s / 16.0 - o.px[((size_t)y * o.w + x) * 4 + c]); }
    g_off = off / ((double)o.w * o.h * 3); return g_off < 40;
}

// ---- the upscaler ------------------------------------------------------------------------------------------------
// Real-ESRGAN ends without a word when the folder it writes to has letters this PC's old character set does not know (Cyrillic, Japanese ...
// on a western Windows). It then gets the folder through a link with a plain name: C:\\ProgramData\\Calypso\\hd<number> -> the folder.
static std::string full(const std::string& p) { wchar_t b[1024]; const DWORD n = GetFullPathNameW(widen(p).c_str(), 1024, b, nullptr); return n && n < 1024 ? narrow(b) : p; }
static std::string plain(const std::string& where)
{
    const std::string dir = full(where); bool ascii = true; uint32_t n = 2166136261u; for (const char c : dir) { if (c & 0x80) ascii = false; n = (n ^ (uint8_t)c) * 16777619u; }
    if (ascii) return dir;
    const std::wstring real = widen(dir); wchar_t base[300];
    if (!GetEnvironmentVariableW(L"ProgramData", base, 300)) return dir;
    std::wstring at = std::wstring(base) + L"\\Calypso"; CreateDirectoryW(at.c_str(), nullptr); at += L"\\hd" + std::to_wstring(n);
    RemoveDirectoryW(at.c_str()); if (!CreateDirectoryW(at.c_str(), nullptr)) return dir;           // (the link of the last time goes, never what is behind it)
    HANDLE h = CreateFileW(at.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return dir;
    const std::wstring to = L"\\??\\" + real; const uint16_t a = (uint16_t)(to.size() * 2), b = (uint16_t)(real.size() * 2);
    std::vector<uint8_t> d(16 + a + 2 + b + 2, 0); const uint32_t tag = 0xA0000003; const uint16_t len = (uint16_t)(d.size() - 8), v[4] = {0, a, (uint16_t)(a + 2), b};
    memcpy(&d[0], &tag, 4); memcpy(&d[4], &len, 2); memcpy(&d[8], v, 8); memcpy(&d[16], to.data(), a); memcpy(&d[16 + a + 2], real.data(), b);
    DWORD got; const bool ok = DeviceIoControl(h, 0x900A4 /* FSCTL_SET_REPARSE_POINT */, d.data(), (DWORD)d.size(), nullptr, 0, &got, nullptr) != 0; CloseHandle(h);
    if (!ok) RemoveDirectoryW(at.c_str());
    return ok ? narrow(at.c_str()) : dir;
}
#include "dxup.h"
// How far it is: the launcher reads the last "evilhd: at 12 of 34" (GameLauncher.cs, BakeProgressNow). All in textures; a part is what is made in one go.
static struct { size_t total = 0, before = 0, part = 0; int said = -1; void at(double of_part) { const int n = (int)(before + part * std::max(0., std::min(1., of_part))); if (total && n > said) { said = n; printf("evilhd: at %d of %zu\n", n, total); fflush(stdout); } }
    std::mutex one; void at_made(int n) { std::lock_guard<std::mutex> l(one); at(.85 + .15 * n / std::max<size_t>(1, part)); } } g_far;
static std::vector<std::string> missing(const std::string& in, const std::string& out4) { std::vector<std::string> m; for (const auto& f : list(in, "*.png")) if (!exists(out4 + "\\" + f)) m.push_back(f); return m; }
// The program from Real-ESRGAN over the folder. How it ended; 0xFFFFFFFF: it could not be started, 0xFFFFFFFE: nothing came out of it any more.
static DWORD esrgan_over(const std::string& esrgan, const std::string& in, const std::string& out4, int tile, int quiet)
{
    const std::string link = plain(out4); const size_t all = std::max<size_t>(1, list(in, "*.png").size());
    std::wstring cmd = widen("\"" + full(esrgan) + "\" -i \"" + in + "\" -o \"" + link + "\" -n realesrgan-x4plus -s 4 -t " + std::to_string(tile) + " -f png");
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi = {};
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; const UINT had = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);      // (the child has it from us: no window of Windows' about a crash)
    const BOOL runs = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi); const DWORD err = GetLastError(); SetErrorMode(had);
    if (!runs) { fprintf(stderr, "evilhd: could not start %s (%lu)\n", esrgan.c_str(), err); return 0xFFFFFFFF; }
    if (quiet) {                                                                    // the desktop and other programs draw first
        typedef LONG (WINAPI *Priority)(HANDLE, int);
        if (auto f = (Priority)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass")) f(pi.hProcess, 0 /* idle */); }
    DWORD ended = 1; size_t was = 0; ULONGLONG since = GetTickCount64();
    while (WaitForSingleObject(pi.hProcess, 1000) == WAIT_TIMEOUT) {
        const size_t n = list(out4, "*.png").size(); if (n != was) { was = n; since = GetTickCount64(); g_far.at(.85 * n / all); }
        if (GetTickCount64() - since > 30 * 60000ull) { TerminateProcess(pi.hProcess, 0xFFFFFFFE); WaitForSingleObject(pi.hProcess, 10000); ended = 0xFFFFFFFE; break; } }      // (the biggest picture takes a slow card some minutes)
    if (ended == 1) GetExitCodeProcess(pi.hProcess, &ended); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if (link != full(out4)) RemoveDirectoryW(widen(link).c_str());                    // the link, never what is behind it
    return ended;
}
// The same network over Direct3D, for the pictures that are named. How many of them it made.
static size_t own_over(const std::string& esrgan, const std::string& in, const std::string& out4, const std::vector<std::string>& which, int quiet)
{
    const std::string exe = full(esrgan), bin = exe.substr(0, exe.find_last_of("\\/") + 1) + "models\\realesrgan-x4plus.bin"; size_t done = 0;
    if (quiet) { typedef LONG (WINAPI *Priority)(HANDLE, int); if (auto f = (Priority)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass")) f(GetCurrentProcess(), 0 /* idle */); }
    const char* e = getenv("EVILHD_WARP");
    for (int soft = e && *e == '1'; soft < 2 && done < which.size(); soft++) {          // the card, then the processor
        static DxUp* ready[2]; static bool no[2]; if (no[soft]) continue;
        if (!ready[soft]) { auto* d = new DxUp; if (!d->open(bin, soft != 0)) { printf("evilhd: Direct3D on %s cannot enlarge: %s\n", d->card.c_str(), d->why.c_str()); no[soft] = true; continue; } ready[soft] = d; printf("evilhd: enlarging with Direct3D on %s\n", d->card.c_str()); fflush(stdout); }
        for (; done < which.size(); done++) { Image im, x4; if (!read_png(in + "\\" + which[done], im)) { printf("evilhd: cannot read %s\n", which[done].c_str()); continue; }
            if (!ready[soft]->picture(im, x4, quiet)) { printf("evilhd: Direct3D on %s stopped: %s\n", ready[soft]->card.c_str(), ready[soft]->why.c_str()); no[soft] = true; break; }
            if (!write_png(out4 + "\\" + which[done], x4)) { printf("evilhd: cannot write %s (%lu)\n", which[done].c_str(), GetLastError()); return done; }
            g_far.at(.85 * (done + 1) / which.size()); } }
    return done;
}
// Every picture of the folder four times as wide. First Real-ESRGAN's program; what it leaves over (it dies in some drivers) the same network over
// Direct3D. way.txt in the work folder remembers a program that died at once: it is not asked again for every part. 0 = all there, 3 = not one.
static int upscale(const std::string& esrgan, const std::string& in, const std::string& out4, const std::string& work, int tile, int quiet)
{
    const std::string note = work + "\\way.txt"; const char* e = getenv("EVILHD_WAY"); const bool own = e ? !strcmp(e, "own") : exists(note);
    if (!own) { const DWORD ended = esrgan_over(esrgan, in, out4, tile, quiet); const auto m = missing(in, out4); if (m.empty()) return 0;
        const size_t all = list(in, "*.png").size(); printf("evilhd: realesrgan-ncnn-vulkan.exe ended with 0x%08lX%s, %zu of %zu pictures are missing\n", ended, ended == 0xC0000005 ? " (a crash, usually in the driver of the graphics card)" : ended == 0xFFFFFFFE ? " (it stood still)" : "", m.size(), all); fflush(stdout);
        if (m.size() == all && ended) write_file(note, "own\n", 4); }
    const auto m = missing(in, out4); own_over(esrgan, in, out4, m, quiet);
    if (list(out4, "*.png").empty()) { fprintf(stderr, "evilhd: the upscaler made nothing\n"); return 3; }
    return 0;
}

static size_t g_most = 0, g_left = 0;      // --part: so many textures in one go; what waits after them
static int run(int argc, char** argv);
int wmain(int argc, wchar_t** argv)
{
    std::vector<std::string> a; for (int i = 0; i < argc; i++) a.push_back(narrow(argv[i]));
    std::vector<char*> p; for (auto& s : a) p.push_back(&s[0]);
    for (int i = 4; i + 1 < argc; i += 2) if (a[i] == "--part") g_most = atoi(a[i + 1].c_str());
    int rc = run(argc, p.data()); while (g_left && rc != 3 && rc != 2) { const int r = run(argc, p.data()); rc = r > 1 ? r : rc | r; }      // what is made is in the pack, whatever comes then
    return rc;
}
static std::string g_tried;      // what this run could not make: not once more
static int run(int argc, char** argv)
{
    if (argc == 4 && !strcmp(argv[1], "try")) {                      // does the upscaler run on this PC? One small picture through it.
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const std::string work = argv[3], in = work + "\\in", out4 = work + "\\x4"; make_dir(work); make_dir(in); make_dir(out4);
        for (const auto& d : {in, out4}) for (const auto& f : list(d, "*.png")) remove_file(d + "\\" + f);
        Image o, x4; o.w = o.h = 32; for (int i = 0; i < 32 * 32; i++) o.px.insert(o.px.end(), {144, 80, 48, 255});
        if (!write_png(in + "\\try.png", o)) { fprintf(stderr, "evilhd: cannot write in %s\n", work.c_str()); return 1; }
        remove_file(work + "\\way.txt"); if (upscale(argv[2], in, out4, work, 64, 1)) return 3;
        const bool ok = read_png(out4 + "\\try.png", x4) && x4.w == 128 && x4.h == 128 && same_picture(o, x4);
        remove_file(in + "\\try.png"); remove_file(out4 + "\\try.png"); return ok ? 0 : 3; }
    if (argc == 4 && !strcmp(argv[1], "check")) return check(argv[2], argv[3]);
    if (argc < 4 || strcmp(argv[1], "bake")) {
        fprintf(stderr, "usage: evilhd bake <dump dir> <pack dir> [--esrgan <exe>] [--work <dir>] [--uses <uses.txt>] [--grain 0.8]\n"); return 2; }
    const std::string dump = argv[2], pack = argv[3];
    std::string esrgan = "realesrgan-ncnn-vulkan.exe", work = pack + "\\_work"; double grain = 0.8; int clean = 0, tile = 256, quiet = 0; std::string uses, originals = dump, keep4;
    for (int i = 4; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--esrgan")) esrgan = argv[i + 1]; else if (!strcmp(argv[i], "--work")) work = argv[i + 1];
        else if (!strcmp(argv[i], "--grain")) grain = atof(argv[i + 1]);
        else if (!strcmp(argv[i], "--clean")) clean = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--uses")) uses = argv[i + 1]; else if (!strcmp(argv[i], "--originals")) originals = argv[i + 1]; else if (!strcmp(argv[i], "--x4")) keep4 = argv[i + 1];
        else if (!strcmp(argv[i], "--tile")) tile = atoi(argv[i + 1]); else if (!strcmp(argv[i], "--quiet")) quiet = atoi(argv[i + 1]); }
    auto clean_dumps = [&](const std::string& skip) {
        if (!clean) return;
        int n = 0;
        for (const auto& f : list(dump, "*.dds")) {
            const std::string key = f.substr(0, f.size() - 4);
            if (exists(pack + "\\" + f) || skip.find(key) != std::string::npos) { if (remove_file(dump + "\\" + f)) n++; }
        }
        printf("evilhd: %d dumps cleared\n", n);
    };
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    make_dir(pack); make_dir(work);
    const std::string in = work + "\\in", out4 = work + "\\x4";
    make_dir(in); make_dir(out4);
    for (const auto& f : list(in, "*.png")) remove_file(in + "\\" + f);       // this tool's own scratch only
    for (const auto& f : list(out4, "*.png")) remove_file(out4 + "\\" + f);

    // 1. decode the new ones, each as its use asks (uses.txt, evilhd_from_files.py): "C4 <colour> <normal maps>", "N2 <normal map> <colours>",
    // "M2 <mask>", "U2 <HUD, menus>", 4 or 2 times as wide; N2c: of a car or a driver; U is made by recipe 2, M by numbers(). What is not in there a game has built itself: the big ones are the
    // cars' paint, as close to the camera as anything gets. A normal map without relief: left out, remembered in skip.txt.
    struct Use { char kind = 0; int k = 2; bool thing = false; std::vector<std::string> with; }; std::map<std::string, Use> use; read_set();
    if (!uses.empty()) { const auto b = read_file(uses); size_t at = 0; while (at < b.size()) { size_t e = at; while (e < b.size() && b[e] != '\n') e++; const std::string l((const char*)&b[at], e - at); at = e + 1;
        std::vector<std::string> w; for (size_t p = 0; p < l.size();) { const size_t q = l.find_first_of(" \r", p); w.push_back(l.substr(p, q - p)); p = q == std::string::npos ? l.size() : q + 1; }
        if (w.size() > 1 && w[0].size() >= 2) { Use& u = use[w[1]]; u.kind = w[0][0]; u.thing = w[0].size() > 2; u.k = w[0][1] == '4' ? 4 : 2; u.with.assign(w.begin() + 2, w.end()); } } }
    struct Todo { std::string key; char kind; int k; Edge e; bool alpha, ask; int x = 3; bool own = false; };       // ask: a normal map strong enough for the upscaler; x, own: write_bc5's x_in, and as BC7
    std::string skipped = [&] { auto d = read_file(pack + "\\skip.txt"); return std::string(d.begin(), d.end()); }();
    std::vector<Todo> todo; int flat = 0, bad = 0; g_left = 0; const std::string got4 = keep4.empty() ? out4 : keep4;
    for (const auto& f : list(dump, "*.dds")) {
        const std::string key = f.substr(0, f.size() - 4);
        if (exists(pack + "\\" + f) || skipped.find(key) != std::string::npos || g_tried.find(key) != std::string::npos) continue;
        if (g_most && todo.size() >= g_most) { g_left++; continue; }
        Image im; if (!decode_dds(read_file(dump + "\\" + f), im)) { bad++; g_tried += key + "\n"; printf("  unreadable %s\n", f.c_str()); continue; }
        const auto u = use.find(key); const bool paint = u == use.end() && std::min(im.w, im.h) >= 512; Todo t{key, u == use.end() ? (char)(is_normal_map(im) ? 'N' : paint ? 'C' : 'U') : u->second.kind, u == use.end() ? paint && std::max(im.w, im.h) <= 1024 ? 4 : 2 : u->second.k, edges(im), false, false}; if (const int f = (int)num("four", 0)) t.k = std::max(im.w, im.h) <= (uint32_t)f ? 4 : 2;
        // Most normal maps are white in red and have x in alpha: BC5. The others (black in red; x in red; one that a material reads as a colour) keep their numbers where they are, in BC7.
        const bool read = t.kind == 'N' || t.kind == 'M', usual = is_normal_map(im); const int x = normal_x(im); if (read || x >= 0) { t.kind = x >= 0 ? 'N' : 'M'; if (x >= 0) { t.x = x; t.own = !(usual && x == 3 && read); if (x == 0) for (size_t i = 0; i < im.px.size(); i += 4) im.px[i + 3] = im.px[i]; } }
        if (t.kind == 'N') { const Slopes s = slopes(im); t.own |= steep(s) > .08f; float most = 0; for (const Pl* p : {&s.x, &s.y}) for (float v : p->v) most = std::max(most, std::fabs(v - p->v[0])); if (most < .03f) { flat++; skipped += key + "\n"; continue; } }      // even: nothing to make finer
        bool ok = true; auto give = [&](const char* tail, const Image& i) { if (keep4.empty() || !exists(keep4 + "\\" + key + tail + ".png")) ok = write_png(in + "\\" + key + tail + ".png", i) && ok; };
        if (t.kind == 'N') { Slopes s = slopes(im); t.ask = trusted(trust(s, t.e)); const float g = slope_range(s); for (Pl* p : {&s.x, &s.y}) for (float& v : p->v) v = 128 + g * v; if (t.ask) { give("_x", rim(grey(s.x), t.e)); give("_y", rim(grey(s.y), t.e)); } }
        else if (t.kind == 'C') { Image c = im; for (size_t i = 3; i < c.px.size(); i += 4) c.px[i] = 255; give("", rim(c, t.e)); t.alpha = cut_out(im); if (t.alpha) give("_a", rim(grey(channel(im, 3)), t.e)); }
        else give("", im);
        if (ok) todo.push_back(t); else { bad++; g_tried += key + "\n"; printf("  cannot write the picture of %s (%lu)\n", f.c_str(), GetLastError()); }
    }
    if (flat) write_file(pack + "\\skip.txt", skipped.data(), skipped.size());
    printf("evilhd: %zu to make, %d even ones left out, %d unreadable\n", todo.size(), flat, bad); fflush(stdout);
    if (!g_far.total) g_far.total = todo.size() + g_left; else g_far.before += g_far.part; g_far.part = todo.size(); g_far.at(0);
    if (todo.empty()) { clean_dumps(skipped); return bad ? 1 : 0; }

    // 2. Real-ESRGAN over the folder
    if (!list(in, "*.png").empty()) if (const int rc = upscale(esrgan, in, got4, work, tile, quiet)) return rc;

    std::stable_sort(todo.begin(), todo.end(), [](const Todo& a, const Todo& b) { return (a.kind == 'N') < (b.kind == 'N'); }); std::atomic<int> before{0}; for (const auto& t : todo) before += t.kind != 'N';      // a normal map waits for the colours

    // 3+4. finish, and BC7 or BC5, on every core, as many at once as the memory allows (about 90 bytes for each new texel)
    std::atomic<size_t> next{0}; std::atomic<int> made{0}, failed{0}; std::vector<std::string> why(todo.size()); std::vector<size_t> now(todo.size()); for (size_t i = 0; i < now.size(); i++) now[i] = i; std::mutex gate; std::condition_variable free_again; MEMORYSTATUSEX ms = {sizeof ms}; GlobalMemoryStatusEx(&ms); int64_t room = (int64_t)(ms.ullAvailPhys / 5 * 2); int working = 0;
    // Round 1 takes the enlarged pictures as they are. One that is not like its original (a card that makes mistakes) is enlarged once more over Direct3D for round 2;
    // one the network itself makes into something else (a mask of single dots) is enlarged plainly for round 3. So every one that can be read and written is made.
    for (int round = 1; round <= 3 && !now.empty(); round++) {
    next = 0; std::vector<std::thread> t;
    for (unsigned k = 0; k < std::max(1u, std::thread::hardware_concurrency() / (quiet ? 2 : 1)); k++) t.emplace_back([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (size_t j; (j = next++) < now.size();) {
            const size_t i = now[j]; const Todo& t = todo[i]; bool unlike = false; auto like = [&](const Image& o, const Image& x4) { if (same_picture(o, x4)) return true; unlike = true; char w[96]; snprintf(w, sizeof w, "the enlarged picture is not like it (%.0f of 255 off)", g_off); why[i] = w; return false; }; why[i].clear(); Image o, x4, x4b; const std::string to = pack + "\\" + t.key + ".dds"; bool ok = decode_dds(read_file(dump + "\\" + t.key + ".dds"), o); const Image was = t.kind == 'N' && t.own ? o : Image(); if (t.kind == 'N' && t.x == 0) for (size_t p = 0; p < o.px.size(); p += 4) o.px[p + 3] = o.px[p]; const int64_t need = 90ll * o.w * o.h * t.k * t.k;
            { std::unique_lock<std::mutex> l(gate); free_again.wait(l, [&] { return (t.kind != 'N' || !before) && (!working || room >= need); }); room -= need; working++; }
            auto from4 = [&](const char* tail, Image& im) { Image p; if (!read_png(got4 + "\\" + t.key + tail + ".png", p)) { unlike = true; why[i] = "the upscaler gave no picture"; return false; } im = t.kind == 'C' || t.kind == 'N' ? unrim(p, o.w, o.h) : std::move(p); return im.w == o.w * 4 && im.h == o.h * 4; };
            if (t.kind == 'N') {
                if (t.ask) { ok = ok && from4("_x", x4) && from4("_y", x4b); Slopes s = slopes(o); const float g = slope_range(s); for (Pl* p : {&s.x, &s.y}) for (float& v : p->v) v = 128 + g * v; ok = ok && like(grey(s.x), x4) && like(grey(s.y), x4b); }
                if (ok) { std::vector<Pic> pics; const auto u = use.find(t.key); if (u != use.end()) for (const auto& c : u->second.with) { if (pics.size() == 4) break; Image p; const auto b = read_file(pack + "\\" + c + ".dds"); uint32_t W; if (b.size() < 148) continue; memcpy(&W, &b[16], 4); uint32_t lv = 0; while (W >> lv > o.w * t.k) lv++; if (!read_bc7(b, lv, p)) continue; pics.push_back(pic(p)); }
                    float how; const Slopes s = normal3(o, t.ask ? &x4 : nullptr, &x4b, pics, t.k, t.e, u != use.end() && u->second.thing, &how, t.own ? std::max(1.f, std::min(4.f, 112.f / slope_range(slopes(o)))) : 1.f); if (getenv("EVILHD_VERBOSE")) printf("  %s relief %s %.2f (%zu)\n", t.key.c_str(), how > 0 ? "new" : "follows its picture", std::fabs(how), pics.size()); ok = write_bc5(to, s, t.k, t.own ? &was : nullptr, t.x); }
            } else if (t.kind == 'C') {
                ok = ok && from4("", x4) && like(o, x4) && (!t.alpha || from4("_a", x4b)); Image nm; bool has = false;
                if (ok) { for (const auto& c : use[t.key].with) if ((decode_dds(read_file(originals + "\\" + c + ".dds"), nm) || decode_dds(read_file(dump + "\\" + c + ".dds"), nm)) && nm.w * o.h == nm.h * o.w && follows(slopes(nm), [&] { Pl l = fit(lum(o), nm.w, nm.h, t.e); if (l.v.empty()) l = Pl(nm.w, nm.h); return l; }(), t.e) < -.12f) { has = true; break; }
                    const Image hd = colour3(o, x4, t.alpha ? &x4b : nullptr, has ? &nm : nullptr, t.k); if (getenv("EVILHD_KEEP")) write_png(work + "\\" + t.key + "_hd.png", hd); ok = write_bc7(to, hd, &o, num("farcolour", .8f)); }
            } else {
                ok = ok && from4("", x4) && like(o, x4); if (ok) { Image hd = t.kind == 'M' ? numbers(o, x4, 2) : finish(o, x4, grain); if (t.kind == 'U') { Pl f[3]; for (int c = 0; c < 3; c++) f[c] = channel(hd, c); tame(f, 3, lum(o), 2, t.e, num("tamehud", 5.f)); for (size_t p = 0; p < f[0].v.size(); p++) for (int c = 0; c < 3; c++) hd.px[p * 4 + c] = (uint8_t)std::lround(std::max(0.f, std::min(255.f, f[c].v[p]))); } if (getenv("EVILHD_KEEP")) write_png(work + "\\" + t.key + "_hd.png", hd); ok = write_bc7(to, hd); } }
            if (ok) { g_far.at_made(++made); why[i].clear(); } else if (why[i].empty()) why[i] = "its file could not be written"; if (!ok && unlike) why[i] += round < 3 ? " ..." : "";
            { std::lock_guard<std::mutex> l(gate); room += need; working--; before -= t.kind != 'N'; } free_again.notify_all();
        } });
    for (auto& x : t) x.join();
    std::vector<size_t> again; std::vector<std::string> pics; for (size_t i : now) if (why[i].size() > 4 && why[i].compare(why[i].size() - 4, 4, " ...") == 0) { again.push_back(i); why[i].resize(why[i].size() - 4); printf("  %s: %s; once more, %s\n", todo[i].key.c_str(), why[i].c_str(), round == 1 ? "over Direct3D" : "enlarged plainly"); before += todo[i].kind != 'N'; for (const char* tail : {"", "_a", "_x", "_y"}) if (exists(in + "\\" + todo[i].key + tail + ".png")) { pics.push_back(todo[i].key + tail + ".png"); remove_file(got4 + "\\" + pics.back()); } }
    fflush(stdout); now = again;
    if (round == 1 && !now.empty()) own_over(esrgan, in, got4, pics, quiet);
    if (round == 2) for (const auto& f : pics) { Image i, o; if (!read_png(in + "\\" + f, i)) continue; o.w = i.w * 4; o.h = i.h * 4; o.px.resize((size_t)o.w * o.h * 4); for (int c = 0; c < 4; c++) { const Pl p = up(channel(i, c), 4, Edge{false, false}); for (size_t k = 0; k < p.v.size(); k++) o.px[k * 4 + c] = (uint8_t)std::lround(std::max(0.f, std::min(255.f, p.v[k]))); } write_png(got4 + "\\" + f, o); }
    }
    for (size_t i = 0; i < todo.size(); i++) if (!why[i].empty()) { failed++; g_tried += todo[i].key + "\n"; printf("  failed %s: %s\n", todo[i].key.c_str(), why[i].c_str()); }
    printf("evilhd: %d made, %d failed\n", made.load(), failed.load());
    clean_dumps(skipped);
    for (const auto& f : list(in, "*.png")) remove_file(in + "\\" + f);
    for (const auto& f : list(out4, "*.png")) remove_file(out4 + "\\" + f);
    return failed || bad ? 1 : 0;
}

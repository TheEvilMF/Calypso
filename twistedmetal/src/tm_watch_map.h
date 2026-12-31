// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The map of somebody who watches a match: what is made of the title's own picture of the level from straight above, and where the marks and the names lie on it. tm_watch_draw.cpp hands in what the title knows; nothing in here asks the game, so that
 * tests/watch can draw it. Units of 1280 x 720.
 *
 * Every level's package has such a picture (512 x 512 texels; DXT1 or DXT5), one for each size of the level: what is played in is lit, the rest dim. The title's own radar shows it. Nothing of it is in our program: only which part of it is worth
 * showing, FRAMES, by the number the renderer knows a picture by (its texture_content_hash). A picture that is not in the list is shown whole. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "tm_watch_look.h"
#include "../../ps3recomp/libs/video/rsx_live_draw.h"
namespace tm_watch_map {
using tm_watch_look::GROUND; using tm_watch_look::GREEN; using tm_watch_look::YELLOW; using tm_watch_look::RED;
struct Rect { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool operator==(const Rect&) const = default; float w() const { return x1 - x0; } float h() const { return y1 - y0; } };

/* ---- the title's picture ---- */
struct Frame512 { uint64_t picture; short x0, y0, x1, y1; };      /* where cars can be, in 512ths of the picture */
inline constexpr Frame512 FRAMES[] = {
    { 0xF1680FDCFA48C86Cull, 10, 118, 506, 384 } /* arena */, { 0x1FC4E5F4E5508C05ull, 62, 119, 455, 385 }, { 0x62FC5C95E01921CDull, 0, 0, 512, 512 } /* boss3 */,
    { 0x43488E8D09FB9913ull, 6, 100, 506, 430 } /* canals */, { 0xC34634B8C9705152ull, 2, 100, 509, 430 }, { 0xE186604983E710D4ull, 4, 219, 310, 430 }, { 0xADA3EB7599BD6B58ull, 56, 137, 456, 378 }, { 0xA502E6CFAA0DDBF2ull, 57, 217, 247, 408 },
    { 0x040E2112765F3593ull, 16, 118, 500, 430 } /* chase */, { 0xBA269DCAD116A063ull, 370, 227, 504, 379 }, { 0x6E0D5EEA02FC8441ull, 10, 109, 317, 297 } /* desboss2 */,
    { 0x47040BF87C009051ull, 95, 62, 412, 452 } /* city */, { 0x71686F3D79FE3695ull, 261, 105, 376, 188 }, { 0x5F5AB4CFBCEBD664ull, 98, 275, 289, 451 }, { 0x84F009216EB2E70Bull, 147, 94, 376, 313 }, { 0x4B3DBADC41D9FE79ull, 147, 94, 376, 209 },
    { 0xB0E8B8DCB6B0556Full, 170, 20, 390, 500 } /* park */, { 0x09BBC2A2AF1AC0AFull, 213, 23, 321, 204 }, { 0x9B8812E31993A973ull, 171, 171, 384, 338 }, { 0x45F823F61DA9E5C7ull, 220, 386, 331, 482 },
    { 0xAF6DB7998E80891Dull, 165, 138, 330, 355 } /* roof4p */, { 0xE00DD405A49320C5ull, 165, 150, 345, 360 } /* rooftops */,
    { 0x34044DB80CDAD937ull, 58, 125, 450, 378 } /* suburbs */, { 0xEF3E9DD4A09055DEull, 59, 127, 224, 286 }, { 0x81EEB80E1E565751ull, 161, 112, 381, 393 }, { 0xCC980AB7CE4E0CC3ull, 61, 127, 191, 235 } /* stadium */, { 0x703ACCD012AC8870ull, 178, 239, 316, 317 } /* subboss */, { 0x7C2611F8381D88ABull, 200, 314, 305, 390 },
    { 0x9D59E8525323F1DCull, 50, 9, 420, 501 } /* times */, { 0xB5A9DC5948A745E7ull, 96, 13, 394, 226 }, { 0x2E7FF32EEAFABEC7ull, 96, 13, 397, 298 }, { 0x4D53786DC31E6033ull, 207, 168, 405, 341 }, { 0x629488D6B3BAA2AFull, 208, 76, 394, 226 } };
inline uint64_t number_of(const uint8_t* p, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i + 8 <= n; i += 8) { uint64_t v; memcpy(&v, p + i, 8); h = (h ^ v) * 0x100000001B3ull; } return h; }
inline Rect play_of(uint64_t picture) { for (const Frame512& f : FRAMES) if (f.picture == picture) return { (float)f.x0, (float)f.y0, (float)f.x1, (float)f.y1 }; return { 0, 0, 512, 512 }; }

/* ---- the two maps ---- */
enum { OFF, BIG, SMALL };
constexpr float BIG_X = 807, BIG_W = 914, BIG_Y = 86, BIG_H = 620 /* right of the leaderboard, under the clock and two lines of the kill feed */, SMALL_MOST = 226, SMALL_UNDER = 16;
/* What of the picture is shown: where cars can be with some room around it, at least 170 texels high (it would be a blur), as wide as the map can be. The map is as wide as that comes out: its shape is w to h of it. */
inline Rect cut_of(uint64_t picture, int map)
{
    const Rect p = play_of(picture); const float shape = map == BIG ? BIG_W / BIG_H : 1.12f, room = 10 + 0.05f * std::max(p.w(), p.h()); float w = std::min(p.w() + 2 * room, 512.0f), h = std::clamp(p.h() + 2 * room, 170.0f, 512.0f);
    if (w < h * shape) w = std::min(h * shape, 512.0f); else h = std::min(w / shape, 512.0f);
    const float x = std::clamp((p.x0 + p.x1 - w) / 2, 0.0f, 512 - w), y = std::clamp((p.y0 + p.y1 - h) / 2, 0.0f, 512 - h); return { x, y, x + w, y + h };
}
inline Rect size_of(const Rect& cut, int map) { const float a = cut.w() / std::max(cut.h(), 1.0f); if (map == BIG) return { 0, 0, std::min(BIG_W, BIG_H * a), BIG_H }; return a > 1 ? Rect{ 0, 0, SMALL_MOST, SMALL_MOST / a } : Rect{ 0, 0, SMALL_MOST * a, SMALL_MOST }; }

struct Source { int w = 0, h = 0; bool dxt5 = false; uint64_t number = 0; std::vector<uint8_t> raw; };
inline std::vector<float> texels(const Source& s)      /* r g b of 0..1, as many as it has */
{
    std::vector<float> o((size_t)s.w * s.h * 3); const size_t size = s.dxt5 ? 16 : 8; for (int by = 0; by < s.h / 4; by++) for (int bx = 0; bx < s.w / 4; bx++) {
        const size_t at = ((size_t)by * (s.w / 4) + bx) * size; if (at + size > s.raw.size()) return o; const uint8_t* b = &s.raw[at + size - 8]; const uint32_t c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, bits = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24; float c[4][3];
        for (int i = 0; i < 3; i++) { static const int sh[3] = { 11, 5, 0 }, most[3] = { 31, 63, 31 }; const float x = (float)(c0 >> sh[i] & most[i]) / most[i], y = (float)(c1 >> sh[i] & most[i]) / most[i]; c[0][i] = x; c[1][i] = y; if (s.dxt5 || c0 > c1) { c[2][i] = (2 * x + y) / 3; c[3][i] = (x + 2 * y) / 3; } else { c[2][i] = (x + y) / 2; c[3][i] = 0; } }
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) memcpy(&o[((size_t)(by * 4 + j) * s.w + bx * 4 + i) * 3], c[bits >> (2 * (4 * j + i)) & 3], sizeof c[0]); }
    return o;
}
/* The picture of the map, w x h pixels of BGRA: that part of the title's, enlarged with a cubic so that streets keep their edges, all levels about as bright, darker than the game's so that names and marks stand out. */
inline std::vector<uint32_t> picture_of(const Source& s, const Rect& cut, int w, int h)
{
    std::vector<uint32_t> out((size_t)w * h, 0xFF100C0Au); if (s.raw.empty() || w < 1 || h < 1) return out; std::vector<float> t = texels(s); const int W = s.w, H = s.h; const auto at = [&](const std::vector<float>& v, int x, int y, int c) { return v[((size_t)std::clamp(y, 0, H - 1) * W + std::clamp(x, 0, W - 1)) * 3 + c]; };
    { std::vector<float> soft(t.size()), across(t.size()); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) across[((size_t)y * W + x) * 3 + c] = (at(t, x - 1, y, c) + 2 * at(t, x, y, c) + at(t, x + 1, y, c)) / 4; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) soft[((size_t)y * W + x) * 3 + c] = (at(across, x, y - 1, c) + 2 * at(across, x, y, c) + at(across, x, y + 1, c)) / 4;
      for (size_t i = 0; i < t.size(); i++) t[i] = std::clamp(t[i] + 0.8f * (t[i] - soft[i]), 0.0f, 1.0f); }
    const float per = W / 512.0f, down = H / 512.0f; const Rect p = play_of(s.number); std::vector<float> light; for (int y = (int)(p.y0 * down); y < (int)(p.y1 * down); y += 2) for (int x = (int)(p.x0 * per); x < (int)(p.x1 * per); x += 2) light.push_back(0.3f * at(t, x, y, 0) + 0.59f * at(t, x, y, 1) + 0.11f * at(t, x, y, 2));
    float gain = 1; if (light.size() > 16) { const size_t k = light.size() * 85 / 100; std::nth_element(light.begin(), light.begin() + (ptrdiff_t)k, light.end()); gain = std::clamp(0.50f / std::max(light[k], 0.05f), 0.6f, 1.9f); }
    const auto cubic = [](float f, float q[4]) { q[0] = ((-0.5f * f + 1) * f - 0.5f) * f; q[1] = (1.5f * f - 2.5f) * f * f + 1; q[2] = ((-1.5f * f + 2) * f + 0.5f) * f; q[3] = (0.5f * f - 0.5f) * f * f; };
    struct Tap { int i; float q[4]; }; std::vector<Tap> across((size_t)w); for (int x = 0; x < w; x++) { const float u = (cut.x0 + cut.w() * (x + 0.5f) / w) * per - 0.5f; const float f = std::floor(u); across[(size_t)x].i = (int)f; cubic(u - f, across[(size_t)x].q); }
    std::vector<float> line((size_t)W * 3);
    for (int y = 0; y < h; y++) { const float v = (cut.y0 + cut.h() * (y + 0.5f) / h) * down - 0.5f, f = std::floor(v); float q[4]; cubic(v - f, q); for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) { float a = 0; for (int j = 0; j < 4; j++) a += q[j] * at(t, x, (int)f - 1 + j, c); line[(size_t)x * 3 + c] = a; }
        for (int x = 0; x < w; x++) { const Tap& k = across[(size_t)x]; float c[3] = {}; for (int j = 0; j < 4; j++) { const float* l = &line[(size_t)std::clamp(k.i - 1 + j, 0, W - 1) * 3]; for (int i = 0; i < 3; i++) c[i] += k.q[j] * l[i]; }
            const float g = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2], ex = std::fabs(2.0f * (x + 0.5f) / w - 1), ey = std::fabs(2.0f * (y + 0.5f) / h - 1), edge = std::max(ex, ey), dim = gain * (edge > 0.8f ? 1 - 0.45f * (edge - 0.8f) / 0.2f : 1); static const float warm[3] = { 1.03f, 0.98f, 0.95f };
            uint32_t o = 0xFF; for (int i = 0; i < 3; i++) { float z = std::max(0.0f, g + (c[i] - g) * 0.85f) * dim * warm[i]; if (z > 0.5f) z = 0.5f + (z - 0.5f) * 0.45f; o = o << 8 | (uint32_t)(std::min(z, 1.0f) * 255 + 0.5f); } out[(size_t)y * w + x] = o; } }
    return out;
}
constexpr float RIM = 8;      /* the torn frame stands over the picture's edge */
/* The map without its marks: w x h units, and RIM all around. */
inline void map(Pen& p, const std::vector<uint32_t>& px, int pw, int ph, float w, float h, bool little)
{
    p.box(RIM - 4, RIM - 4, RIM + w + 4, RIM + h + 4, GROUND, 0.92f); ID2D1Bitmap* b = nullptr; const auto how = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); if (SUCCEEDED(p.rt->CreateBitmap(D2D1::SizeU((UINT32)pw, (UINT32)ph), px.data(), (UINT32)pw * 4, how, &b)) && b) { p.rt->DrawBitmap(b, D2D1::RectF(RIM, RIM, RIM + w, RIM + h)); b->Release(); }
    p.frame(RIM - 1, RIM - 1, w + 2, h + 2, little ? 3.0f : 4.2f);
}

/* ---- the marks ---- */
/* A list of plain shapes and letters (rsx_tags.h). Below 0, u0 says which shape: -1 an area, else one of these in the middle of its box; v0 its turn or which way it runs, u1 how thick it is in pixels. */
struct Quads { rsx_tag_quad q[RSX_TAG_QUADS]; int n = 0;
    void put(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c, float a) { if (n < RSX_TAG_QUADS) q[n++] = { x0, y0, x1, y1, u0, v0, u1, v1, (float)(c >> 16) / 255, (float)(c >> 8 & 255) / 255, (float)(c & 255) / 255, a }; }
    void box(float x0, float y0, float x1, float y1, uint32_t c, float a) { put(x0, y0, x1, y1, -1, -1, -1, -1, c, a); }
    void letters(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c, float a) { put(x0, y0, x1, y1, u0, v0, u1, v1, c, a); }
    void arrow(float x, float y, float r, float turn, uint32_t c, float a, float rim) { put(x - r, y - r, x + r, y + r, RSX_TAG_ARROW, turn, rim, 0, c, a); }      /* turn 0: up, a quarter to the right: pi / 2 */
    void cross(float x, float y, float r, uint32_t c, float a, float rim) { put(x - r, y - r, x + r, y + r, RSX_TAG_CROSS, 0, rim, 0, c, a); }
    void ring(float x, float y, float r, float thick, uint32_t c, float a) { put(x - r, y - r, x + r, y + r, RSX_TAG_RING, 0, thick, 0, c, a); }
    void line(float x0, float y0, float x1, float y1, float thick, uint32_t c, float a) { put(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1), RSX_TAG_LINE, (x1 - x0) * (y1 - y0) < 0 ? 1.0f : 0.0f, thick, 0, c, a); } };
inline void bar(Quads& q, float x0, float y0, float x1, float y1, float h, float a, float rim) { q.box(x0 - rim, y0 - rim, x1 + rim, y1 + rim, 0x000000, 0.75f * a); if (h > 0) q.box(x0, y0, x0 + (x1 - x0) * h, y1, h > 0.6f ? GREEN : h >= 0.25f ? YELLOW : RED, a); }

/* One driver. x, y: where he is on the map, in units from its upper left corner. */
struct Dot { int place = -1; float x = 0, y = 0, turn = 0, health = 0, wide = 0 /* of his name, at the size it has in the picture of letters */; int side = -1; bool followed = false, wreck = false, named = true; int storey = 0 /* 1 far higher than the one who is watched, -1 far lower */; };
constexpr int MOST = 32; constexpr float LET = 0.80f /* names: so much of their size over the cars */, TALL = 27, MARK = 10.5f;
struct Labels { struct { bool there = false; int way = 0; float x = 0, y = 0; } at[MOST]; };      /* where each name lies, from its car to the middle of the name; it glides there */
/* Every name gets the place near its car where it covers the least of the others; it keeps the one it has until another is clearly better. */
inline void lay_out(Labels& l, const Dot* d, int n, float w, float h, float step)
{
    static const float WAY[8][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 }, { 1, -1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } }, FAR_OUT[6] = { 0, 20, 44, 72, 106, 150 }; Rect had[MOST]; int m = 0; bool named[MOST] = {}; const float glide = 1 - std::exp(-std::clamp(step, 0.0f, 0.1f) / 0.09f);
    const auto over = [](const Rect& a, const Rect& b) { const float x = std::min(a.x1, b.x1) - std::max(a.x0, b.x0), y = std::min(a.y1, b.y1) - std::max(a.y0, b.y0); return x > 0 && y > 0 ? x * y : 0.0f; };
    for (int turn = 0; turn < 2; turn++) for (int i = 0; i < n && m < MOST; i++) { const Dot& c = d[i]; if (!c.named || c.followed == (turn > 0) || c.place < 0 || c.place >= MOST) continue; auto& at = l.at[c.place]; named[c.place] = true;
        const float half = c.wide * LET / 2 + 7, tall = TALL / 2, own = c.followed ? 20 : MARK; int best = 0; float least = 1e9f, bx = 0, by = 0;
        for (int k = 0; k < 48 && !(k >= 32 && least < 90); k++) { const float* v = WAY[k & 7], r = FAR_OUT[k >> 3]; const bool slant = v[0] != 0 && v[1] != 0; float x = v[0] * (half + (slant ? own - 5 + 0.7f * r : own + 4 + r)), y = v[1] * (tall + (slant ? own - 4 + 0.7f * r : own + 3 + r));
            const float cx = std::clamp(c.x + x, half + 3, std::max(half + 3, w - half - 3)), cy = std::clamp(c.y + y, tall + 3, std::max(tall + 3, h - tall - 3)); float cost = r * 0.9f + (k & 7) * 1.2f + (std::fabs(cx - c.x - x) + std::fabs(cy - c.y - y)) * 0.6f + (at.there && at.way != k ? 42.0f : 0.0f); x = cx - c.x; y = cy - c.y;
            const Rect b = { cx - half - 2, cy - tall - 1.5f, cx + half + 2, cy + tall + 1.5f }; for (int j = 0; j < m; j++) if (const float o = over(b, had[j]); o > 0) cost += 150 + 0.5f * o; for (int j = 0; j < n; j++) { const Rect o = { d[j].x - MARK, d[j].y - MARK, d[j].x + MARK, d[j].y + MARK }; if (const float z = over(b, o); z > 0) cost += (j == i ? 60 : 12) + 0.12f * z; }
            if (cost < least) { least = cost; best = k; bx = x; by = y; } }
        if (!at.there) { at.x = bx; at.y = by; } else { at.x += (bx - at.x) * glide; at.y += (by - at.y) * glide; } at.there = true; at.way = best; had[m++] = { c.x + bx - half - 2, c.y + by - tall - 1.5f, c.x + bx + half + 2, c.y + by + tall + 1.5f }; }
    for (int i = 0; i < MOST; i++) if (!named[i]) l.at[i].there = false;
}
/* The marks. x0, y0: the map's upper left corner in the window's pixels, k pixels to a unit; name(place, x, y, z, colour): writes a name, its middle at x, y in pixels, z pixels to a unit of the letters. */
template <class Name> void marks(Quads& q, const Labels& l, const Dot* d, int n, float x0, float y0, float k, int map, float beat, const Name& name)
{
    const float z = map == BIG ? 1.0f : 0.74f, rim = std::max(1.2f, 1.5f * k); const auto rgb = [&](const Dot& c) { return c.side >= 0 ? tm_watch_look::SIDE_LIT[c.side & 1] : c.followed ? 0xFFB49Cu : (uint32_t)C_LIT; };
    if (map == BIG) for (int i = 0; i < n; i++) { const Dot& c = d[i]; if (!c.named || c.place < 0 || c.place >= MOST) continue; const auto& at = l.at[c.place]; const float half = c.wide * LET / 2 + 7, tall = TALL / 2, ex = std::clamp(0.0f, at.x - half, at.x + half), ey = std::clamp(0.0f, at.y - tall, at.y + tall); if (ex * ex + ey * ey < 20 * 20) continue;      /* a thread to a name that lies farther away */
        q.line(x0 + c.x * k, y0 + c.y * k, x0 + (c.x + ex) * k, y0 + (c.y + ey) * k, 2.6f * k, 0x000000, 0.55f); q.line(x0 + c.x * k, y0 + c.y * k, x0 + (c.x + ex) * k, y0 + (c.y + ey) * k, 1.3f * k, c.wreck ? (uint32_t)C_MID : rgb(c), 0.9f); }
    for (int turn = 0; turn < 3; turn++) for (int i = 0; i < n; i++) { const Dot& c = d[i]; if ((c.wreck ? 0 : c.followed ? 2 : 1) != turn) continue; const float x = x0 + c.x * k, y = y0 + c.y * k; if (c.wreck) { q.cross(x, y, 9 * z * k, c.named ? (uint32_t)RED : (uint32_t)C_MID, c.named ? 1.0f : 0.75f, rim); continue; }
        if (c.followed) { const float r = (19 + 2.0f * beat) * z * k; q.ring(x, y, r + 1.4f * k, 5.4f * k, 0x000000, 0.55f); q.ring(x, y, r, 2.8f * k, c.side >= 0 ? (uint32_t)C_LIT : 0xFF4A30u, 1); } q.arrow(x, y, (c.followed ? 14.5f : 12.5f) * z * k, c.turn, rgb(c), 1, rim); }
    if (map != BIG) return;
    for (int i = n; i--;) { const Dot& c = d[i]; if (!c.named || c.place < 0 || c.place >= MOST) continue; const auto& at = l.at[c.place]; const float half = c.wide * LET / 2 + 7, x = x0 + (c.x + at.x) * k, y = y0 + (c.y + at.y - TALL / 2) * k, a = c.wreck ? 0.75f : 1; const uint32_t red = c.side >= 0 ? tm_watch_look::SIDE_RED[c.side & 1] : (uint32_t)C_RED;
        if (c.followed) q.box(x - (half + 1.6f) * k, y - 1.6f * k, x + (half + 1.6f) * k, y + (TALL + 1.6f) * k, c.side >= 0 ? (uint32_t)C_LIT : 0xFF4A30u, 1); q.box(x - half * k, y, x + half * k, y + TALL * k, c.followed ? c.side >= 0 ? tm_watch_look::SIDE_DARK[c.side & 1] : (uint32_t)C_TAB : GROUND, c.followed ? 1 : 0.80f * a); if (c.side >= 0 || c.wreck) q.box(x - half * k, y, x - (half - 3.4f) * k, y + TALL * k, c.wreck ? (uint32_t)C_DIM : red, a);
        name(c.place, x, y + 11.2f * k, LET * k, c.wreck ? (uint32_t)C_MID : (uint32_t)C_LIT); if (!c.wreck) bar(q, x - (half - 7) * k, y + (TALL - 6.2f) * k, x + (half - 7) * k, y + (TALL - 2.6f) * k, c.health, 1, 0.9f * k);
        if (c.storey && !c.wreck) q.arrow(x + (at.x < 0 ? -half - 7.5f : half + 7.5f) * k, y + TALL / 2 * k, 6 * k, c.storey > 0 ? 0 : 3.14159265f, C_BONE, 0.95f, rim); }
}
}

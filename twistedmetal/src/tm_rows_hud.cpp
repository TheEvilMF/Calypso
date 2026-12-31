// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PC SETTINGS, page HUD: size and distances of the match HUD, and the performance display. Opened over a match it is a small board in the middle: the
 * player's own HUD stands around it and follows every press. From the main menu it is a page like the others, with a drawing of the screen.
 * Look and places: our notes 6; the drawing: our notes.
 */
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include "tm_hud.h"
#include "tm_page.h"
#include "tm_perf.h"
using namespace tmhud;

namespace {
bool s_board;       /* the page came up over a match */

/* ---- the rows ---------------------------------------------------------------------------------------------------- */

std::string bare(const std::string& v) { return v.size() > 1 && v[0] == '"' ? v.substr(1, v.size() - 2) : v; }
int kept(const char* key, int def, int lo, int hi) { const std::string v = tm_setting(key); char* e; const long n = strtol(v.c_str(), &e, 10); return e != v.c_str() && n >= lo && n <= hi ? (int)n : def; }
int size_kept() { return kept("hudSize", 100, 70, 130); }
int distance_kept(const char* key) { return kept(key, 0, (int)EDGE, 15); }
/* From the file: a row can show less than it says (100% is the most with three and four players), and that stays kept. */
void hud_now(const Row&) { tm_hud_set(size_kept(), distance_kept("hudSides"), distance_kept("hudTopBottom")); }
void perf_now(const Row&) { tm_perf_set(bare(tm_row_val("perfDisplay")), bare(tm_row_val("perfPlace")), bare(tm_row_val("perfKey"))); }

void choose(Row& r, int v) { r.cur = 0; for (size_t i = 0; i < r.c.size(); i++) if (atoi(r.c[i].val.c_str()) <= v) r.cur = (int)i; }      /* what is further out than the list goes is the edge */
void look_size(Row& r)
{
    r.c.clear(); for (int p = 70; p <= (s_board && tm_hud_picture().lay == 4 ? 100 : 130); p += 5) r.c.push_back({ std::to_string(p), std::to_wstring(p) + L"%" });
    r.def = 6; choose(r, size_kept());
}
void look_distance(Row& r, double beyond)      /* beyond: how far the screen goes on beside the game's 16:9, in percent of it */
{
    r.c = { { "-100", L"TO THE EDGE" } }; for (int p = 45; p; p -= 5) if (p < beyond) r.c.push_back({ std::to_string(-p), std::to_wstring(p) + L"% OUT" });
    r.def = (int)r.c.size(); r.c.push_back({ "0", L"STANDARD" }); for (int p = 1; p <= 15; p++) r.c.push_back({ std::to_string(p), std::to_wstring(p) + L"% IN" });
    choose(r, distance_kept(r.key.c_str()));
}
void look_sides(Row& r) { look_distance(r, tm_hud_picture().beyond_x() / 12.8); }
void look_top(Row& r) { look_distance(r, tm_hud_picture().beyond_y() / 7.2); }

int vk_of(const std::string& v) { const int n = v.size() > 3 && v[1] == 'F' ? atoi(v.c_str() + 2) : 0; return n >= 1 && n <= 10 ? VK_F1 + n - 1 : 0; }      /* "F10", with its quotes */
void only_four(Row& r) { if (r.cur > 3) r.cur = 0; r.c.resize(4); }      /* something else in the file: the game takes the first one */
void look_display(Row& r)
{
    only_four(r);
    const std::string k = tm_row_val("perfKey"); const int vk = vk_of(k); r.c[0].help = L"Frames a second in a corner of the screen.";
    if (vk && tm_perf_key_free(vk)) r.c[0].help += L" " + tm_wide_text(bare(k).c_str()) + L" switches it at any time.";
}
void look_corner(Row& r) { only_four(r); r.pale = tm_row_val("perfDisplay") == "\"off\""; }
void look_key(Row& r)      /* the free ones, and the chosen one */
{
    std::string v = r.c[r.cur].val; if (!vk_of(v) && v != "\"off\"") v = "\"F10\""; r.c = { { "\"off\"", L"OFF" } }; r.cur = 0; r.def = -1;
    for (int i = 1; i <= 10; i++) { const std::string n = "F" + std::to_string(i), q = "\"" + n + "\""; const bool open = tm_perf_key_free(VK_F1 + i - 1); if (!open && q != v) continue;
        if (q == v) r.cur = (int)r.c.size(); if (i == 10 && open) r.def = (int)r.c.size(); r.c.push_back({ q, tm_wide_text(n.c_str()) }); }
}
std::wstring in_use(const Row& r) { const int vk = vk_of(r.c[r.cur].val); return vk && !tm_perf_key_free(vk) ? L"IN USE" : L""; }

/* ---- over a match --------------------------------------------------------------------------------------------------- */

const char* const k_row[] = { "hudSize", "hudSides", "hudTopBottom", "perfDisplay", "perfPlace", "perfKey" };
bool board(const TmDraw& d)
{
    if (!s_board) return false;
    constexpr DWRITE_FONT_WEIGHT B = DWRITE_FONT_WEIGHT_BOLD, S = DWRITE_FONT_WEIGHT_SEMI_BOLD; constexpr float L = 424, R = 856, T = 142, E = 514, M = 656; Pen& p = d.p; const Names& nm = d.names;
    p.box(L, T, R, E, 0x050404, 0.96f); p.stroke(L - 7, R + 7, T, 9, C_RED, 1, 17); p.stroke(L - 7, R + 7, E, 9, C_RED, 1, 53);

    const float h = p.width(L"HUD", 25, B) / 2 + 20, y0 = T + 32, l = p.key_half(nm.l, false), r = p.key_half(nm.r, false); p.stroke(640 - h, 640 + h, y0, 32, C_TAB, 1, 34); p.text(L"HUD", 640, y0 - 1, 25, C_LIT, 1, 1);
    p.key(L + 19 + l, y0, nm.l, C_LIT, false); p.key(R - 19 - r, y0, nm.r, C_LIT, false);
    if (620 - h - p.width(L"EFFECTS", 19, B) > L + 27 + 2 * l) p.text(L"EFFECTS", 620 - h, y0 - 1, 19, C_DIM, 1, 2, B, false);
    if (660 + h + p.width(L"CONTROLLER", 19, B) < R - 27 - 2 * r) p.text(L"CONTROLLER", 660 + h, y0 - 1, 19, C_DIM, 1, 0, B, false);
    tm_page_spot(TmSpot::PRESS, B_L1, L + 12, y0 - 18, 630 - h, y0 + 18); tm_page_spot(TmSpot::PRESS, B_R1, 650 + h, y0 - 18, R - 12, y0 + 18);

    for (int i = 0; i < 6; i++) {
        const Row* const q = tm_row(k_row[i]); if (!q) continue;
        const float y = T + 78 + 35.0f * i; const bool on = q == &d.row; const float a = q->pale && !on ? 0.45f : 1.0f; const std::wstring& v = q->c[q->cur].text; const float e = M + 34 + p.width(v, 19, S);
        tm_page_spot(TmSpot::ROW, i, L + 12, y - 17, R - 12, y + 17); if (on) p.stroke(L + 12, R - 12, y, 29, C_RED, 1, 91);
        p.text(q->label, M, y - 1, 22, on ? C_LIT : C_MID, a, 2, B, on); p.text(v, M + 34, y - 1, 19, on ? C_LIT : C_BONE, a, 0, S, on);
        if (q->tag) p.text(q->tag(*q), R - 24, y - 1, 14, on ? C_NEXT_ON : C_NEXT, 1, 2, S, false);
        if (!on) continue;
        p.arrow(M + 14, y, -1, C_LIT, q->cur > 0 ? 1 : 0.35f, 4.6f); p.arrow(e + 20, y, 1, C_LIT, q->cur + 1 < (int)q->c.size() ? 1 : 0.35f, 4.6f);
        tm_page_spot(TmSpot::LEFT, i, M + 2, y - 17, M + 30, y + 17); tm_page_spot(TmSpot::VALUE, i, M + 30, y - 17, e + 4, y + 17); tm_page_spot(TmSpot::RIGHT, i, e + 4, y - 17, e + 36, y + 17); }

    const std::wstring& own = d.row.c[d.row.cur].help, & help = own.empty() ? d.row.help : own; p.sentence(help, 640, p.width(help, 16.5f, DWRITE_FONT_WEIGHT_NORMAL) > 388 ? T + 307 : T + 299, 16.5f, C_HELP, 388);
    const std::pair<Pen::Hint, uint16_t> hint[3] = { { { L"\u2194", L"CHANGE", C_LIT }, 0 }, { { nm.def, L"DEFAULTS", nm.cd }, B_TRI }, { { nm.back, L"BACK", nm.cb }, B_O } }; float w[3], all = 0;
    for (int i = 0; i < 3; i++) all += w[i] = 2 * p.key_half(hint[i].first.button) + 7 + p.width(hint[i].first.words, 19, S);
    const float gap = std::min(34.0f, (R - L - 30 - all) / 2); float x = 640 - (all + 2 * gap) / 2; for (int i = 0; i < 3; i++) { tm_page_hints(p, { hint[i] }, x, T + 346); x += w[i] + gap; }
    return true;
}

/* ---- from the main menu: a drawing of the screen ------------------------------------------------------------------------ */

struct Sketch {
    Pen& p; float m;      /* m: the middle of the picture */
    void poly(uint32_t rgb, std::initializer_list<float> v, float a = 1)      /* x from the middle, y from the top */
    {
        ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* k = nullptr; const float* f = v.begin();
        if (SUCCEEDED(tm_d2d->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&k))) {
            k->BeginFigure(D2D1::Point2F(m + f[0], f[1]), D2D1_FIGURE_BEGIN_FILLED); for (size_t i = 2; i + 1 < v.size(); i += 2) k->AddLine(D2D1::Point2F(m + f[i], f[i + 1])); k->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(k->Close())) { p.col(rgb, a); p.rt->FillGeometry(g, p.br); } }
        if (k) k->Release(); if (g) g->Release();
    }
    void box(uint32_t rgb, float x, float y, float w, float h, float a = 1) { p.box(m + x, y, m + x + w, y + h, rgb, a); }
    void rim(uint32_t rgb, float x, float y, float w, float h, float t) { p.col(rgb, 1); p.rt->DrawRectangle(D2D1::RectF(m + x, y, m + x + w, y + h), p.br, t); }
    void fade(float y0, float y1, std::initializer_list<std::pair<float, uint32_t>> v)
    {
        std::vector<D2D1_GRADIENT_STOP> s; for (auto& i : v) s.push_back({ i.first, D2D1::ColorF(i.second) }); ID2D1GradientStopCollection* c = nullptr; ID2D1LinearGradientBrush* b = nullptr;
        if (SUCCEEDED(p.rt->CreateGradientStopCollection(s.data(), (UINT32)s.size(), &c)) && SUCCEEDED(p.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, y0), D2D1::Point2F(0, y1)), c, &b)))
            p.rt->FillRectangle(D2D1::RectF(0, y0, 2 * m, y1), b);
        if (b) b->Release(); if (c) c->Release();
    }
    void evening()
    {
        fade(0, 412, { { 0.f, 0x170807 }, { .5f, 0x4A150C }, { .86f, 0x9C3A15 }, { 1.f, 0xC8611F } }); fade(405, 720, { { 0.f, 0x2A150D }, { .3f, 0x1A0E0A }, { 1.f, 0x0B0605 } });
        poly(0x5C2010, { -m, 392, -520, 348, -330, 372, -150, 338, 40, 374, 260, 346, 470, 366, m, 332, m, 412, -m, 412 });
        for (auto t : { std::pair<float, float>{ -455, 190 }, { -372, 150 }, { 365, 170 }, { 452, 214 } }) {      /* the wind turbines of the first map */
            const float x = t.first, h = t.second, y = 392 - h; poly(0x34120A, { x - 1.6f, y, x + 1.6f, y, x + 3.4f, 392, x - 3.4f, 392 });
            for (int i = 0; i < 3; i++) { const float a = x * .013f + i * 2.0944f, c = std::cos(a), s = std::sin(a); const auto q = [&](float u, float v, int k) { return k ? y + u * s + v * c : x + u * c - v * s; };
                poly(0x34120A, { q(-2.4f, 0, 0), q(-2.4f, 0, 1), q(3.6f, -14, 0), q(3.6f, -14, 1), q(.6f, -h * .4f, 0), q(.6f, -h * .4f, 1) }); } }
        const struct { float x, w, h; bool roof; } house[] = { { -m, m - 505, 70, false }, { -560, 128, 62, true }, { -405, 96, 44, false }, { -292, 118, 56, true }, { 180, 104, 52, true }, { 300, 150, 40, false }, { 470, 122, 66, true }, { 610, m - 600, 52, false } };
        for (auto& b : house) { box(0x120806, b.x, 412 - b.h, b.w, b.h + 4); if (b.roof) poly(0x120806, { b.x - 9, 413 - b.h, b.x + b.w / 2, 382 - b.h, b.x + b.w + 9, 413 - b.h }); }
        poly(0x231610, { -26, 410, 26, 410, 520, 720, -520, 720 }); const float mark[4][3] = { { 424, 7, 2.6f }, { 444, 11, 4 }, { 474, 18, 6.4f }, { 520, 30, 10 } };
        for (auto& k : mark) poly(0x7A5A34, { -k[2] / 2, k[0], k[2] / 2, k[0], k[2] * .66f, k[0] + k[1], -k[2] * .66f, k[0] + k[1] });
        /* the truck from behind */
        poly(0x070404, { -150, 700, -146, 640, -122, 622, -118, 356, -104, 336, 104, 336, 118, 356, 122, 622, 146, 640, 150, 700 }); box(0x070404, -128, 672, 58, 48); box(0x070404, 70, 672, 58, 48);
        poly(0x070404, { -58, 338, -66, 296, -44, 306, -52, 262, -22, 288, -14, 240, 8, 282, 30, 250, 28, 290, 56, 268, 44, 306, 66, 298, 58, 338 }); box(0x1C0F0B, -92, 392, 86, 94); box(0x1C0F0B, 6, 392, 86, 94);
        for (float x : { -110.f, 94.f }) { box(0xD8301C, x, 566, 16, 22); box(0xD8301C, x, 594, 16, 16); }
    }
    void hud(const Places& pl)      /* the parts in the HUD's own colours; X: the player's 1280 in the middle of the picture */
    {
        constexpr DWRITE_FONT_WEIGHT B = DWRITE_FONT_WEIGHT_BOLD; const float X = -640; const auto at = [&](Part n) { const Places::Item* i = pl.find(n); return i ? i->now : Box{}; };
        Box b = at(RADAR); float s = (float)pl.t[TL].s, x = X + (float)b.x0, y = (float)b.y0, w = (float)(b.x1 - b.x0), h = (float)(b.y1 - b.y0);
        box(0x0C0F11, x, y, w, h); poly(0x51565A, { x + w * .69f, y, x + w * .76f, y, x + w * .70f, y + h * .5f, x + w * .69f, y + h, x + w * .62f, y + h, x + w * .63f, y + h * .5f }); rim(C_BONE, x, y, w, h, 4 * s);
        poly(0xFFFFFF, { x + w / 2, y + h / 2 - 15 * s, x + w / 2 + 9 * s, y + h / 2 + 13 * s, x + w / 2 - 9 * s, y + h / 2 + 13 * s });
        b = at(TIMER); s = (float)pl.t[BL].s; x = X + (float)b.x0; y = (float)b.y0; w = (float)(b.x1 - b.x0); h = (float)(b.y1 - b.y0); box(0x0A0A0A, x, y, w, h); rim(0x8F8371, x, y, w, h, 3 * s);
        p.text(L"03:00", m + x + w / 2, y + h / 2, 30 * s, 0xF2A116, 1, 1, B, false);
        b = at(DPAD); x = X + (float)b.x0; y = (float)b.y0;
        for (auto c : { std::pair<float, float>{ 41, 14 }, { 16, 43 }, { 66, 43 } }) for (float g : { 1.f, .78f }) { const float u = x + c.first * s, v = y + c.second * s, q = g * s; poly(g == 1 ? 0xA9B9C4 : 0x1667B3, { u - 15 * q, v - 13 * q, u + 15 * q, v - 13 * q, u + 15 * q, v + 7 * q, u, v + 18 * q, u - 15 * q, v + 7 * q }); }
        box(0x10181F, x + 2 * s, y + 68 * s, 80 * s, 9 * s); box(0x2E9BF0, x + 2 * s, y + 68 * s, 57 * s, 9 * s);
        b = at(GUN); x = X + (float)b.x0; y = (float)b.y0; w = (float)(b.x1 - b.x0) / 93; h = (float)(b.y1 - b.y0) / 38; const auto gun = [&](float u, float v, float q, float r) { box(0xD8D4CC, x + u * w, y + v * h, q * w, r * h); };
        gun(2, 9, 5, 14); gun(7, 11, 46, 10); gun(53, 13, 36, 5); gun(72, 10, 4, 11); gun(24, 6, 16, 5); poly(0xD8D4CC, { x + 18 * w, y + 21 * h, x + 29 * w, y + 21 * h, x + 25 * w, y + 35 * h, x + 15 * w, y + 35 * h });
        const Move& t = pl.t[BC]; const auto weapon = [&](float u, float v, float q, float r, uint32_t rgb, float a) { const float x0 = X + (float)(t.s * u + t.x), y0 = (float)(t.s * v + t.y), w0 = q * (float)t.s, h0 = r * (float)t.s; poly(rgb, { x0 + w0 / 2, y0, x0 + w0, y0 + w0 * .75f, x0 + w0, y0 + h0, x0, y0 + h0, x0, y0 + w0 * .75f }, a); };
        for (float u : { 404.f, 451.f, 498.f, 545.f, 592.f, 793.f, 840.f, 887.f }) weapon(u, 664, 13, 32, 0xBEBEBE, .42f);
        weapon(746, 664, 13, 32, 0xD68C52, .8f); weapon(694, 634, 22, 66, 0x8C62D8, 1); weapon(698, 641, 14, 55, 0xD9D2EA, 1);
        b = at(HEALTH); s = (float)pl.t[BR].s; x = X + (float)b.x0; y = (float)b.y0; w = (float)(b.x1 - b.x0); box(0x0B0B0B, x, y, w, 21 * s); box(0x0B0B0B, x, y + 29 * s, w, 13 * s);
        box(0x22C531, x + 4 * s, y + 4 * s, w - 26 * s, 13 * s); box(0xD9C417, x + 4 * s, y + 32 * s, w - 26 * s, 7 * s); rim(0x8F8371, x, y, w, 21 * s, 2 * s); rim(0x8F8371, x, y + 29 * s, w, 13 * s, 2 * s);
        const Move& g = pl.t[LM]; p.text(L"Opponents: 6", m + X + (float)(g.s * 20 + g.x), (float)(g.s * 377 + g.y), 25 * (float)g.s, C_BONE, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }
    void display(const Spot& at)      /* the performance display with numbers of an example */
    {
        constexpr DWRITE_FONT_WEIGHT B = DWRITE_FONT_WEIGHT_BOLD, S = DWRITE_FONT_WEIGHT_SEMI_BOLD; if (at.mode == M_OFF) return;
        const float x = (float)at.x, y = (float)at.y, r = x + (float)at.w; const bool full = at.mode == M_FULL;
        if (!full) { p.text(L"FPS", x, y + 10, 15, C_BONE, 1, 0, S); p.text(L"120", x + (at.mode == M_FPS ? (float)at.w : 66.f), y + 8.5f, 23, C_LIT, 1, 2, B); if (at.mode == M_LOWS) { p.text(L"1% LOW", r - 42, y + 10, 15, C_BONE, 1, 2, S); p.text(L"98", r, y + 8.5f, 23, C_LIT, 1, 2, B); } return; }
        p.box(x, y, r, y + (float)at.h, 0x000000, .92f); p.frame(x, y + 27, r - x, (float)at.h - 28, 1.9f);
        p.text(L"FPS", x + 11, y + 14, 15, C_BONE, 1, 0, S, false); p.text(L"120", x + 66, y + 13, 22, C_LIT, 1, 2, B, false); p.text(L"1% LOW", r - 46, y + 14, 15, C_BONE, 1, 2, S, false); p.text(L"98", r - 11, y + 13, 22, C_LIT, 1, 2, B, false);
        const float base = y + 69; float was = base - 12; uint32_t q = 7; for (int i = 0; i < 34; i++) { q = q * 1664525u + 1013904223u; const float v = base - 11 - (float)(q >> 8 & 255) / 128 - (i == 9 ? 15 : i == 25 ? 8 : 0), u = x + 11 + 5.f * i;      /* 170 units: the last seconds */
            p.col(C_LIT, 1); p.rt->DrawLine(D2D1::Point2F(u, was), D2D1::Point2F(u + 5, v), p.br, 1.6f); was = v; }
        static const wchar_t* const row[5][2] = { { L"PROCESSOR", L"34%" }, { L"GRAPHICS CARD", L"72%" }, { L"GAME MEMORY", L"2.8 GB" }, { L"CARD MEMORY", L"3.1 GB" }, { L"RESOLUTION", L"2560 \u00d7 1440" } };
        for (int i = 0; i < 5; i++) { p.text(row[i][0], x + 11, y + 79.5f + 16 * i, 15.5f, C_BONE, 1, 0, S, false); p.text(row[i][1], r - 11, y + 79.5f + 16 * i, 15.5f, C_LIT, 1, 2, S, false); }
    }
};
void sketch(const TmDraw& d)
{
    Pen& p = d.p; Scene sc = tm_hud_picture(); sc.lay = 1; sc.parts = 1u << LIST; sc.high = 720; const float x = 742, y = 184, w = 480, h = (float)(w * 720 / sc.wide), f = h / 720;      /* as wide as the player's screen */
    const Set set = { (double)size_kept(), (double)distance_kept("hudSides"), (double)distance_kept("hudTopBottom") }; const Places pl = hud_places(sc, set, 0);
    static const char* const mode[] = { "\"off\"", "\"fps\"", "\"lows\"", "\"full\"" }, * const corner[] = { "\"top left\"", "\"top right\"", "\"bottom left\"", "\"bottom right\"" }; int m = 0, c = 1;
    for (int i = 0; i < 4; i++) { if (tm_row_val("perfDisplay") == mode[i]) m = i; if (tm_row_val("perfPlace") == corner[i]) c = i; }
    p.rt->PushAxisAlignedClip(D2D1::RectF(x, y, x + w, y + h), D2D1_ANTIALIAS_MODE_ALIASED); D2D1_MATRIX_3X2_F was; p.rt->GetTransform(&was);
    p.rt->SetTransform(D2D1::Matrix3x2F::Scale(f, f) * D2D1::Matrix3x2F::Translation(x, y) * *D2D1::Matrix3x2F::ReinterpretBaseType(&was));
    Sketch s = { p, (float)sc.wide / 2 }; s.evening(); s.hud(pl); s.display(place_now((Mode)m, (Corner)c, display_boxes(sc, set), {}, sc, set, false));
    p.rt->SetTransform(was); p.rt->PopAxisAlignedClip(); p.frame(x, y, w, h);
    p.text(L"IN A MATCH YOU SEE YOUR OWN HUD MOVE.", x + 2, y + h + 21, 17, C_BONE, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
}

const TmPageRows hud(TM_PAGE_HUD, 0, [](Tab& t) {
    t.rows = {
        { false, "hudSize", L"HUD SIZE", {}, 0, L"How large the parts of the HUD are. 100% is the size the game gives them.", true, hud_now },
        { false, "hudSides", L"LEFT AND RIGHT", {}, 0, L"Moves the left and right parts of the HUD in from the edges of the screen, or out to them.", true, hud_now },
        { false, "hudTopBottom", L"TOP AND BOTTOM", {}, 0, L"Moves the upper and lower parts of the HUD in from the edges of the screen, or out to them.", true, hud_now },
        { false, "perfDisplay", L"PERFORMANCE DISPLAY", { { "\"off\"", L"OFF" }, { "\"fps\"", L"FPS", L"FPS: how many frames a second are shown." }, { "\"lows\"", L"FPS + LOWS", L"1% LOW: the frame rate in the slowest hundredth of the last minute." },
            { "\"full\"", L"FULL", L"Also the last 4 seconds, load and memory. A line marked red is what holds the frame rate back." } }, 0, L"", true, perf_now },
        { false, "perfPlace", L"PERFORMANCE CORNER", { { "\"top right\"", L"TOP RIGHT" }, { "\"top left\"", L"TOP LEFT" }, { "\"bottom left\"", L"BOTTOM LEFT" }, { "\"bottom right\"", L"BOTTOM RIGHT" } }, 0, L"The corner the performance display stands in. It keeps clear of the HUD.", true, perf_now },
        { false, "perfKey", L"PERFORMANCE KEY", { { "\"off\"", L"OFF" } }, 10, L"The key that switches the performance display: off, FPS, FPS + LOWS, FULL.", true, perf_now, nullptr, in_use } };
    for (int i = 1; i <= 10; i++) t.rows[5].c.push_back({ "\"F" + std::to_string(i) + "\"", L"F" + std::to_wstring(i) });
    void (*const look[6])(Row&) = { look_size, look_sides, look_top, look_display, look_corner, look_key }; for (int i = 0; i < 6; i++) { t.rows[i].look = look[i]; if (i < 3) look[i](t.rows[i]); }
    t.right = 700; t.side = sketch; t.whole = board; t.shown = [](bool on) { s_board = on && tm_hud_over_match(); tm_hud_preview(s_board); };
});
}   // namespace

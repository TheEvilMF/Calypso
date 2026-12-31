// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* What the pictures over a watched match look like (tm_watch_draw.cpp hands them the numbers). Only Pen in here, so that tests/watch can draw them without the game. Units of 1280 x 720.
 * Made for a stream of 1080p: nothing below 15 units high, light letters on dark torn strokes, one red. In a match of two sides each side has a colour, everywhere the same. */
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "tm_page_draw.h"
namespace tm_watch_look {
constexpr DWRITE_FONT_WEIGHT SEMI = DWRITE_FONT_WEIGHT_SEMI_BOLD, BOLD = DWRITE_FONT_WEIGHT_BOLD;
constexpr uint32_t GREEN = 0x6FC95E, YELLOW = 0xE3B341, RED = 0xE5432E, GROUND = 0x0A0605, SIDE_LIT[2] = { 0xF08A6E, 0x8CC4E8 } /* letters */, SIDE_RED[2] = { C_RED, 0x3F7FA8 } /* strokes */, SIDE_DARK[2] = { 0x7A2517, 0x1F4D6B };

struct Man { int place = -1, rank = 0, kills = 0, deaths = 0, points = 0 /* what decides the match, see Counts */, side = 0; bool out = false; std::wstring name, car; bool operator==(const Man&) const = default; };
/* The one number a match is ranked by and ends on (the title's row of points, +0xC) and what it is made of (0x002971E0): that says the mode, and in a DEATHMATCH the room's SCORING RULES. The first column, the sums of the sides and the goal all show it. */
enum class Counts { KILLS /* DOG EAT DOG; killing himself costs one */, NET_KILLS /* NET DOG: less his deaths */, DAMAGE /* CARNAGE: what he did to others */, NET_DAMAGE /* NET CARNAGE: less what was done to him */, POINTS /* HUNTED */, LIVES };
struct Board { bool on = false; int mode = 0, followed = -1; Counts by = Counts::KILLS; int sum[2] = {}; std::vector<Man> men; bool operator==(const Board&) const = default; };
struct Head { bool on = false; int mode = 0; Counts by = Counts::KILLS; int limit = 0, left = 0, clock = 0, sum[2] = {}; bool operator==(const Head&) const = default; };
struct Line { std::wstring who, whom; int rank = 0, by = -1, of = -1 /* their sides, -1: none */; bool fresh = false; bool operator==(const Line&) const = default; };      /* who empty: he died by himself, or (rank) is out */
struct Plate { bool on = false; Man man /* place -1: only how */; int mode = 0; Counts by = Counts::KILLS; std::string way; bool operator==(const Plate&) const = default; };

inline bool two(int mode) { return mode >= 3 && mode <= 5; }
inline bool life(int mode) { return mode == 1 || mode == 4; }
inline Counts counts(int mode, int rules, bool pool = false) { return life(mode) ? pool ? Counts::KILLS /* the lives are the side's, not his */ : Counts::LIVES : mode == 2 || mode == 5 ? Counts::POINTS : mode == 6 || rules == 0 ? Counts::KILLS : rules == 1 ? Counts::NET_KILLS : rules == 2 ? Counts::DAMAGE : rules == 3 ? Counts::NET_DAMAGE : Counts::POINTS; }
inline const wchar_t* counts_word(Counts c) { static const wchar_t* const n[] = { L"KILLS", L"NET KILLS", L"DAMAGE", L"NET DAMAGE", L"POINTS", L"LIVES" }; return n[(int)c]; }
inline void number(Pen& p, int v, float x, float y, float size, float most, uint32_t rgb, int align) { const std::wstring s = std::to_wstring(v); const float w = p.width(s, size, BOLD), z = w > most ? size * most / w : size; p.text(s, x, y, z, rgb, 1, align, BOLD, false); }      /* damage has four digits and more: never wider than its place */
inline const wchar_t* mode_name(int m) { static const wchar_t* const n[] = { L"DEATHMATCH", L"LAST MAN STANDING", L"HUNTED", L"TEAM DEATHMATCH", L"TEAM LAST MAN", L"TEAM HUNTED", L"NUKE", L"ELECTRIC CAGE" /* CAGE: Death Match to the title */ }; return m >= 0 && m < 8 ? n[m] : L""; }
constexpr int CAGE = 7;
inline std::wstring rank_word(int n) { const int t = n % 100, e = n % 10; return std::to_wstring(n) + (t > 10 && t < 14 ? L"TH" : e == 1 ? L"ST" : e == 2 ? L"ND" : e == 3 ? L"RD" : L"TH"); }
inline std::wstring fit(Pen& p, std::wstring s, float size, DWRITE_FONT_WEIGHT w, float most) { if (p.width(s, size, w) <= most) return s; while (s.size() > 1) { s.pop_back(); while (!s.empty() && s.back() == L' ') s.pop_back(); if (p.width(s + L"\u2026", size, w) <= most) break; } return s + L"\u2026"; }
/* A stroke with a second, thinner one under it: how the title paints its own bars. */
inline void slab(Pen& p, float x0, float x1, float y, float h, uint32_t rgb, float a, uint32_t seed, uint32_t under, float ends = 1) { p.stroke(x0 + 2, x1 - 1, y + 3, h, under, 0.9f * a, seed + 31, ends); p.stroke(x0, x1, y, h, rgb, a, seed, ends); }

/* ---- the head, at the top in the middle: the clock on red, beside it what is played and for what, or the two sides with their sums ---- */
constexpr float H_W = 660, H_H = 70, H_Y = 12, H_CLOCK = 58;
inline void head(Pen& p, const Head& b)
{
    const float m = H_W / 2, y = 25; const std::wstring goal = life(b.mode) ? (b.left > 0 ? std::to_wstring(b.left) + L" LEFT" : L"") : b.limit ? L"FIRST TO " + std::to_wstring(b.limit) + (b.by == Counts::KILLS ? L"" : std::wstring(L" ") + counts_word(b.by)) : L""; wchar_t c[16]; swprintf(c, 16, L"%d:%02d", b.clock / 60, b.clock % 60);
    if (two(b.mode)) {
        for (int i = 0; i < 2; i++) { const float s = i ? 1.0f : -1.0f, in = m + s * (H_CLOCK - 6), out = m + s * 246; slab(p, std::min(in, out), std::max(in, out), y, 36, SIDE_DARK[i], 0.93f, 71 + (uint32_t)i, GROUND);
            number(p, b.sum[i], m + s * (b.sum[i] > 999 || b.sum[i] < -99 ? 101 : 88), y - 0.5f, 31, 72, C_LIT, 1); p.text(i ? L"TEAM 2" : L"TEAM 1", m + s * 172, y, 21, C_LIT, 1, 1, BOLD, false); }
        const std::wstring w = std::wstring(mode_name(b.mode)) + (goal.empty() ? L"" : L"   " + goal); const float half = p.width(w, 15, SEMI) / 2 + 16; p.stroke(m - half, m + half, 58.5f, 18, GROUND, 0.82f, 13); p.text(w, m, 58, 15, C_LIT, 1, 1, SEMI, false); }
    else {
        p.stroke(m - H_CLOCK - 28 - p.width(mode_name(b.mode), 19, BOLD), goal.empty() ? m + H_CLOCK : m + H_CLOCK + 28 + p.width(goal, 19, BOLD), y, 33, GROUND, 0.82f, 17); p.text(mode_name(b.mode), m - H_CLOCK - 8, y, 19, C_LIT, 1, 2, BOLD, false); if (!goal.empty()) p.text(goal, m + H_CLOCK + 8, y, 19, C_BONE, 1, 0, BOLD, false); }
    const bool late = b.clock <= 30 && b.clock >= 0; slab(p, m - H_CLOCK, m + H_CLOCK, y, 42, late ? RED : C_TAB, 1, 41, GROUND); p.text(c, m, y - 1, 34, C_LIT, 1, 1, BOLD, false);
}

/* ---- the leaderboard, at the left. Under each name lies a hole for his bar of health, one of the quads ---- */
constexpr float B_W = 318, B_ROW = 27, B_TOP = 26, B_SIDE = 28, B_NAME = 48, B_BAR = 156, B_KILLS = 252, B_DEATHS = 304, B_Y = 16, BAR_IN = 21.2f, BAR_THICK = 3.4f;
struct Rows { float h = 0; std::vector<std::pair<int, float>> at; float side[2] = { -1, -1 }; };      /* place, upper edge of his row; the bars of the two sides */
inline Rows rows(const Board& b)
{
    Rows r; float y = B_TOP; const bool t = two(b.mode); for (int s = 0; s < (t ? 2 : 1); s++) { bool any = false; for (const Man& m : b.men) any |= !t || m.side == s; if (!any) continue; if (t) { r.side[s] = y; y += B_SIDE; } for (const Man& m : b.men) if (!t || m.side == s) { r.at.emplace_back(m.place, y); y += B_ROW; } y += 3; }
    r.h = y + 3; return r;
}
inline void board(Pen& p, const Board& b)
{
    const Rows r = rows(b); const bool t = two(b.mode), pool = life(b.mode) && b.by != Counts::LIVES, deaths = b.by == Counts::KILLS; p.box(0, 10, B_W, r.h, GROUND, 0.60f); p.torn(0, r.h - 1, B_W, r.h - 1, 2.6f, 9, t ? 0x4A3E38 : C_TAB); p.torn(B_W, 10, B_W, r.h, 2, 21, 0x2A201C);
    slab(p, -6, B_W + 4, 13, 24, C_TAB, 1, 3, GROUND); p.text(L"LEADERBOARD", 12, 12.5f, 18, C_LIT, 1, 0, BOLD, false); p.text(counts_word(b.by), B_KILLS + 6, 13, 15, C_LIT, 1, 2, SEMI, false); p.text(deaths ? L"DEATHS" : L"KILLS", B_DEATHS + 4, 13, 15, 0xE8C9BC, 1, 2, SEMI, false);
    for (int s = 0; s < 2; s++) if (r.side[s] >= 0) { const float y = r.side[s] + B_SIDE / 2 + 1; p.stroke(3, B_W - 3, y, B_SIDE - 6, SIDE_DARK[s], 0.95f, 51 + (uint32_t)s); p.text(s ? L"TEAM 2" : L"TEAM 1", 14, y - 0.5f, 17, C_LIT, 1, 0, BOLD, false); number(p, b.sum[s], B_KILLS, y - 0.5f, 18, 60, C_LIT, 2); if (pool) p.text(L"LIVES", B_DEATHS + 4, y, 15, C_LIT, 1, 2, SEMI, false); }
    for (const auto& [place, y] : r.at) {
        const Man* q = nullptr; for (const Man& m : b.men) if (m.place == place) q = &m; if (!q) continue; const Man& m = *q; const float at = y + 11; const bool on = place == b.followed; const uint32_t c = m.out ? C_DIM : C_LIT, red = t ? SIDE_RED[m.side & 1] : C_RED;
        if (on) p.stroke(4, B_W - 4, y + B_ROW / 2, B_ROW - 1, t ? SIDE_DARK[m.side & 1] : C_TAB, 0.95f, 5 + (uint32_t)place); else p.box(10, y + B_ROW - 0.6f, B_W - 10, y + B_ROW, 0x6E5F55, 0.35f);
        p.text(std::to_wstring(m.rank), 28, at + 1, 18, m.out ? C_DIM : on ? C_LIT : m.rank <= 3 ? 0xE8C27A : C_MID, 1, 1, BOLD, false); if (t && !on) p.box(4, y + 4, 7, y + B_ROW - 4, red, m.out ? 0.4f : 1);
        const std::wstring n = fit(p, m.name, 18, BOLD, m.car.empty() ? 158.0f : 128.0f); p.text(n, B_NAME, at - 0.5f, 18, c, 1, 0, BOLD, false); const float from = B_NAME + p.width(n, 18, BOLD) + 7, room = B_KILLS - std::max(26.0f, std::min(44.0f, p.width(std::to_wstring(m.points), 20, BOLD)) + 7) - from; if (!m.car.empty() && room > 30) p.text(fit(p, m.car, 15, SEMI, room), from, at + 0.5f, 15, on ? 0xE8C9BC : m.out ? C_DIM : 0xA2968A, 1, 0, SEMI, false);
        if (m.out) p.text(L"OUT", B_KILLS, at + 1, 17, C_DIM, 1, 2, BOLD, false); else { number(p, m.points, B_KILLS, at + 1, 20, 44, C_LIT, 2); p.hole(B_NAME, y + BAR_IN, B_NAME + B_BAR, y + BAR_IN + BAR_THICK); }
        p.text(std::to_wstring(deaths ? m.deaths : m.kills), B_DEATHS, at + 1, 18, m.out ? C_DIM : C_BONE, 1, 2, SEMI, false); }
}

/* ---- who blew up whom, at the right, the newest below on red for a moment ---- */
constexpr float K_W = 480, K_ROW = 33, K_Y = 14;
inline void feed(Pen& p, const std::vector<Line>& l)
{
    float y = K_ROW / 2; uint32_t seed = 60; for (const Line& i : l) {
        const auto rgb = [&](int side) { return side < 0 || i.fresh ? (uint32_t)C_LIT : SIDE_LIT[side & 1]; };      /* fresh: on the colour of who did it */
        const std::wstring whom = fit(p, i.whom, 20, BOLD, 172), who = fit(p, i.who, 20, BOLD, 172), word = !who.empty() ? L"KILLED" : i.rank ? L"IS OUT" : L"DIED", last = who.empty() && i.rank ? rank_word(i.rank) : L"";
        const float a = p.width(whom, 20, BOLD), b = p.width(word, 17, BOLD), c = who.empty() ? 0 : p.width(who, 20, BOLD) + 11, d = last.empty() ? 0 : p.width(last, 20, BOLD) + 11, all = a + b + 11 + c + d; float x = K_W - 18 - all;
        slab(p, x - 16, K_W - 2, y, K_ROW - 7, !i.fresh ? GROUND : i.by >= 0 ? SIDE_DARK[i.by & 1] : C_TAB, i.fresh ? 0.97f : 0.80f, seed++, GROUND); const uint32_t bang = i.fresh ? 0xFFD9A0u : RED;
        if (!who.empty()) { p.text(who, x, y - 0.5f, 20, rgb(i.by), 1, 0, BOLD, false); x += c; p.text(word, x, y, 17, bang, 1, 0, BOLD, false); x += b + 11; p.text(whom, x, y - 0.5f, 20, i.of < 0 ? i.fresh ? C_LIT : C_BONE : rgb(i.of), 1, 0, BOLD, false); }
        else { p.text(whom, x, y - 0.5f, 20, rgb(i.of), 1, 0, BOLD, false); x += a + 11; p.text(word, x, y, 17, last.empty() ? C_MID : bang, 1, 0, BOLD, false); x += b + 11; if (!last.empty()) p.text(last, x, y - 0.5f, 20, C_BONE, 1, 0, BOLD, false); }
        y += K_ROW; }
}

/* ---- the plate, at the bottom: whose picture this is. His bar of health shows through a hole in it; over it, for two seconds, how he is shown ---- */
constexpr float F_W = 540, F_H = 78, F_X = 640 - F_W / 2, F_Y = 720 - 18 - F_H, F_OVER = 30, F_RANK = 92, BAR_X = F_RANK + 14, BAR_Y = 56, BAR_W = F_W - BAR_X - 20, BAR_H = 11;
inline void label(Pen& p, const std::wstring& w, float x, float y) { const float a = p.width(w, 19, BOLD) / 2 + 18; slab(p, x - a, x + a, y, 24, C_TAB, 0.97f, 9, GROUND); p.text(w, x, y - 0.5f, 19, C_LIT, 1, 1, BOLD, false); }
inline void plate(Pen& p, const Plate& f)
{
    const Man& m = f.man; const bool t = two(f.mode), deaths = f.by == Counts::KILLS; const float y = F_OVER; if (m.place < 0) { if (!f.way.empty()) label(p, tm_wide_text(f.way.c_str()), F_W / 2, y + 41); return; } const uint32_t red = t ? SIDE_RED[m.side & 1] : C_TAB; if (!f.way.empty()) label(p, tm_wide_text(f.way.c_str()), F_W / 2, 13);
    p.stroke(30, F_W, y + 41, 70, GROUND, 0.84f, 23, 1.4f); slab(p, 0, F_RANK, y + 40, 66, red, 1, 29, GROUND, 1.2f);
    const std::wstring r = m.rank ? rank_word(m.rank) : L""; p.text(r, F_RANK / 2 - 1, y + 39, 38, C_LIT, 1, 1, BOLD, false);
    struct { std::wstring n; const wchar_t* w; } col[2] = { { std::to_wstring(m.points), counts_word(f.by) }, { std::to_wstring(deaths ? m.deaths : m.kills), deaths ? L"DEATHS" : L"KILLS" } }; float x = F_W - 22;
    if (m.out) { p.text(L"OUT", x, y + 28, 28, C_MID, 1, 2, BOLD, false); x -= p.width(L"OUT", 28, BOLD) + 14; }
    else for (int i = 1; i >= 0; i--) { p.text(col[i].w, x, y + 31, 15, C_MID, 1, 2, SEMI, false); x -= p.width(col[i].w, 15, SEMI) + 6; p.text(col[i].n, x, y + 28, 28, i ? C_BONE : C_LIT, 1, 2, BOLD, false); x -= p.width(col[i].n, 28, BOLD) + 16; }
    const float most = x - BAR_X - 4; const std::wstring name = fit(p, m.name, 28, BOLD, most); p.text(name, BAR_X, y + 27, 28, C_LIT, 1, 0, BOLD, false); const float from = BAR_X + p.width(name, 28, BOLD) + 10; if (!m.car.empty() && x - from > 34) p.text(fit(p, m.car, 17, SEMI, x - from), from, y + 30.5f, 17, C_MID, 1, 0, SEMI, false);
    p.hole(BAR_X, y + BAR_Y, BAR_X + BAR_W, y + BAR_Y + BAR_H);
}

/* ---- name and health over a car. A label stands over its own car or nowhere: the nearest car first, at its place; one behind it goes up over it, as far as one label is high, and fades where that is not enough. ---- */
struct Tag { uint32_t place; float far_away, x, y /* over his roof, pixels of the window */, size, a, wide /* the name, units */; }; struct TagBox { float x0, y0, x1, y1; };
constexpr float TAG_H = 38, TAG_UP = 1.1f * TAG_H + 14, TAG_NEAR = 90;      /* TAG_UP: units it may stand above its place; 10 more and it is gone */
/* How much of a label a car in the picture has: x, y are his middle, 1 the edge of the picture. A car outside it has none. */
inline float tag_seen(float x, float y) { return std::clamp((1.02f - std::max(std::fabs(x), std::fabs(y))) / 0.04f, 0.0f, 1.0f); }
inline void tags_stand(Tag* t, int n, TagBox* at, float k)      /* sorts them, the nearest first; a: 0 where one has no room */
{
    std::sort(t, t + n, [](const Tag& a, const Tag& b) { return a.far_away != b.far_away ? a.far_away < b.far_away : a.place < b.place; });
    for (int i = 0; i < n; i++) { const float half = std::max(t[i].wide + 14, 96.0f) / 2 * t[i].size * k, h = TAG_H * t[i].size * k; TagBox b = { t[i].x - half, t[i].y - h, t[i].x + half, t[i].y };
        for (int j = 0, turns = 0; j < i && turns < 4 * n; j++, turns++) if (t[j].a > 0 && b.x0 < at[j].x1 && b.x1 > at[j].x0 && b.y0 < at[j].y1 && b.y1 > at[j].y0) { b.y1 = at[j].y0 - 2 * k; b.y0 = b.y1 - h; j = -1; }      /* up, and from the front again: it may lie on another one now */
        t[i].a *= std::clamp((TAG_UP + 10 - (t[i].y - b.y1) / k) / 10, 0.0f, 1.0f); at[i] = b; }
}

/* ---- the keys, two lines over the plate; or, for everybody, who watches: at the top ---- */
constexpr float W_W = 1120, W_H = 74;
struct Keys { std::vector<Pen::Hint> line[2]; };
struct Own { std::wstring (*key)(const char* job); int (*button)(const char* job); };      /* what he has set (tm_keys_page.cpp): the key of a job, the number of its button */
inline Keys key_lines(int kind, bool free, const Own* own = nullptr)      /* kind: cellPad_prompt_kind(): 0 the keyboard, 2 and 3 PlayStation, 4 Nintendo, else Xbox; own: without it the usual keys */
{
    static const struct { const char* job; const wchar_t* key; int button; } J[] = { { "NEXT", L"E", 9 }, { "PREV", L"Q", 8 }, { "CAMERA", L"C", 15 }, { "FREE", L"V", 14 }, { "DIRECTOR", L"SPACE", 12 }, { "MAP", L"M", 5 }, { "BOARD", L"1", 0 }, { "NAMES", L"2", 3 }, { "KILLS", L"3", 1 }, { "PLATE", L"4", 2 },
        { "CLEAN", L"H", 7 }, { "KEYS", L"I", 13 }, { "FAST", L"SHIFT", 6 }, { "UP", L"R", 11 }, { "DOWN", L"F", 10 }, { "FORWARD", L"W", -1 }, { "BACK", L"S", -1 }, { "LEFT", L"A", -1 }, { "RIGHT", L"D", -1 } };
    static const wchar_t* const SIGN[3][16] = { { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"START", L"VIEW", L"LS", L"RS", L"LB", L"RB", L"LT", L"RT", L"A", L"B", L"X", L"Y" }, { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"OPTIONS", L"SHARE", L"L3", L"R3", L"L1", L"R1", L"L2", L"R2", L"\u2715", L"\u25cb", L"\u25a1", L"\u25b3" },
        { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"PLUS", L"MINUS", L"L3", L"R3", L"L", L"R", L"ZL", L"ZR", L"B", L"A", L"Y", L"X" } };      /* in the order of input.cfg's buttons */
    static const uint32_t FACE[4] = { 0x6FC95E, 0xE4584C, 0x5B9BE0, 0xE2B53A }; const uint32_t c = 0xE8E0D6; const bool pad = kind != 0; const int maker = kind == 2 || kind == 3 ? 1 : kind == 4 ? 2 : 0; using Line = std::vector<Pen::Hint>;
    const auto sign = [&](int b) { return Pen::Hint{ b == 5 && kind == 3 ? L"CREATE" : SIGN[maker][b], L"", b >= 12 && !maker ? FACE[b - 12] : c }; };
    /* the jobs' keys side by side, the words after the last of them; a job without a key is not there */
    const auto add = [&](Line& l, std::initializer_list<const char*> jobs, const wchar_t* words) { Pen::Hint last; bool any = false; for (const char* job : jobs) for (const auto& j : J) if (!strcmp(j.job, job)) {
        Pen::Hint h; if (pad) { const int b = own ? own->button(job) : j.button; if (b < 0) continue; h = sign(b); } else { const std::wstring k = own ? own->key(job) : j.key; if (k.empty()) continue; h = { k, L"", c }; } if (any) l.push_back(last); last = h; any = true; }
        if (any) { last.words = words; l.push_back(last); } };
    Keys o; Line &a = o.line[0], &b = o.line[1]; add(a, { "PREV", "NEXT" }, L"PLAYER"); add(a, { "CAMERA" }, L"CAMERA"); add(a, { "FREE" }, free ? L"BACK TO HIM" : L"FREE CAMERA"); add(a, { "DIRECTOR" }, L"DIRECTOR"); add(a, { "CLEAN" }, L"ALL OFF");
    if (pad) { Pen::Hint m = sign(4); m.words = L"MENU"; a.push_back(m); } else a.push_back({ L"ESC", L"MENU", c });
    if (free) { if (pad) { b.push_back({ L"L", L"FLY", c }); b.push_back({ L"R", L"LOOK", c }); add(b, { "DOWN", "UP" }, L"DOWN AND UP"); add(b, { "FAST" }, L"HOLD: FAST"); } else { add(b, { "FORWARD", "LEFT", "BACK", "RIGHT" }, L"FLY"); b.push_back({ L"MOUSE", L"LOOK", c }); add(b, { "UP", "DOWN" }, L"UP AND DOWN"); add(b, { "FAST" }, L"FAST"); } add(b, { "MAP" }, L"MAP"); }
    else { add(b, { "BOARD" }, L"BOARD"); add(b, { "NAMES" }, L"NAMES"); add(b, { "KILLS" }, L"KILLS"); add(b, { "PLATE" }, L"PLATE"); add(b, { "MAP" }, L"MAP"); b.push_back({ pad ? L"R" : L"MOUSE", L"LOOK AROUND", c }); }
    add(b, { "KEYS" }, L"THESE KEYS"); return o;
}
/* In a layer of w x W_MOST units, its lower edge below: as many lines as it takes, their middle as near to `middle` as the layer lets them. */
constexpr float W_LINE = 31, W_MOST = W_H + 2 * W_LINE;
inline void keys(Pen& p, const Keys& all, float w = W_W, float middle = W_W / 2)
{
    const auto wide = [&](const Pen::Hint& i) { return 2 * p.key_half(i.button, i.button.size() < 2) + (i.words.empty() ? 5 : 7 + p.width(i.words, 18, SEMI) + 22); }; const float room = w - 56 + 22;
    std::vector<std::vector<Pen::Hint>> lines; std::vector<float> length; const auto fill = [&](const std::vector<Pen::Hint>& l, float to) { bool first = true; for (size_t a = 0; a < l.size();) {
        size_t b = a; float x = 0; do x += wide(l[b]); while (l[b++].words.empty() && b < l.size()); if (first || length.back() + x > to) { lines.emplace_back(); length.push_back(0); first = false; }      /* keys that belong together stay together */
        lines.back().insert(lines.back().end(), l.begin() + a, l.begin() + b); length.back() += x; a = b; } };
    for (const auto& l : all.line) fill(l, room);
    if (lines.size() > 2) {      /* not as wide as the two need: all of them in as few lines as go, equally long */
        std::vector<Pen::Hint> one = all.line[0]; one.insert(one.end(), all.line[1].begin(), all.line[1].end()); const auto again = [&](float to) { lines.clear(); length.clear(); fill(one, to); return lines.size(); };
        const size_t n = again(room); float a = room / 3, b = room; for (int i = 0; i < 9; i++) { const float m = (a + b) / 2; (again(m) > n ? a : b) = m; } again(b); }
    const int n = (int)lines.size(); float most = 0; for (float& l : length) most = std::max(most, l -= 22); const float half = most / 2 + 26, h = W_H + (n - 2) * W_LINE, top = W_MOST - h, m = std::clamp(middle, std::min(half + 2, w / 2), std::max(w - half - 2, w / 2));
    p.stroke(m - half, m + half, top + h / 2, h - 6, GROUND, 0.82f, 33, 1.3f);
    for (int k = 0; k < n; k++) { float x = m - length[k] / 2; const float y = top + h / 2 + (k - (n - 1) * 0.5f) * W_LINE; for (const auto& i : lines[k]) { const float r = p.key_half(i.button, i.button.size() < 2); p.key(x + r, y, i.button, i.rgb, i.button.size() < 2); x += 2 * r; if (i.words.empty()) { x += 5; continue; } x += 7; p.text(i.words, x, y - 0.5f, 18, C_LEGEND, 1, 0, SEMI, false); x += p.width(i.words, 18, SEMI) + 22; } }
}
constexpr float N_W = 640, N_H = 36;
inline void note(Pen& p, const std::wstring& s) { const std::wstring t = fit(p, s, 20, BOLD, N_W - 70); const float a = p.width(t, 20, BOLD) / 2 + 24; slab(p, N_W / 2 - a, N_W / 2 + a, 16, 28, C_TAB, 0.97f, 19, GROUND); p.text(t, N_W / 2, 15.5f, 20, C_LIT, 1, 1, BOLD, false); }
}

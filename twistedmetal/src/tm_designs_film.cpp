// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * CUSTOM PAINT SHOP with six lines: the menus' film (ui/gfx/ui.gfx) gets a second, higher drawing of the page's black box, its dotted lines and the
 * blood behind it, each made from the film's own when the port makes its copy of it (tm_prompts.cpp). Nothing of the title's is kept in here.
 *
 * Each of the three becomes a clip with a name and two pictures: the first is the title's own drawing, untouched, the second the higher one. The page's own
 * time line moves and fades the clip as it did the drawing. tm_designs_menu.cpp shows the second picture while the row DESIGN is there.
 * Higher means: what is above a line stays, what is below another one goes down by one row, and only the part between them (straight sides, the long drips)
 * is drawn out. So head, corners and drops keep their shape.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "tm_designs_film.h"
#include "tm_designs_on.h"

namespace {
using Bytes = std::vector<uint8_t>;
enum : uint32_t { END = 0, SHOW = 1, ACTION = 12, PLACE2 = 26, REMOVE2 = 28, SPRITE = 39, PLACE3 = 70 };
constexpr uint32_t FIRST = 61500;      /* 61500..61505. The game ends at 1706, the port's others are 60000..61099 and 62000..62199 */

/* The three, in the order of the page's depths: whose name, at which depth, and between which heights (of the drawing itself, in 1/20) it is drawn out */
struct Part { uint32_t depth; const char* name; int from, to; };
const Part k_part[3] = { { 3, TM_FILM_BOX, -72 * 20, 78 * 20 }, { 255, TM_FILM_LINES, 9 * 20, 113 * 20 }, { 416, TM_FILM_BLOOD, 294 * 20, 429 * 20 } };
constexpr int ROW = (int)(TM_FILM_ROW * 20 + 0.5);
constexpr uint32_t UNDER = 4;      /* the depth right above the box: the row DESIGN goes there, so that the row below it is drawn over its red bar, as with all rows of the title's */

uint32_t u16(const uint8_t* p) { return p[0] | (uint32_t)p[1] << 8; }
void put16(Bytes& o, uint32_t v) { o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); }
struct Tag { uint32_t code; size_t at, body, n; };
bool next(const uint8_t* d, size_t end, size_t& p, Tag& t)
{
    if (p + 2 > end) return false;
    const uint32_t h = u16(d + p); t.at = p; t.code = h >> 6; t.n = h & 63; p += 2;
    if (t.n == 63) { if (p + 4 > end) return false; t.n = u16(d + p) | (size_t)u16(d + p + 2) << 16; p += 4; }
    t.body = p; if (t.n > end - p) return false; p += t.n; return true;
}
void put_tag(Bytes& o, uint32_t code, const Bytes& b) { put16(o, code << 6 | 63); put16(o, (uint32_t)b.size()); put16(o, (uint32_t)(b.size() >> 16)); o.insert(o.end(), b.begin(), b.end()); }

struct In {      /* bits, the highest first */
    const uint8_t* d; size_t end, at; bool bad = false;      /* at: in bits */
    uint32_t u(int n) { uint32_t v = 0; while (n-- > 0) { if (at >> 3 >= end) { bad = true; return 0; } v = v << 1 | (d[at >> 3] >> (7 - (at & 7)) & 1u); at++; } return v; }
    int s(int n) { const uint32_t v = u(n); return n && v >> (n - 1) & 1u ? (int)(v - (n < 32 ? 1u << n : 0u)) : (int)v; }
    size_t byte() { at = (at + 7) & ~(size_t)7; return at >> 3; }
};
struct Out {
    Bytes& o; int left = 0;
    void u(uint32_t v, int n) { while (n-- > 0) { if (!left) { o.push_back(0); left = 8; } o.back() |= (uint8_t)((v >> n & 1u) << --left); } }
    void align() { left = 0; }
};
int bits(std::initializer_list<int> v) { int n = 0; for (int x : v) { int k = 1; while (x < -(1 << (k - 1)) || x >= 1 << (k - 1)) k++; n = std::max(n, k); } return n; }

/* A drawing (DefineShape 1 to 4, plain colours) once more under another number, drawn out */
bool stretch(uint32_t code, const uint8_t* d, size_t n, uint32_t id, const Part& part, Bytes& to)
{
    if (code != 2 && code != 22 && code != 32 && code != 83) return false;
    const auto y_of = [&](int y) { return y <= part.from ? y : y >= part.to ? y + ROW : y + (int)std::lround((double)ROW * (y - part.from) / (part.to - part.from)); };
    In in{ d, n, 16 }; Bytes o; put16(o, id); Out w{ o };
    const auto box = [&] { const int k = (int)in.u(5), a = in.s(k), b = in.s(k), y0 = y_of(in.s(k)), y1 = y_of(in.s(k)); in.byte(); const int q = bits({ a, b, y0, y1 }); w.u((uint32_t)q, 5); for (int v : { a, b, y0, y1 }) w.u((uint32_t)v, q); w.align(); };
    const auto styles = [&]() -> bool {      /* as they are */
        const size_t at = in.byte(); size_t p = at; const size_t colour = code >= 32 ? 4 : 3;
        for (int lines = 0; lines < 2; lines++) {
            if (p >= n) return false; size_t c = d[p++]; if (c == 255) { if (p + 2 > n) return false; c = u16(d + p); p += 2; }
            for (; c; c--) { if (p >= n) return false; if (!lines) { if (d[p]) return false; p += 1 + colour; } else if (code == 83) return false; else p += 2 + colour; } }
        if (p > n) return false; o.insert(o.end(), d + at, d + p); in.at = p << 3; return true; };
    box(); if (code == 83) { box(); if (in.at >> 3 >= n) return false; o.push_back(d[in.at >> 3]); in.at += 8; }
    if (!styles()) return false;
    int fills = (int)in.u(4), lines = (int)in.u(4); w.u((uint32_t)fills, 4); w.u((uint32_t)lines, 4); int x = 0, y = 0;
    for (;;) {
        if (in.bad) return false;
        if (!in.u(1)) {
            const uint32_t is = in.u(5); w.u(is, 6); if (!is) break;
            if (is & 1) { const int k = (int)in.u(5); x = in.s(k); y = in.s(k); const int q = bits({ x, y_of(y) }); w.u((uint32_t)q, 5); w.u((uint32_t)x, q); w.u((uint32_t)y_of(y), q); }
            for (int b : { 2, 4 }) if (is & (uint32_t)b) w.u(in.u(fills), fills);
            if (is & 8) w.u(in.u(lines), lines);
            if (is & 16) { w.align(); if (!styles()) return false; fills = (int)in.u(4); lines = (int)in.u(4); w.u((uint32_t)fills, 4); w.u((uint32_t)lines, 4); }
            continue; }
        const bool straight = in.u(1) != 0; const int k = (int)in.u(4) + 2, was = y_of(y); w.u(straight ? 3 : 2, 2);
        if (straight) {
            int dx = 0, dy = 0; const bool both = in.u(1) != 0, down = !both && in.u(1) != 0; if (both || !down) dx = in.s(k); if (both || down) dy = in.s(k);
            x += dx; y += dy; const int to_y = y_of(y) - was, q = std::max(2, both ? bits({ dx, to_y }) : bits({ down ? to_y : dx })); if (q > 17) return false;
            w.u((uint32_t)q - 2, 4); w.u(both, 1); if (!both) w.u(down, 1); if (both || !down) w.u((uint32_t)dx, q); if (both || down) w.u((uint32_t)to_y, q); }
        else {
            const int cx = in.s(k), cy = in.s(k), ax = in.s(k), ay = in.s(k), c = y_of(y + cy), a = y_of(y + cy + ay), q = std::max(2, bits({ cx, c - was, ax, a - c })); if (q > 17) return false;
            x += cx + ax; y += cy + ay; w.u((uint32_t)q - 2, 4); for (int v : { cx, c - was, ax, a - c }) w.u((uint32_t)v, q); }
    }
    put_tag(to, code, o); return !in.bad;
}
/* The clip with both: the title's own (a drawing or a clip) stands still in the first picture */
void clip(uint32_t id, uint32_t own, uint32_t high, Bytes& to)
{
    Bytes o; put16(o, id); put16(o, 2); const auto place = [&](uint32_t depth, uint32_t what) { put16(o, PLACE2 << 6 | 6); o.push_back(6); put16(o, depth); put16(o, what); o.push_back(0); };      /* no matrix: where it is */
    place(1, own); put16(o, ACTION << 6 | 2); o.push_back(7); o.push_back(0); put16(o, SHOW << 6); put16(o, REMOVE2 << 6 | 2); put16(o, 1); place(2, high); put16(o, SHOW << 6); put16(o, END); put_tag(to, SPRITE, o);
}
/* What a clip shows when it is nothing but one drawing at its own place, else 0 */
uint32_t only(const uint8_t* d, size_t n)
{
    uint32_t is = 0; size_t p = 4; Tag t; if (n < 4 || u16(d + 2) != 1) return 0;
    while (next(d, n, p, t)) { if (t.code == END) return is; if (t.code == SHOW) continue; const uint8_t* const b = d + t.body; if (t.code != PLACE2 || is || t.n < 5 || (b[0] & ~4u) != 2) return 0;
        if (b[0] & 4) { In m{ d, n, (t.body + 5) << 3 }; if (m.u(2)) return 0; const int k = (int)m.u(5); if (m.s(k) || m.s(k) || m.bad) return 0; } is = u16(b + 3); }
    return 0;
}
/* The page: the three get their new numbers and names where they are placed */
bool page(const uint8_t* d, size_t n, uint32_t (&own)[3], Bytes* o)
{
    size_t p = 4; Tag t; int found = 0, there = 0; uint32_t fifth = 0; if (o) o->assign(d, d + 4);
    while (next(d, n, p, t)) {
        const uint8_t* const b = d + t.body; const size_t head = t.code == PLACE3 ? 2 : 1; int k = -1; const uint32_t depth = (t.code == PLACE2 || t.code == PLACE3) && t.n >= head + 2 ? u16(b + head) : 0;
        if (depth == UNDER) return false;
        if (depth && t.n >= head + 4 && b[0] & 2) {
            for (const char* name : { "paintScheme_num", "custom5" }) { const size_t l = strlen(name) + 1; if (t.n > l && !memcmp(b + t.n - l, name, l)) { there++; if (name[0] == 'c') fifth = depth; } }
            for (int i = 0; i < 3; i++) if (depth == k_part[i].depth) k = i; }
        if (o && depth && depth == fifth) { const size_t at = o->size() + (t.body - t.at) + head; o->insert(o->end(), d + t.at, d + t.body + t.n); (*o)[at] = (uint8_t)UNDER; (*o)[at + 1] = 0; continue; }
        if (k < 0) { if (o) o->insert(o->end(), d + t.at, d + t.body + t.n); if (t.code == END) break; continue; }
        if (b[0] & 0xE1 || (head == 2 && b[1])) return false;      /* it has a name, or something we do not know */
        if (!o) { if (found++ >= 3 || own[k]) return false; own[k] = u16(b + head + 2); continue; }
        Bytes c(b, b + t.n); c[0] |= 0x20; c[head + 2] = (uint8_t)(FIRST + 3 + k); c[head + 3] = (uint8_t)((FIRST + 3 + k) >> 8); c.insert(c.end(), k_part[k].name, k_part[k].name + strlen(k_part[k].name) + 1); put_tag(*o, t.code, c);
    }
    return o || (there == 2 && found == 3);
}
}   // namespace

/* movie: the whole file, unpacked. It stays as it is when it is not the game's own, or while own designs are switched off. */
void tm_designs_movie(std::vector<uint8_t>& movie)
{
    if (!tm_designs_on() || movie.size() < 32) return;
    const uint8_t* const d = movie.data(); size_t p = 8 + (size_t)((5 + 4 * (d[8] >> 3) + 7) >> 3) + 4; Tag t, at = {}; uint32_t own[3] = {}; std::vector<Tag> all; const char* wrong = nullptr;
    while (next(d, movie.size(), p, t)) { all.push_back(t); if (t.code == SPRITE && t.n > 4) { uint32_t is[3] = {}; if (page(d + t.body, t.n, is, nullptr)) { at = t; memcpy(own, is, sizeof own); } } if (t.code == END) break; }
    Bytes made, clips, b;
    if (!at.n) wrong = "the page is not built as expected";
    for (int i = 0; i < 3 && !wrong; i++) {
        const auto find = [&](uint32_t id) { const Tag* f = nullptr; for (const Tag& x : all) if (x.at < at.at && x.n > 2 && (x.code == 2 || x.code == 22 || x.code == 32 || x.code == 83 || x.code == SPRITE) && u16(d + x.body) == id) f = &x; return f; };
        const Tag* s = find(own[i]); if (s && s->code == SPRITE) s = find(only(d + s->body, s->n));
        if (!s || !stretch(s->code, d + s->body, s->n, FIRST + i, k_part[i], made)) wrong = k_part[i].name; else clip(FIRST + 3 + i, own[i], FIRST + i, clips); }
    if (!wrong && !page(d + at.body, at.n, own, &b)) wrong = "the page";
    if (wrong) { fprintf(stderr, "[design] the menus' film: %s: the paint shop stays as high as it was, its six rows stand closer\n", wrong); return; }
    Bytes o; o.reserve(movie.size() + 100000); o.assign(d, d + at.at); o.insert(o.end(), made.begin(), made.end()); o.insert(o.end(), clips.begin(), clips.end()); put_tag(o, SPRITE, b); o.insert(o.end(), d + at.body + at.n, d + movie.size()); movie.swap(o); fprintf(stderr, "[design] the menus' film: CUSTOM PAINT SHOP has room for a sixth row\n");
}

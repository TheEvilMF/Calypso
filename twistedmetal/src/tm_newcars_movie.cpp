// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The new cars in the menus' movie (ui/gfx/ui.gfx): name, ratings and small picture of each, all drawn by us (tm_newcars_art.h).
 *
 * The pages send a clip to the frame of the car with gotoAndStop: the names (carNameArt_mc, sprite 495) index + 1, the ratings
 * (carStats1_mc, 310) index * 10 + 19, the small car in the list of players (car_icon, 904) index + 2, in the tips (carIcons, 27) index + 1.
 * The clips end with the game's 25 cars, so 925..927 get frames of their own behind them. The Dragula is car 916 and Mr. Slam car 906, the tanker and the armoured car of the game that never came: they have frames
 * inside the clips already, where a word or nothing stands; there their own go, and they are gone again in the next car's frame. tm_prompts.cpp calls this with the whole movie,
 * unpacked, before it writes its copy for the game. Everything else in it stays byte for byte as it was.
 */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "tm_newcars.h"
#include "tm_newcars_art.h"

namespace {
using Bytes = std::vector<uint8_t>;
enum { END = 0, SHOW_FRAME = 1, ACTIONS = 12, SPRITE = 39, PLACE2 = 26, REMOVE2 = 28, PLACE = 4, REMOVE = 5, PLACE3 = 70, OUR_DEPTH = 600 };
constexpr uint32_t FIRST = 62000, LAST = 65535;       /* the numbers of our drawings, 50 a car; the game ends at 1706, the port's others are 60000..61099 */

/* A clip; the frame of row r is first + r * step. cut != 0: from this frame on the clip's own changes are left out (behind the last car's ratings, sprite 310 has
 * left-overs of a longer list), and only the picture at our depth is exchanged: the captions beside it stay.
 * caption != 0: the word at this depth is switched off in the frames of cars that never came (no ratings, no words), it is switched on for ours; those frames do not stop by themselves either. */
struct Clip { uint16_t id; int first, step, cut; uint16_t depth; uint16_t TmNewCarArt::*what; uint16_t caption; int at(uint32_t row) const { return first + (int)row * step; } };
const Clip k_clip[] = { { 495, 1, 1, 0, OUR_DEPTH, &TmNewCarArt::name, 0 }, { 310, 19, 10, 260, 4, &TmNewCarArt::gauge, 7 }, { 904, 2, 1, 0, OUR_DEPTH, &TmNewCarArt::icon, 0 }, { 27, 1, 1, 0, OUR_DEPTH, &TmNewCarArt::icon, 0 } };
constexpr uint32_t ROWS = 25;                          /* the game's: their frames stand in the clips. Rows from here on get frames behind them, 16 and 6 have some inside */
constexpr uint32_t DRAWN = sizeof k_newcar_art / sizeof *k_newcar_art; static_assert(DRAWN <= TM_NEWCARS);
/* What is drawn in the frame of a row: ~0 none of ours. A car of ours without drawings (or a number we do not know) shows nothing there */
uint32_t drawing(uint32_t row) { const TmNewCar* c = tm_newcar(900u + row); return c && c->like < DRAWN ? c->like : ~0u; }

uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
void put16(Bytes& o, uint32_t v) { o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); }

struct Tag { size_t at, body, n; int code; };         /* its head begins at `at` */
bool next(const uint8_t* d, size_t end, size_t& p, Tag& t)
{
    if (end - p < 2) return false;
    t.at = p; t.code = u16(d + p) >> 6; t.n = d[p] & 63u; p += 2;
    if (t.n == 63) { if (end - p < 4) return false; t.n = u16(d + p) | (size_t)u16(d + p + 2) << 16; p += 4; }
    t.body = p; if (t.n > end - p) return false;
    p += t.n; return true;
}

/* the clip's body with our frames in it; false = not built as expected */
bool edit(const Clip& c, const uint8_t* d, size_t size, Bytes& o)
{
    if (size < 4) return false;
    const int frames = u16(d + 2), behind = c.at(ROWS), last = c.at(tm_newcar_rows_end()) - 1, total = frames > last ? frames : last;      /* the last car's picture stands as long as the others */
    put16(o, c.id); put16(o, (uint32_t)total);
    std::vector<uint16_t> shown, hid; size_t p = 4; int frame = 1; bool more = true;
    const auto clear = [&] { for (size_t i = 0; i < shown.size();) if (!c.cut || shown[i] == c.depth) { put16(o, REMOVE2 << 6 | 2); put16(o, shown[i]); shown.erase(shown.begin() + (ptrdiff_t)i); } else i++; };
    const auto ours = [&](int f) {      /* before frame f is shown */
        if (c.cut && f == c.cut) clear();
        const uint32_t row = (uint32_t)(f - c.first) / (uint32_t)c.step;
        if (f < behind || (f - c.first) % c.step || row > tm_newcar_rows_end()) return;
        clear(); const uint32_t k = row < tm_newcar_rows_end() ? drawing(row) : ~0u; if (k == ~0u) return;
        put16(o, PLACE2 << 6 | 5); o.push_back(2); put16(o, c.depth); put16(o, k_newcar_art[k].*c.what); shown.push_back(c.depth);      /* 2 = only a drawing: as it is drawn, at 0, 0 */
        put16(o, ACTIONS << 6 | 2); put16(o, 7);                             /* stop, as every car's frame of the game has it */
    };
    const auto in = [&](int f) { const uint32_t row = f >= c.first && !((f - c.first) % c.step) ? (uint32_t)(f - c.first) / (uint32_t)c.step : ~0u; return row < ROWS ? drawing(row) : ~0u; };      /* ours in the frames of the clip itself: cars 916 and 906 */
    const auto inside = [&](uint32_t k) {      /* before the frame of car 916 or 906 is shown */
        put16(o, PLACE2 << 6 | 5); o.push_back(2); put16(o, c.depth); put16(o, k_newcar_art[k].*c.what);
        if (c.caption) { put16(o, PLACE2 << 6 | 4); o.push_back(1 | 8); put16(o, c.caption); o.push_back(0); put16(o, ACTIONS << 6 | 2); put16(o, 7); }      /* 1 | 8 = the same thing with another colour: none */
    };
    while (more) {
        Tag t; if (!next(d, size, p, t)) return false;
        const uint8_t* b = d + t.body; bool fresh = false;
        switch (t.code) {
        case END: more = false; continue;
        case SHOW_FRAME:
            if (const uint32_t k = in(frame); k != ~0u) { if (std::find(shown.begin(), shown.end(), c.depth) != shown.end()) return false; inside(k); }      /* our depth is free there in all four */
            ours(frame++); break;
        case PLACE: case REMOVE: case PLACE2: case REMOVE2: case PLACE3:
        {
            if (t.n < (t.code == REMOVE2 ? 2u : 4u)) return false;
            const uint16_t depth = u16(b + (t.code == REMOVE2 ? 0 : t.code == PLACE2 ? 1 : 2)); const bool away = t.code == REMOVE || t.code == REMOVE2;
            if (c.cut && frame >= c.cut) continue;
            if (!away && frame >= behind) return false;             /* a picture where ours belong: another movie than we know */
            if (!away && in(frame) != ~0u && t.code != PLACE && (b[0] & 3) == 2) { hid.push_back(depth); continue; }      /* the word TANKER; 2 of 3 = something new, not a change of what is there */
            if (const auto h = std::find(hid.begin(), hid.end(), depth); h != hid.end()) { hid.erase(h); if (away) continue; fresh = t.code != PLACE && (b[0] & 3) == 3; }      /* the next word takes the place of the hidden one (907 behind 906): it has to come as something new */
            const auto it = std::find(shown.begin(), shown.end(), depth);
            if (it != shown.end()) shown.erase(it); else if (away && frame > behind) continue;      /* we took it away already */
            if (!away && std::find(shown.begin(), shown.end(), depth) == shown.end()) shown.push_back(depth);
            break;
        }
        default: if (c.cut && frame >= c.cut) continue;
        }
        o.insert(o.end(), d + t.at, d + t.body + t.n); if (fresh) o[o.size() - t.n] &= (uint8_t)~1u;
        if (t.code == SHOW_FRAME && in(frame - 1) != ~0u) { put16(o, REMOVE2 << 6 | 2); put16(o, c.depth); }      /* and with the next frame he is gone */
    }
    if (frame != frames + 1) return false;
    for (; frame <= total; frame++) { ours(frame); put16(o, SHOW_FRAME << 6); }
    put16(o, END); return true;
}
}   // namespace

/* movie: the whole file, unpacked. It stays as it is when no new car is there or when it is not the game's own. */
void tm_newcars_movie(Bytes& movie)
{
    bool any = false; for (uint32_t k = 0; k < tm_newcars_n; k++) any |= tm_newcar_may(tm_newcar_type(k));
    if (!any || movie.size() < 32) return;
    const uint8_t* d = movie.data(); size_t p = 8 + (size_t)((5 + 4 * (d[8] >> 3) + 7) >> 3) + 4;
    Bytes o; o.reserve(movie.size() + 200000); o.assign(d, d + p);
    const char* wrong = nullptr; unsigned done = 0; bool drawn = false, more = true;
    while (more && !wrong) {
        Tag t; if (!next(d, movie.size(), p, t)) { wrong = "cut short"; break; }
        const uint16_t id = t.n >= 2 ? u16(d + t.body) : 0; const Clip* c = nullptr; more = t.code != END;
        if (t.n >= 2 && id >= FIRST && id <= LAST && (t.code == 2 || t.code == 22 || t.code == 32 || t.code == 83 || t.code == SPRITE)) wrong = "our numbers are taken";
        if (t.code == SPRITE) for (const Clip& x : k_clip) if (x.id == id) c = &x;
        if (!c) { o.insert(o.end(), d + t.at, d + t.body + t.n); continue; }
        if (!drawn) for (uint32_t i = 0; i < DRAWN; i++) if ([&] { for (uint32_t k = 0; k < tm_newcars_n; k++) if (tm_newcar(tm_newcar_type(k))->like == i) return true; return false; }()) o.insert(o.end(), k_newcar_art[i].tags, k_newcar_art[i].tags + k_newcar_art[i].n);      /* a drawing has to come before the clip that shows it */
        drawn = true;
        Bytes b; if (!edit(*c, d + t.body, t.n, b)) { wrong = "a clip is not built as expected"; break; }
        put16(o, SPRITE << 6 | 63); put16(o, (uint32_t)b.size()); put16(o, (uint32_t)(b.size() >> 16)); o.insert(o.end(), b.begin(), b.end()); done++;
    }
    if (!wrong && done != sizeof k_clip / sizeof k_clip[0]) wrong = "a clip is missing";
    if (wrong) fprintf(stderr, "[newcars] the menus' movie: %s, so it does not show their names and pictures\n", wrong);
    else movie.swap(o);
    fflush(stderr);
}

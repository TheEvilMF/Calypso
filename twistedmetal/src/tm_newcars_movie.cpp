/*
 * The new cars in the menus' movie (ui/gfx/ui.gfx): name, ratings and small picture of each, all drawn by us (tm_newcars_art.h).
 *
 * The pages send a clip to the frame of the car with gotoAndStop: the names (carNameArt_mc, sprite 495) index + 1, the ratings
 * (carStats1_mc, 310) index * 10 + 19, the small car in the list of players (car_icon, 904) index + 2, in the tips (carIcons, 27) index + 1.
 * The clips end with the game's 25 cars, so 925..927 get frames of their own behind them. The Dragula is car 916, the tanker of the game that never came: he has frames
 * inside the clips already, where the word TANKER or nothing stands; there his own go, and they are gone again in the next car's frame. tm_prompts.cpp calls this with the whole movie,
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
constexpr uint32_t FIRST = 62000, LAST = 62199;       /* the numbers of our drawings; the game ends at 1706, the port's others are 60000..61099 */

/* A clip and where the frames of 925..927 go. cut != 0: from this frame on the clip's own changes are left out (behind the last car's ratings, sprite 310 has
 * left-overs of a longer list), and only the picture at our depth is exchanged: the captions beside it stay.
 * in = the frame of car 916. caption != 0: the word at this depth is switched off there (no ratings, no words), it is switched on for him; that frame does not stop by itself either. */
struct Clip { uint16_t id; int first, step, cut; uint16_t depth; uint16_t TmNewCarArt::*what; int in; uint16_t caption; };
const Clip k_clip[] = {
    { 495, 26, 1, 0, OUR_DEPTH, &TmNewCarArt::name, 17, 0 }, { 310, 269, 10, 260, 4, &TmNewCarArt::gauge, 179, 7 },
    { 904, 27, 1, 0, OUR_DEPTH, &TmNewCarArt::icon, 18, 0 }, { 27, 26, 1, 0, OUR_DEPTH, &TmNewCarArt::icon, 17, 0 } };
constexpr int BEHIND = 3;                              /* cars whose frames stand behind the clips: k = 0..2 */
constexpr uint32_t INSIDE = 3;                         /* k of the one whose frames stand in them */
static_assert(TM_NEWCARS == 4 && tm_newcar_type(BEHIND - 1) == 927 && tm_newcar_type(INSIDE) == 916);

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
    const int frames = u16(d + 2), last = c.first + 2 * c.step + c.step - 1, total = frames > last ? frames : last;      /* the last car's picture stands as long as the others */
    put16(o, c.id); put16(o, (uint32_t)total);
    std::vector<uint16_t> shown, hid; size_t p = 4; int frame = 1; bool more = true;
    const auto clear = [&] { for (size_t i = 0; i < shown.size();) if (!c.cut || shown[i] == c.depth) { put16(o, REMOVE2 << 6 | 2); put16(o, shown[i]); shown.erase(shown.begin() + (ptrdiff_t)i); } else i++; };
    const auto ours = [&](int f) {      /* before frame f is shown */
        if (c.cut && f == c.cut) clear();
        const int k = (f - c.first) / c.step;
        if (f < c.first || (f - c.first) % c.step || k > BEHIND) return;
        clear(); if (k == BEHIND) return;
        put16(o, PLACE2 << 6 | 5); o.push_back(2); put16(o, c.depth); put16(o, k_newcar_art[k].*c.what); shown.push_back(c.depth);      /* 2 = only a drawing: as it is drawn, at 0, 0 */
        put16(o, ACTIONS << 6 | 2); put16(o, 7);                             /* stop, as every car's frame of the game has it */
    };
    const auto inside = [&] {           /* before the frame of car 916 is shown */
        put16(o, PLACE2 << 6 | 5); o.push_back(2); put16(o, c.depth); put16(o, k_newcar_art[INSIDE].*c.what);
        if (c.caption) { put16(o, PLACE2 << 6 | 4); o.push_back(1 | 8); put16(o, c.caption); o.push_back(0); put16(o, ACTIONS << 6 | 2); put16(o, 7); }      /* 1 | 8 = the same thing with another colour: none */
    };
    while (more) {
        Tag t; if (!next(d, size, p, t)) return false;
        const uint8_t* b = d + t.body;
        switch (t.code) {
        case END: more = false; continue;
        case SHOW_FRAME:
            if (frame == c.in) { if (std::find(shown.begin(), shown.end(), c.depth) != shown.end()) return false; inside(); }      /* our depth is free there in all four */
            ours(frame++); break;
        case PLACE: case REMOVE: case PLACE2: case REMOVE2: case PLACE3:
        {
            if (t.n < (t.code == REMOVE2 ? 2u : 4u)) return false;
            const uint16_t depth = u16(b + (t.code == REMOVE2 ? 0 : t.code == PLACE2 ? 1 : 2)); const bool away = t.code == REMOVE || t.code == REMOVE2;
            if (c.cut && frame >= c.cut) continue;
            if (!away && frame >= c.first) return false;             /* a picture where ours belong: another movie than we know */
            if (!away && frame == c.in && t.code != PLACE && (b[0] & 3) == 2) { hid.push_back(depth); continue; }      /* the word TANKER; 2 of 3 = something new, not a change of what is there */
            if (const auto h = std::find(hid.begin(), hid.end(), depth); h != hid.end()) { hid.erase(h); if (away) continue; }
            const auto it = std::find(shown.begin(), shown.end(), depth);
            if (it != shown.end()) shown.erase(it); else if (away && frame > c.first) continue;      /* we took it away already */
            if (!away) shown.push_back(depth);
            break;
        }
        default: if (c.cut && frame >= c.cut) continue;
        }
        o.insert(o.end(), d + t.at, d + t.body + t.n);
        if (t.code == SHOW_FRAME && frame == c.in + 1) { put16(o, REMOVE2 << 6 | 2); put16(o, c.depth); }      /* and with the next frame he is gone */
    }
    if (frame != frames + 1) return false;
    for (; frame <= total; frame++) { ours(frame); put16(o, SHOW_FRAME << 6); }
    put16(o, END); return true;
}
}   // namespace

/* movie: the whole file, unpacked. It stays as it is when no new car is there or when it is not the game's own. */
void tm_newcars_movie(Bytes& movie)
{
    bool any = false; for (uint32_t k = 0; k < TM_NEWCARS; k++) any |= tm_newcar_there(tm_newcar_type(k));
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
        if (!drawn) for (const TmNewCarArt& a : k_newcar_art) o.insert(o.end(), a.tags, a.tags + a.n);      /* a drawing has to come before the clip that shows it */
        drawn = true;
        Bytes b; if (!edit(*c, d + t.body, t.n, b)) { wrong = "a clip is not built as expected"; break; }
        put16(o, SPRITE << 6 | 63); put16(o, (uint32_t)b.size()); put16(o, (uint32_t)(b.size() >> 16)); o.insert(o.end(), b.begin(), b.end()); done++;
    }
    if (!wrong && done != sizeof k_clip / sizeof k_clip[0]) wrong = "a clip is missing";
    if (wrong) fprintf(stderr, "[newcars] the menus' movie: %s, so it does not show their names and pictures\n", wrong);
    else movie.swap(o);
    fflush(stderr);
}

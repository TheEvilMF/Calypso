// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The added cars' models in the menus, read when somebody looks at the car. BCUS98106 1.06.
 *
 * The menus' 3D world has 25 rows for cars, seven of them without a car of the game (3 6 7 11 16 22 23), and picture memory for about seven more. So the seven rows are places on a shelf: the car a player looks at gets one at once, the one that
 * nobody has looked at for the longest time gives his up, and the cars beside the one on the page are read beforehand. It works the same for one car and for a hundred.
 * A place holds a chunk of its own, as every vehicle of a match does: archive -> 3B4718 (addresses, pictures) -> 3B4990 (skeleton, its tasks) -> 3CE570 (is drawn). What 4CD9B0 does for the game's cars when the world is made (matrix, turning
 * wheels) is done here for one. It goes the way a vehicle goes (1DBE1C): 3CE5A0, 3B4EB8, both stacks empty, 3B4F98.
 * Never is another car seen under a name: a row is empty (no model, no driver) from the moment it changes hands until the right model stands there in its paint; the page says LOADING CUSTOM PAINT meanwhile. A car without a model stays empty.
 */
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include "tm_newcars_show.h"
#include "tm_newcars_fans.h"
#include "tm_newcars_hatch.h"
#include "rsx_live_draw.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void tm_paint_beside(uint32_t descriptor); bool tm_paint_beside_busy(void);      /* hle_extra.cpp: a paint job nobody waits for */

namespace {
constexpr uint32_t GLOBAL = 0x017DFC90u /* memory that lives as long as the program */, UI_WORLD = 0x014E64D4u, NOW = 0x00F485E4u /* the world that runs */, VIDEO = UI_WORLD + 0x12Cu, WORLD_LIST = UI_WORLD + 0x14Cu, UI = 0x00F52408u;
constexpr uint32_t W_FILES = 0x100u /* {records, count, sum} */, W_IN = 0x3FCu /* 1: all is read */, W_SIZE = 0x480u, FILE_SIZE = 0x2Cu, F_EXT = 0x14u, F_DATA = 0x1Cu;
constexpr uint32_t OBJECT = 0x017B9AECu, KIND = 0x017B9B60u, OF_PART = 0x017B9B50u /* the four models of a split screen */, PLACE = 0x017B63D4u, CLIPS = 0x017B9C38u, LAMPS = 0x017BB15Cu, LOOKS_AT = 0x00F525E4u, CHUNK_NOW = 0x00F51B10u, CHUNKS = 0x01729308u;
constexpr uint8_t ROWS[] = { 3, 6, 7, 11, 16, 22, 23 }; constexpr uint32_t PLACES = sizeof ROWS;
constexpr uint32_t STACK = 0x20u, CHUNK = 0x300u, ONE = W_SIZE + CHUNK + 2u * STACK, SPARE_MAIN = 0x20000u, SPARE_VIDEO = 0x1000u, LEAST = 5u /* four players, and one place to read the next car into */,
    TITLES = 0x1600000u;      /* video memory for the title behind us: 22745088 bytes are asked for there in every menus' world (measured). With 128 KB kept, seven places of 7.3 MB made the last piece go 200 KB over the end, into the pictures all worlds share */
constexpr int DRAWN_LAST = 4; /* pictures a model that was drawn stays in memory: the renderer may still be at the one before */

enum State : uint8_t { FREE, LOADING, BUILT, CLOSING };
struct Place { uint32_t ngp = 0, row, record, chunk, main, video; uint32_t want = ~0u /* whose row it is */, has = ~0u /* whose files are in it */; State state = FREE; bool shown = false; uint8_t ahead = 0 /* his large pictures: 1 they are being read, 2 he has been seen, they are with the card */; int wait = 0; uint64_t seen = 0; std::chrono::steady_clock::time_point since; TmFans fans; } s_p[PLACES];
uint32_t s_n /* places there is room for */, s_piece, s_main, s_video, s_opd, s_job /* 80 bytes for a paint job */; uint64_t s_time = 1; bool s_on; bool s_bad[TM_NEWCARS_MOST]; uint8_t s_pad[TM_NEWCARS_MOST]; uint32_t s_asked[5];
unsigned s_loads; double s_most_ms;
using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }
bool s_log = [] { const char* e = getenv("TM_NEWCAR_LOG"); return e && *e && *e != '0'; }();
#define SAY(...) do { fprintf(stderr, "[newcars] " __VA_ARGS__); fflush(stderr); } while (0)

uint32_t left_in(uint32_t stack) { return vm_read32(stack + 0x10u) - vm_read32(stack + 4u); }
const TmNewCar* car(uint32_t k) { return k < TM_NEWCARS_MOST ? tm_newcar(tm_newcar_type(k)) : nullptr; }
Place* of(uint32_t k) { for (uint32_t i = 0; i < s_n; i++) if (s_p[i].want == k) return &s_p[i]; return nullptr; }
bool has_model(uint32_t k) { const TmNewCar* c = car(k); return c && c->files && c->ui_main && !s_bad[k]; }
uint32_t looked_at(uint32_t p) { return tm_newcar_k(900u + vm_read32(LOOKS_AT + 4u * p)); }
uint32_t s_views = 1;
bool is_looked_at(uint32_t k) { for (uint32_t p = 0; p < s_views; p++) if (looked_at(p) == k) return true; return false; }
void bit(uint32_t object, bool on) { if (object) vm_write8(object + 0xFu, (uint8_t)(on ? vm_read8(object + 0xFu) | 0x80u : vm_read8(object + 0xFu) & 0x7Fu)); }

/* His large pictures (his folder hd, an Evil HD pack): a thread reads them while he is not seen yet. The textures are noted in his model, 24 bytes each as the title's library has them, with their place in the card's memory. */
void ahead(Place& p, bool on)
{
    const uint32_t who = 0x4D00u + (uint32_t)(&p - s_p); if (!on) { if (p.ahead == 1) rsx_live_draw_textures_ahead(who, nullptr, 0); p.ahead = 0; return; }
    if (p.ahead || !p.ngp) return;
    p.ahead = 1; rsx_ahead_texture t[40]; int n = 0; const uint32_t lo = vm_read32(p.video) - 0xC0000000u, hi = lo + s_video;
    for (uint32_t a = p.ngp, e = p.ngp + (car(p.has)->ui_main & ~3u) - 24u; a < e && n < 40; a += 4) {
        const uint32_t head = vm_read32(a), size = vm_read32(a + 8u), at = vm_read32(a + 20u), f = head >> 24 & 0x9Fu, w = size >> 16, h = size & 0xFFFFu;
        if (f < 0x86u || f > 0x88u || (head & 0xFFFFu) != 0x200u || at < lo || at >= hi || vm_read32(a + 12u) != 0x10000u || !w || !h || (w & (w - 1u)) || (h & (h - 1u)) || w > 4096u || h > 4096u) continue;
        t[n++] = { at, head >> 24, head >> 16 & 0xFFu, w, h }; }
    if (n) rsx_live_draw_textures_ahead(who, t, n);
    static bool said; if (s_log && !said) { said = true; SAY("menus: %d textures noted in the model of %s\n", n, car(p.has)->file); }
}
/* Nothing stands in the row, and nobody points into the model any more. */
void hide(Place& p)
{
    const uint32_t object = vm_read32(OBJECT + 4u * p.row), kind = vm_read32(KIND + 4u * p.row) ? vm_read32(KIND + 4u * p.row) : object ? vm_read32(object) : 0, ui = vm_read32(UI);
    bit(object, false); if (kind) for (uint32_t i = 0; i < 4; i++) if (const uint32_t o = vm_read32(OF_PART + 4u * i); o && vm_read32(o) == kind) vm_write32(o, 0);
    vm_write32(OBJECT + 4u * p.row, 0); vm_write32(KIND + 4u * p.row, 0); if (ui) { vm_write32(ui + 0x3CD0u + 8u * p.row, 0); vm_write32(ui + 0x3CD4u + 8u * p.row, 0); }
    for (uint32_t i = 0; i < 0x20u; i += 4) vm_write32(LAMPS + 0x20u * p.row + i, 0);
    p.shown = false;
}
/* The row changes hands. */
void give(Place& p, uint32_t k)
{
    if (p.want != ~0u && p.want != k) vm_write8(TM_ROW_READY + tm_newcar_type(p.want) - 900u, 0);
    if (p.state == BUILT) { hide(p); p.state = CLOSING; p.wait = DRAWN_LAST; }
    p.want = k; vm_write8(TM_ROW_READY + tm_newcar_type(k) - 900u, has_model(k) ? 0 : 1); tm_show_stand(k, p.row, false);
}
/* A place for him: his own, a free one, or that of the car nobody has looked at for the longest time. */
Place* place_for(uint32_t k, bool (*may_go)(uint32_t))
{
    if (Place* p = of(k)) return p;
    Place* best = nullptr; const auto worth = [](const Place& p) { return p.want == ~0u ? 0u : p.seen; };
    for (uint32_t i = 0; i < s_n; i++) if ((s_p[i].want == ~0u || may_go(s_p[i].want)) && (!best || worth(s_p[i]) < worth(*best))) best = &s_p[i];
    if (best) give(*best, k);
    return best;
}
bool nobody_looks(uint32_t k) { return !is_looked_at(k); }

/* ---- one archive at a time ---- */
bool is_loading() { for (uint32_t i = 0; i < s_n; i++) if (s_p[i].state == LOADING) return true; return false; }
void ahead(Place& p, bool on);
void empty(Frame& f, Place& p) { ahead(p, false); f.call(0x004ED8ACu, p.main); f.call(0x004ED8ACu, p.video); p.has = ~0u; p.state = FREE; }
void load(Frame& f, Place& p)
{
    const TmNewCar* c = car(p.want); uint32_t at = p.record; for (uint32_t i = 0; i < W_SIZE; i += 4) vm_write32(p.record + i, 0);
    for (const char* s : { "ui/", c->file }) while (*s) vm_write8(at++, (uint8_t)*s++);
    p.has = p.want; p.ngp = 0; p.state = LOADING; p.since = Clock::now();
    f.call(0x0036D33Cu, p.record, p.main, p.video, p.record, 0x00F11150u, 0x00F11158u);      /* the program's own two: "it is in" and "so far" of a world */
}

/* The model says 903, 911 .. as it was made (a tool of ours): the row it stands in now, in its three places and in the skeleton. The numbers have to agree: 3D0CE0 compares, 67A59C searches. */
bool renumber(uint32_t ngp, uint32_t bytes, uint32_t to)
{
    if (bytes < 0x100u || vm_read32(ngp) != 0x70733300u) return false;
    const uint32_t table = ngp + 0xCu + vm_read32(ngp + 0xCu); if (table - ngp > bytes - 0x80u || vm_read32(table) != 1u) return false;
    const uint32_t kind = table + 4u + vm_read32(table + 4u), was = vm_read16(kind + 4u), list = kind + 0x28u + vm_read32(kind + 0x28u), heads = kind + 0x2Cu + vm_read32(kind + 0x2Cu), n = vm_read16(list);
    if (kind - ngp > bytes - 0x40u || list - ngp > bytes - 0x40u || vm_read8(kind) != 4u || !n || n > 8u) return false;
    uint32_t done = 0;
    for (uint32_t i = 0; i < n; i++) if (vm_read16(list + 4u + 8u * i) == was) {
        const uint32_t head = heads + vm_read32(list + 8u + 8u * i); if (head - ngp > bytes - 0x10u || vm_read16(head + 4u) != was) return false;
        vm_write16(head + 4u, (uint16_t)to); vm_write16(list + 4u + 8u * i, (uint16_t)to); done++; }
    for (uint32_t a = ngp + 0x20u; a < kind; a += 4) if (vm_read8(a) == 3u && vm_read8(a + 1u) == 1u && vm_read16(a + 4u) == was && !vm_read16(a + 6u)) vm_write16(a + 4u, (uint16_t)to), done++;      /* the node of the skeleton, right before its class */
    vm_write16(kind + 4u, (uint16_t)to); return done >= 2u;
}
/* 3B500C notes the chunk by its addresses, but only before the first or behind the last one, and there in the wrong order; 3B559C searches by halves. Ours lie between others as they come and go. */
void note(uint32_t chunk, uint32_t stack)
{
    struct Entry { uint32_t chunk, lo, hi; } e[64]; uint32_t n = vm_read8(CHUNKS + 0x310u); bool there = false; if (n >= 63u) return;
    for (uint32_t i = 0; i < n; i++) { const uint32_t a = CHUNKS + 0x10u + 12u * i; e[i] = { vm_read32(a), vm_read32(a + 4u), vm_read32(a + 8u) }; there |= e[i].chunk == chunk; }
    if (!there) e[n++] = { chunk, vm_read32(stack), vm_read32(stack + 0xCu) - 1u };
    for (uint32_t i = 1; i < n; i++) for (uint32_t j = i; j && e[j].lo < e[j - 1u].lo; j--) std::swap(e[j], e[j - 1u]);
    for (uint32_t i = 0; i < n; i++) { const uint32_t a = CHUNKS + 0x10u + 12u * i; vm_write32(a, e[i].chunk); vm_write32(a + 4u, e[i].lo); vm_write32(a + 8u, e[i].hi); }
    vm_write8(CHUNKS + 0x310u, (uint8_t)n);
}

/* How fast the wheels turn. The numbers in the title's code are 3.4 to 5 turns a second (the clip is once round in one), too fast for coarse lugs, teeth and spokes: at 5 White Widow's 19 lugs go 1.6 of their gaps from one picture to the next at 60
 * pictures a second and .8 at 120, so they seem to run backwards, and the Dragula's 24 pairs of spokes go exactly 2 and 1 and seem to stand. So nothing one sees round a wheel goes more than .4 of a gap from one picture to the next, at the rate the
 * screen really shows, and never faster than the title's. Forward is plus, as in the match: the title's own menus have a minus there, too fast to be seen, and slowed down the wheels rolled backwards over a road that goes by forwards (12-30). Both axles roll over the same road. tests/turning works it out for 30 to 240 pictures a second. */
struct Wheels { float front, rear /* how many lugs, teeth or spokes round them */, other /* turns of a rear wheel for one of a front wheel */, most /* turns a second of the front ones */; };
constexpr Wheels WHEELS[] = { { 5, 5, 1, 4 } /* Crazy 8: spokes */, { 30, 30, 1, 5 } /* Yellow Jacket: bright slots */, { 12, 12, .84f, 5 } /* Twister: spokes */, { 24, 24, .71f, 5 } /* Dragula: pairs of spokes */, { 28, 28, 1, 5 } /* Mr. Slam: lugs */, { 24, 24, 1, 2.4f / MINION_BIG } /* Minion: lugs; big wheels turn slower */,
    { 26, 26, 1, 5 } /* Dark Tooth: lug ends, the middle wheels go with the front ones */, { 44, 44, 1, 5 } /* Pizza Boy: blocks at the edge of the tires; the cutters with their 25 teeth go with the front wheels */, { 44, 44, .97f, 5 } /* Spectre: blocks at the edge of the tires */, { 42, 42, 1, 5 } /* Thumper: wire spokes */, { 8, 19, .4f, 5 } /* White Widow: bolts, lugs */ };
float turns(uint32_t like, uint32_t wheel, float rate)      /* wheel: front left, rear left, front right, rear right */
{
    const Wheels w = like < sizeof WHEELS / sizeof *WHEELS ? WHEELS[like] : Wheels{ 15, 15, 1, 5 }; const float front = std::min({ w.most, .4f * rate / w.front, .4f * rate / (w.rear * w.other) }); return wheel & 1u ? front * w.other : front;
}
float s_rate;      /* pictures a second that are seen; 0: not known yet */
bool rate_changed()      /* each picture: what the screen and the cap allow, or what this PC reaches */
{
    static Clock::time_point was, asked; static double one; const auto now = Clock::now(); const double d = std::min(std::chrono::duration<double>(now - was).count(), 2 * one); was = now; one += (d - one) * d * .5;      /* over two seconds; a hitch while a model is read counts as two pictures */
    if (s_rate > 0 && now - asked < std::chrono::milliseconds(500)) return false;
    asked = now; const double may = std::clamp(rsx_live_draw_target_fps(), 24., 400.); if (one <= 0) one = 1 / may;
    const float to = (float)std::max(24., std::min(may, 1.02 / one)); if (s_rate > 0 && to > .92f * s_rate && to < 1.08f * s_rate) return false; s_rate = to; return true;
}
void turn_at(Frame& f, const Place& p) { for (uint32_t i = 0; i < 4; i++) if (const uint32_t w = CLIPS + 0xD0u * p.row + 0x14u * i; vm_read32(w + 4u)) { f.c->fpr[1] = turns(car(p.has)->like, i, s_rate); f.call(0x00678A98u, w); } }
/* White Widow's fans: as she drives, only they; the cars of the menus always drive. By the time that really goes by. */
void fans_turn()
{
    static Clock::time_point was; const auto now = Clock::now(); const float d = std::min(std::chrono::duration<float>(now - was).count(), .1f); was = now;
    for (uint32_t i = 0; i < s_n; i++) if (Place& p = s_p[i]; p.state == BUILT && p.fans.n && p.fans.there()) p.fans.rate = std::min(3.2f, .8f * TmFans::most(s_rate)), p.fans.go(d);
}
/* The title's own cars: every wheel has that minus, so all of them rolled BACKWARDS over the road of the vehicle pages (ticket 1586947769992482868: he had seen it right). Forward for them, too, and the same rule for the speed, at 15 things round a
 * wheel: slower where the title's is too fast for the screen, never faster. A new world sets the title's speed again: seen by the number that is not ours. */
void turn_the_titles(Frame& f)
{
    static float own[25][4], ours[25][4]; const float one = tm_float(0x00F52EF8u) * tm_float(0x00F52F00u), most = .4f * s_rate / 15 * one; if (!(one > 0) || !(s_rate > 0)) return;
    for (uint32_t row = 0; row < 25u; row++) {
        bool lent = false; for (uint32_t i = 0; i < s_n; i++) lent |= s_p[i].row == row; if (lent) continue;
        for (uint32_t i = 0; i < 4; i++) {
            const uint32_t w = CLIPS + 0xD0u * row + 0x14u * i; const float is = tm_float(w + 0xCu); if (!vm_read32(w + 4u) || !(std::fabs(is) < 1e6f)) continue;
            if (is != ours[row][i]) own[row][i] = is; const float want = std::min(std::fabs(own[row][i]), most); if (std::fabs(want - is) <= 1e-6f * std::fabs(is)) { ours[row][i] = is; continue; }
            f.c->fpr[1] = want / one; f.call(0x00678A98u, w); ours[row][i] = tm_float(w + 0xCu); } }
}
/* As 4CD9B0 does it for each car when the world is made: how he stands, and the clips of his four wheels, springs and steering. */
void wheels(Frame& f, const Place& p, const TmNewCar& c, uint32_t object)
{
    static constexpr float M[12] = { 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0 }; for (uint32_t i = 0; i < 12; i++) tm_float(object + 0x10u + 4u * i, M[i]);
    for (uint32_t i = 0; i < 3; i++) vm_write32(object + 0x40u + 4u * i, vm_read32(PLACE + 0x14u * p.row + 4u * i));
    const uint32_t kind = vm_read32(object), s = f.call(0x0067A59Cu, kind, vm_read16(kind + 4u), 0); if (!s) { SAY("%s: no skeleton in his model for the menus\n", c.file); return; }
    const auto clip = [&](uint32_t what) { const uint32_t i = f.call(0x0067CB30u, s, what); return f.call(0x0067CC68u, s, (int32_t)i < 0 ? 0xFFFFu : i & 0xFFFFu); };
    const uint32_t b = CLIPS + 0xD0u * p.row;
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t w = b + 0x14u * i, spring = b + 0x50u + 0x10u * i, steer = b + 0x90u + 0x10u * i; uint32_t is = clip(i);
        f.call(0x00678738u, w, is); f.call(0x00678928u, w, 0); vm_write8(w + 2u, 1); if (vm_read32(w + 4u)) { f.call(0x00676ED4u, s, w, 0); f.c->fpr[1] = turns(c.like, i, s_rate); f.call(0x00678A98u, w); }
        is = clip(8u + i); f.call(0x006790B4u, spring, is); if (vm_read32(spring + 4u)) { f.call(0x00676ED4u, s, spring, 0); tm_float(spring + 8u, .5f); }
        is = clip(4u + i); f.call(0x006790B4u, steer, is); if (vm_read32(steer + 4u)) { f.call(0x00676ED4u, s, steer, 0); const float at = tm_float(0x00F523B8u); tm_float(steer + 8u, at < 0 ? 0 : at > 1 ? 1 : at); } }
    for (uint32_t i = 0; i < 4; i++) if (const uint32_t a = LAMPS + 0x20u * p.row + 8u * i; vm_read32(a)) vm_write8(vm_read32(a + 4u), 1);
}

void close(Frame& f, Place& p)
{
    f.call(0x003CE5A0u, vm_read32(WORLD_LIST), p.chunk); f.call(0x003B4EB8u, p.chunk); empty(f, p); f.call(0x003B4F98u, p.chunk);
}
bool build(Frame& f, Place& p)
{
    const TmNewCar& c = *car(p.has); const uint32_t files = vm_read32(p.record + W_FILES), n = vm_read32(p.record + W_FILES + 4u), list = vm_read32(WORLD_LIST), ui = vm_read32(UI); uint32_t ngp = 0, bytes = 0;
    for (uint32_t i = 0; i < n; i++) if (const uint32_t r = files + FILE_SIZE * i; vm_read32(r + F_EXT) == 0x6E677000u) { ngp = vm_read32(r + F_DATA); bytes = c.ui_main; }
    if (!ngp || !list || !ui || !renumber(ngp, bytes, 900u + p.row)) return false;
    const uint32_t was = vm_read32(CHUNK_NOW), before = vm_read32(CHUNK_NOW - 4u), type = vm_read32(ui + 0x3D98u), row = vm_read32(0x017BB47Cu);
    f.call(0x003B3D18u, p.chunk);
    f.c->gpr[9] = 0; f.call(0x003B4718u, p.chunk, p.main, p.video, p.record + W_FILES, p.record, 0); note(p.chunk, p.main);
    f.call(0x003B4990u, p.chunk, 1); f.call(0x003CE570u, list, p.chunk, 0);
    /* The menus' script gets to know each node of a car (3D4F70). Its object comes out of the chunk that is the present one. */
    vm_write32(CHUNK_NOW, p.chunk); const uint32_t walk = f.local(0x100u); for (uint32_t i = 0; i < 0x80u; i += 4) vm_write32(walk + i, 0);
    f.call(0x003B7DB0u, walk, s_opd, ui); f.call(0x003B7BE4u, walk, ngp);
    vm_write32(CHUNK_NOW, was); vm_write32(CHUNK_NOW - 4u, before); vm_write32(ui + 0x3D98u, type); vm_write32(0x017BB47Cu, row);
    const uint32_t object = vm_read32(OBJECT + 4u * p.row); if (!object || !vm_read32(object)) { hide(p); close(f, p); return false; }
    p.ngp = ngp; p.fans = TmFans{}; p.fans.find(ngp, ngp + bytes); wheels(f, p, c, object); if (const uint32_t flap = vm_read32(ui + 0x3CD4u + 8u * p.row)) vm_write8(flap, 0);      /* what 3D9918 says whenever somebody comes to a car */
    vm_write32(KIND + 4u * p.row, 0);      /* the parts of a split screen take him from there: not before he is to be seen */
    return true;
}
/* A part of a split screen has the picture of the row's car, but its own colour of the wheels and its own golden skin: they would stay as built. */
void as_the_row(uint32_t part, uint32_t object) { for (uint32_t i = 0x6Cu; i < 0x6Fu; i++) vm_write8(part + i, vm_read8(object + i)); vm_write8(part + 0xFu, (uint8_t)((vm_read8(part + 0xFu) & 0xEFu) | (vm_read8(object + 0xFu) & 0x10u))); }
/* He is painted, or it takes too long. */
void show(ppu_context* ctx, Place& p)
{
    const uint32_t object = vm_read32(OBJECT + 4u * p.row), row = tm_newcar_type(p.want) - 900u; vm_write32(KIND + 4u * p.row, vm_read32(object)); p.shown = true; tm_show_stand(p.want, p.row, true);
    bit(object, s_asked[4] == row);
    for (uint32_t i = 0; i < 4; i++) if (const uint32_t o = vm_read32(OF_PART + 4u * i); o && s_asked[i] == row) { vm_write32(o, vm_read32(object)); vm_write8(o + 0xFu, (uint8_t)((vm_read8(o + 0xFu) & 0xDFu) | (vm_read16(vm_read32(object) + 0x20u) & 2u ? 0x20u : 0))); as_the_row(o, object); }
}

/* The menus' world goes (the end of its script): its picture memory belongs to the match in a moment, so nothing may be on its way into it. The chunks go with the world: it closes everything that is linked to it (3CE674). */
tm_ppu_fn s_end, s_mix;
/* The mixer's step, once a picture (CA928). Whom nobody sees yet, a worker paints while the pictures go on; his buffers are touched again when that is done. A car that is to be seen is painted as ever, within one picture. */
void mix(ppu_context* ctx)
{
    if (tm_paint_beside_busy()) { ctx->gpr[3] = 1; return; }      /* 1: come again */
    const uint32_t m = (uint32_t)ctx->gpr[3]; const Place* p = s_on && vm_read32(NOW) == UI_WORLD ? of(tm_newcar_k(vm_read32(m + 0x12Cu + 0x28u * vm_read32(m + 0x520u)))) : nullptr;
    if (p && p->state == BUILT && !p->shown) tm_paint_beside(s_job);
    s_mix(ctx); drain(ctx); tm_paint_beside(0);
}
void world_ends(ppu_context* ctx)
{
    for (const auto t = Clock::now(); tm_paint_beside_busy() && ms_since(t) < 60000;) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (s_on) {
        const auto t = Clock::now(); for (uint32_t i = 0; i < s_n; i++) if (s_p[i].state == LOADING) while (!vm_read8(s_p[i].record + W_IN) && ms_since(t) < 60000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        s_on = false; for (uint32_t i = 0; i < s_n; i++) { ahead(s_p[i], false); s_p[i].want = s_p[i].has = ~0u; s_p[i].state = FREE; s_p[i].shown = false; }
        if (s_log) SAY("menus: %u models read, longest work on one in a picture %.1f ms, waited %.1f ms at the end\n", s_loads, s_most_ms, ms_since(t)); }
    s_end(ctx); drain(ctx);
}
}   // namespace

uint32_t tm_show_car(uint32_t row) { for (uint32_t i = 0; i < s_n; i++) if (s_p[i].row == row) return s_p[i].want; return ~0u; }
uint32_t tm_newcar_show(uint32_t k) { if (s_on) for (uint32_t i = 0; i < s_n; i++) if (s_p[i].want == k && s_p[i].state == BUILT) return s_p[i].row; return ~0u; }
bool tm_show_waits(uint32_t k) { return s_on && has_model(k); }
void tm_show_asked(uint32_t which, uint32_t row)
{
    s_asked[which] = row; if (which < 4u) { s_asked[4] = ~0u; return; }      /* a split screen shows its parts only */
    if (const Place* p = of(tm_newcar_k(900u + row)); p && p->state == BUILT && !p->shown) bit(vm_read32(OBJECT + 4u * p->row), false);      /* not before he is painted */
}
void tm_show_pad(uint32_t k, uint32_t pad) { s_pad[k] = (uint8_t)(pad & 3u); }
uint32_t tm_show_row(uint32_t k)
{
    if (!s_on) return ROWS[PLACES - 2];      /* no memory for models: an empty row */
    Place* p = place_for(k, nobody_looks); if (!p) return ROWS[PLACES - 2];
    p->seen = ++s_time; return p->row;
}
void tm_show_places(void) { for (uint32_t i = 0; i < s_n; i++) if (s_p[i].want != ~0u) tm_show_stand(s_p[i].want, s_p[i].row, s_p[i].shown); }

bool tm_show_begin(ppu_context* ctx)
{
    Frame f(ctx); s_on = false;
    for (const uint8_t row : ROWS) { vm_write32(OBJECT + 4u * row, 0); vm_write32(KIND + 4u * row, 0); for (uint32_t i = 0; i < 0x20u; i += 4) vm_write32(LAMPS + 0x20u * row + i, 0); }      /* what stands there is from a world that is gone */
    for (uint32_t k = 0; k < tm_newcars_n; k++) f.call(0x00084A38u, tm_newcar_type(k), 0);      /* the node that takes his paint: none until his new model is there */
    for (uint32_t& a : s_asked) a = ~0u;
    if (!s_piece) {
        uint32_t cars = 0, main = 0, video = 0; for (uint32_t k = 0; k < tm_newcars_n; k++) if (const TmNewCar* c = car(k); c && c->ui_main) cars++, main = std::max(main, c->ui_main), video = std::max(video, c->ui_video);
        if (!cars) return false;
        s_main = (main + SPARE_MAIN + 0x7Fu) & ~0x7Fu; s_video = (video + SPARE_VIDEO + 0xFFFu) & ~0xFFFu; const uint32_t head = (PLACES * ONE + 0x180u + 0x7Fu) & ~0x7Fu, room = left_in(GLOBAL);
        s_n = room > head + 0x100000u ? std::min(PLACES, (room - head - 0x100000u) / s_main) : 0; s_n = std::min(s_n, (left_in(VIDEO) - TITLES) / s_video); if (s_n < LEAST) { SAY("no room for the models in the menus: %u places\n", s_n); s_n = 0; return false; }
        s_piece = f.call(0x004ED728u, GLOBAL, head + s_n * s_main, 0x80u, vm_read32(GLOBAL + 0x1Cu), 0); for (uint32_t i = 0; i < head; i += 4) vm_write32(s_piece + i, 0);
        s_opd = s_piece + PLACES * ONE; s_job = (s_opd + 0x87u) & ~0x7Fu; vm_write32(s_opd, 0x003D4F70u); vm_write32(s_opd + 4u, vm_read32(0x00F14AA0u + 4u));
        for (uint32_t i = 0; i < s_n; i++) { Place& p = s_p[i]; const uint32_t at = s_piece + i * ONE; p.row = ROWS[PLACES - 1u - i]; p.record = at; p.chunk = at + W_SIZE; p.main = p.chunk + CHUNK; p.video = p.main + STACK; }
        s_mix = ppu_lookup_function(0x0099B058u); if (s_mix) ppu_register_function(0x0099B058u, mix); s_end = ppu_lookup_function(0x004CE680u); if (s_end) ppu_register_function(0x004CE680u, world_ends); else { SAY("the end of the menus' world is not where it should be\n"); s_n = 0; }
        SAY("menus: %u places for the models of %u cars, %u + %u bytes each\n", s_n, cars, s_main, s_video); }
    if (!s_n || left_in(VIDEO) < s_n * s_video + TITLES) { if (s_n) SAY("no room for the pictures of the models in the menus\n"); return false; }
    const uint32_t head = (PLACES * ONE + 0x180u + 0x7Fu) & ~0x7Fu, pictures = f.call(0x004ED728u, VIDEO, s_n * s_video, 0x1000u, vm_read32(VIDEO + 0x1Cu), 0), name = vm_read32(GLOBAL + 0x1Cu);
    for (uint32_t i = 0; i < s_n; i++) { Place& p = s_p[i]; p.want = p.has = ~0u; p.state = FREE; p.shown = false; p.seen = 0;
        f.call(0x004ED9FCu, p.main, s_piece + head + i * s_main, s_main, name); f.call(0x004ED9FCu, p.video, pictures + i * s_video, s_video, name); f.call(0x003B3D18u, p.chunk); }
    memset(s_bad, 0, sizeof s_bad); s_loads = 0; s_most_ms = 0; s_views = 1; s_on = true;
    const uint32_t k = looked_at(0); if (k >= tm_newcars_n || !has_model(k)) return false;
    tm_show_row(k); load(f, *of(k)); return true;
}
bool tm_show_begun(void) { for (uint32_t i = 0; i < s_n; i++) if (s_p[i].state == LOADING && !vm_read8(s_p[i].record + W_IN) && ms_since(s_p[i].since) < 10000) return false; return true; }

void tm_show_frame(ppu_context* ctx)
{
    if (!s_on || vm_read32(NOW) != UI_WORLD) return;
    Frame f(ctx, 0x500u); const auto t = Clock::now();
    s_views = f.call(0x006C0754u); s_views = s_views < 1u ? 1u : s_views > 4u ? 4u : s_views;
    if (rate_changed()) for (uint32_t i = 0; i < s_n; i++) if (s_p[i].state == BUILT) turn_at(f, s_p[i]);
    turn_the_titles(f); fans_turn();
    for (uint32_t p = 0; p < s_views; p++) if (const uint32_t k = looked_at(p); k < tm_newcars_n) { tm_show_row(k); s_pad[k] = (uint8_t)p; }
    for (uint32_t i = 0; i < s_n; i++) {
        Place& p = s_p[i];
        if (p.state == CLOSING && --p.wait <= 0 && tm_newcars_menu_forget(p.has)) close(f, p);
        else if (p.state == LOADING) {
            if (vm_read8(p.record + W_IN)) {
                if (p.want != p.has) { empty(f, p); continue; }      /* somebody else has the row by now */
                const auto a = Clock::now(); if (!build(f, p)) { SAY("%s: his model for the menus is not right: his place stays empty\n", car(p.want)->file); s_bad[p.want] = true; if (p.state == LOADING) empty(f, p); vm_write8(TM_ROW_READY + tm_newcar_type(p.want) - 900u, 1); continue; }
                p.state = BUILT; p.shown = false; p.wait = 0; s_loads++; const double read = std::chrono::duration<double, std::milli>(a - p.since).count(), work = ms_since(a); p.since = Clock::now(); tm_newcars_menu_order(ctx, p.want, s_pad[p.want]);
                if (s_log) SAY("menus: %s stands in row %u, read in %.0f ms, built in %.1f ms\n", car(p.want)->file, p.row, read, work);
                break; }      /* one a picture */
            else if (ms_since(p.since) > 10000 && !vm_read8(TM_ROW_READY + tm_newcar_type(p.has) - 900u)) { SAY("%s: his model for the menus takes very long\n", car(p.has)->file); vm_write8(TM_ROW_READY + tm_newcar_type(p.has) - 900u, 1); } }      /* nobody waits for him any more; his place is not given away: the reader may still write into it */
        else if (p.state == BUILT && !p.shown && !((tm_paint_beside_busy() || (p.ahead == 1 && rsx_live_draw_ahead_busy(0x4D00u + i))) && ms_since(p.since) < 5000) && (vm_read8(TM_ROW_READY + tm_newcar_type(p.want) - 900u) || ms_since(p.since) > 1500)) show(ctx, p);
    }
    /* Large pictures for whom one step could show: up to 80 MB a car, so not for all seven. */
    for (uint32_t i = 0; i < s_n; i++) if (Place& p = s_p[i]; p.state == BUILT && !(p.shown && p.ahead == 2)) {
        bool near_him = false; for (uint32_t v = 0; v < s_views; v++) for (int d = -1; d <= 1; d++) near_him |= tm_newcar_k(900u + (d ? tm_show_beside(vm_read32(LOOKS_AT + 4u * v), d) : vm_read32(LOOKS_AT + 4u * v))) == p.want;
        if (p.shown && p.ahead == 1 && is_looked_at(p.want)) { if (!p.wait) p.since = Clock::now(), p.wait = 1; else if (ms_since(p.since) > 500) { ahead(p, false); p.ahead = 2; p.wait = 0; } }
        else { p.wait = 0; ahead(p, near_him); } }
    if (s_asked[4] == ~0u) for (uint32_t i = 0; i < s_views; i++) if (s_asked[i] != ~0u) if (const Place* p = of(tm_newcar_k(900u + s_asked[i])); p && p->state == BUILT && p->shown) {
        const uint32_t o = vm_read32(OF_PART + 4u * i), b = vm_read32(OBJECT + 4u * p->row); if (o && b && vm_read32(o) == vm_read32(b)) as_the_row(o, b); }
    /* What is read next: who is looked at; then who stands beside him on the page, so that nobody waits while he goes through the cars. */
    if (!is_loading()) {
        static uint32_t near_[TM_NEWCARS_MOST]; static uint32_t n; n = 0;
        const auto add = [](uint32_t k) { if (k >= tm_newcars_n || !has_model(k) || n >= s_n) return; for (uint32_t i = 0; i < n; i++) if (near_[i] == k) return; near_[n++] = k; };
        for (uint32_t p = 0; p < s_views; p++) add(looked_at(p));
        for (int d = 1; d <= 3; d++) for (uint32_t p = 0; p < s_views; p++) for (const int s : { d, -d }) add(tm_newcar_k(900u + tm_show_beside(vm_read32(LOOKS_AT + 4u * p), s)));
        for (uint32_t i = 0; i < n; i++) {
            Place* p = place_for(near_[i], [](uint32_t k) { for (uint32_t j = 0; j < n; j++) if (near_[j] == k) return false; return !is_looked_at(k); });
            if (p && p->state == FREE) { load(f, *p); break; } } }
    s_most_ms = std::max(s_most_ms, ms_since(t));
}

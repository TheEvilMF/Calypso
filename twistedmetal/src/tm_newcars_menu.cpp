/*
 * The new cars in the menus: lists, order, texts, portraits, and the car that stands there with its driver. BCUS98106 1.06.
 *
 * The pages know a car by its number - 900: ours are 25, 26, 27 and 16. The lists, the limits and the tables of names, portraits and tips have 28 places (numbers in the program's code: tools/post_lift.py).
 * The 3D world of the menus keeps its cars in some forty tables of 25 rows that touch each other. Cars 3, 6 and 7 have no model there, so their rows are lent to ours: the models in ui/<file>.psarc
 * carry the numbers 903, 906, 907, and whoever goes to these tables with 25..27 is sent to the row. Everybody else keeps seeing 25..27. The Dragula has a row of his own there, 16: his model says 916.
 */
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include "tm_newcars.h"
#include "tm_newcars_art.h"

#define LIFTED(X) void func_##X##_lifted(ppu_context*)
#define ORIGINAL(X) do { func_##X##_lifted(ctx); drain(ctx); } while (0)

namespace {
constexpr uint32_t CARS = 28;
constexpr uint32_t own_row(uint32_t k) { return tm_newcar_type(k) - 900u; }      /* 25, 26, 27, 16: what the pages call him */
constexpr uint32_t LOOKS_AT = 0x00F525E4u;      /* the car each of the four players looks at */

uint32_t r(const ppu_context* ctx, int i) { return (uint32_t)ctx->gpr[i]; }
uint32_t row_of(uint32_t car) { const uint32_t k = tm_newcar_k(900u + car); return k < TM_NEWCARS ? tm_newcar_menu_row(k) : car; }
void copy(uint32_t to, uint32_t from, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4) vm_write32(to + i, vm_read32(from + i)); }
uint32_t left_in(uint32_t stack) { return vm_read32(stack + 0x10u) - vm_read32(stack + 4u); }      /* free bytes of a MemoryStack */
uint32_t text8(uint32_t at, const char* a, const char* b, const char* c) { uint32_t n = at; for (const char* s : { a, b, c }) while (*s) vm_write8(n++, (uint8_t)*s++); vm_write8(n, 0); return at; }

/* ---- texts ---- */
struct Text { uint32_t id, at; bool trans; };
Text s_text[128]; std::atomic<uint32_t> s_texts{ 0 }; std::atomic<uint64_t> s_ids{ 0 }; std::mutex s_text_mx;      /* only ever grows, so the game reads it without the lock */
uint32_t s_room[2][2] = { { TM_NC_TEXTS, TM_NC_UISTACK }, { TM_NC_TIPTEXTS, TM_NC_TIPTEXTS + 0x800u } };                /* free from .. to */

uint32_t text_at(bool trans, uint32_t id) { for (uint32_t i = s_texts.load(std::memory_order_acquire); i-- > 0;) if (s_text[i].id == id && s_text[i].trans == trans) return s_text[i].at; return 0; }

/* ---- a player looks at the lent row for the time of one call ---- */
struct Lent {
    uint32_t a, own;
    explicit Lent(uint32_t player) : a(LOOKS_AT + 4u * (player & 3u)), own(player < 4u ? vm_read32(a) : 0) { if (row_of(own) != own) vm_write32(a, row_of(own)); else own = 0; }
    ~Lent() { if (own) vm_write32(a, own); }
    Lent(const Lent&) = delete;
};

uint32_t s_own[4];      /* the same for the second half of a frame: tm_newcars_menu_row .. the end of 3D0CE0 */

/* ---- where he stands in the menus ---- */
/* The rows of the game's car that is most like him: cameras, light. Then his own place, wheels on the road (z -4.4) and his middle where the other's is, and his driver's: on the seat of the match.
 * Numbers found with stand_view.py (our notes): the nine cameras drawn with the finished cars and the menus' driver. */
struct Stand { uint32_t like; float place[3], driver[3], driver_size; uint8_t arm; float far = 1.f; };      /* arm: how he holds the side arm, 0x1E before his face, 0x1F out of the window. far: how much further away the cameras stand than for the car he is like (a long car would stick out of the picture) */
const Stand k_stand[TM_NEWCARS] = {
    { 10, { -16.67f, 23.f, -2.02f }, { -17.01f, 22.71f, -1.32f }, .925f, 0x1F },
    { 10, { -16.35f, 23.f, -2.04f }, { -14.97f, 22.82f, -1.75f }, .9f, 0x1E },
    { 1, { -17.93f, 23.f, -2.85f }, { -17.76f, 21.68f, -2.75f }, .725f, 0x1E },
    { 10, { -16.35f, 23.f, -.92f }, { -18.45f, 22.37f, -1.79f }, 1.f, 0x1E, 1.3f } };
constexpr uint32_t PLACE = 0x017B63D4u, DRIVER = 0x017B7AF4u, DRIVER_SIZE = 0x00F52320u, FACE = 0x017B73ECu;      /* FACE: camera 0, right before the driver's face, the further the bigger he is */
const struct { uint32_t at, size; } k_table[] = { { PLACE, 0x14 }, { 0x017B65DCu, 0x18 }, { 0x017B6834u, 0x18 }, { 0x017B6A8Cu, 0x18 }, { 0x017B6CE4u, 0x18 }, { 0x017B6F3Cu, 0x18 }, { 0x017B7194u, 0x18 },
    { FACE, 0x18 }, { 0x017B7644u, 0x18 }, { 0x017B789Cu, 0x18 }, { DRIVER, 0xC }, { DRIVER_SIZE, 4 }, { 0x00F52420u, 0x10 } };

/* ---- lists of cars ---- */
uint32_t s_list[32]; unsigned s_lists;      /* those made here; a page that is gone leaves its address behind until somebody else gets it */

/* ---- the models of the menus ---- */
constexpr uint32_t GLOBAL = 0x017DFC90u /* memory that lives as long as the program */, UI_WORLD = 0x014E64D4u, LOADING = 0x00F485E0u /* the world that is being loaded */, VIDEO = UI_WORLD + 0x12Cu;
constexpr uint32_t W_FILES = 0x100u /* {records, count, ..} */, W_IN = 0x3FCu /* 1: all is read */, W_PROGRESS = 0x400u, W_SIZE = 0x404u, FILE_SIZE = 0x2Cu, LIST_MAX = 40;
constexpr uint32_t HEAD = (TM_NEWCARS * W_SIZE + LIST_MAX * FILE_SIZE + 0x7Fu) & ~0x7Fu;      /* of our piece of memory: a small world record for each car, then the joined list; behind it the MemoryStack for the files */
uint32_t s_piece, s_size, s_moved; bool s_ordered[TM_NEWCARS], s_wait; std::chrono::steady_clock::time_point s_since;
uint32_t record(uint32_t k) { return s_piece + k * W_SIZE; }

/* The archives of ours are asked for; false: there are none, or no room. They lie in a piece of our own: "UI World Main" has 2 MB left, theirs are more, and a stack that runs over writes into the sounds. */
bool order_models(ppu_context* ctx)
{
    uint32_t main = 0, video = 0; for (uint32_t k = 0; k < TM_NEWCARS; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k)); c->files) main += c->ui_main ? c->ui_main + 0x10000u : 0, video += c->ui_video + 0x100u;
    Frame f(ctx); for (uint32_t k = 0; k < TM_NEWCARS; k++) f.call(0x00084A38u, tm_newcar_type(k), 0);      /* the node that takes his paint: none until his new model is there */
    memset(s_ordered, 0, sizeof s_ordered); if (!main) return false;
    const auto out = [&](const char* why) { for (uint32_t k = 0; k < TM_NEWCARS; k++) if (tm_newcar_there(tm_newcar_type(k))) tm_newcar_out(k, why); return false; };
    if (!s_piece) {
        if (left_in(GLOBAL) < main + HEAD + 0x100000u) return out("no room for his model in the menus");
        s_size = main + HEAD; s_piece = f.call(0x004ED728u, GLOBAL, s_size, 0x80u, vm_read32(GLOBAL + 0x1Cu), 0); }
    if (left_in(VIDEO) < video) return out("no room for his pictures in the menus");
    for (uint32_t i = 0; i < HEAD; i += 4) vm_write32(s_piece + i, 0);
    f.call(0x004ED9FCu, TM_NC_UISTACK, s_piece + HEAD, s_size - HEAD, vm_read32(UI_WORLD + 0x10Cu + 0x1Cu));
    for (uint32_t k = 0; k < TM_NEWCARS; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k)); c->files && c->ui_main) {
        s_ordered[k] = true; f.call(0x0036D33Cu, text8(record(k), "ui/", c->file, ""), TM_NC_UISTACK, VIDEO, record(k), 0x00F11150u, 0x00F11158u); }      /* the program's own two: "it is in" and "so far" of a world */
    s_moved = 0; s_since = std::chrono::steady_clock::now(); return true;
}
bool models_in()      /* or nothing has moved for ten seconds: a file that is not whole says nothing at all */
{
    uint32_t moved = 0; bool all = true;
    for (uint32_t k = 0; k < TM_NEWCARS; k++) if (s_ordered[k]) { const uint8_t in = vm_read8(record(k) + W_IN); all &= in != 0; moved = moved * 31u + vm_read32(record(k) + W_PROGRESS) + in; }
    const auto now = std::chrono::steady_clock::now(); if (moved != s_moved) s_moved = moved, s_since = now;
    return all || now - s_since > std::chrono::seconds(10);
}
void join_models()      /* one list of files: what follows makes one world of it, and it goes with it */
{
    const uint32_t to = s_piece + TM_NEWCARS * W_SIZE; uint32_t n = 0; bool fits = true;
    const auto add = [&](uint32_t world) { const uint32_t from = vm_read32(world + W_FILES), m = vm_read32(world + W_FILES + 4u); if (n + m > LIST_MAX) { fits = false; return; } copy(to + n * FILE_SIZE, from, m * FILE_SIZE); n += m; };
    add(UI_WORLD);
    for (uint32_t k = 0; fits && k < TM_NEWCARS; k++) if (s_ordered[k]) { if (vm_read8(record(k) + W_IN)) add(record(k)); else tm_newcar_out(k, "his model for the menus did not come"); }
    if (!fits) { fprintf(stderr, "[newcars] the menus' list of files is longer than expected: no models of the new cars there\n"); fflush(stderr); return; }
    vm_write32(UI_WORLD + W_FILES, to); vm_write32(UI_WORLD + W_FILES + 4u, n);
}
}   // namespace

/* ---- texts ---- */

void tm_text_add(const char* set, uint32_t id, const char16_t* text)
{
    const std::lock_guard<std::mutex> hold(s_text_mx);
    const uint32_t i = s_texts.load(std::memory_order_relaxed); uint32_t n = 0; while (text[n++]) {}
    const bool trans = !strcmp(set, "trans"), tip = trans && id - 17000u < 1000u; const auto fits = [&](int w) { return s_room[w][1] - s_room[w][0] >= 2u * n; };
    const int w = fits(tip) ? tip : !tip; if (i == sizeof s_text / sizeof s_text[0] || !fits(w)) { fprintf(stderr, "[newcars] no room for text %s %u\n", set, id); fflush(stderr); return; }
    const uint32_t at = s_room[w][0]; for (uint32_t j = 0; j < n; j++) vm_write16(at + 2u * j, (uint16_t)text[j]);
    s_room[w][0] = at + 2u * n; s_text[i] = { id, at, trans }; s_ids.fetch_or(1ull << (id & 63u)); s_texts.store(i + 1, std::memory_order_release);
}
LIFTED(0035AE68);
void func_0035AE68(ppu_context* ctx)      /* (name of the set, number) -> UTF-16. The names of the sets stand in many places: compared by letters */
{
    const uint32_t id = r(ctx, 4), set = r(ctx, 3);
    if (s_ids.load(std::memory_order_relaxed) >> (id & 63u) & 1) {
        const uint32_t four = vm_read32(set); const bool trans = four == 0x7472616Eu && vm_read16(set + 4u) == 0x7300u, notrans = four == 0x6E6F7472u && vm_read32(set + 4u) == 0x616E7300u;
        if (trans || notrans) if (const uint32_t at = text_at(trans, id)) { ctx->gpr[3] = at; return; } }
    ORIGINAL(0035AE68);
    if (id == 0x2D4Cu) tm_newcars_announcer(ctx);      /* "%ls was destroyed by %ls": asked for once a player at this PC in the moment somebody is destroyed (26AB10), right behind the announcer's own turn (2696D0) */
}
LIFTED(003D308C);
void func_003D308C(ppu_context* ctx) { ORIGINAL(003D308C); for (uint32_t k = 0; k < TM_NEWCARS; k++) vm_write32(0x017BBA30u + 4u * own_row(k), text_at(false, tm_newcar_type(k) + 100u)); }      /* the table of the names */

/* ---- lists of cars ---- */

LIFTED(005D2FBC);
void func_005D2FBC(ppu_context* ctx)      /* (manager, places, .) -> list. Nothing but the eleven lists of cars has 25 places */
{
    const bool cars = r(ctx, 4) == 25u; if (cars) ctx->gpr[4] = CARS;
    ORIGINAL(005D2FBC); const uint32_t list = r(ctx, 3); if (!list) return;
    for (uint32_t& l : s_list) if (l == list) l = 0;
    if (cars) s_list[s_lists++ % 32u] = list;
}
LIFTED(005F1874);
void func_005F1874(ppu_context* ctx)      /* (list, entry): one more. The page begins with Death Warrant, 10, and ends with Juggernaut, 9: ours come behind him, 25, 26, 27 and 16, not between Talon, 24, and Darkside, 0, nor between 15 and 17 */
{
    const uint32_t list = r(ctx, 3); ORIGINAL(005F1874);
    bool cars = false; for (const uint32_t l : s_list) cars |= l == list;
    if (!cars || vm_read8(list + 0x20u) != CARS || vm_read8(list + 0x21u) != CARS || vm_read32(list + 0x4Cu) != 1u) return;
    const uint32_t right = vm_read32(list + 0x44u), left = vm_read32(list + 0x48u); static constexpr uint8_t NEXT[][2] = { { 9, 25 }, { 27, 16 }, { 16, 10 }, { 24, 0 }, { 15, 17 } };      /* 25 to 27 stand beside each other already */
    for (const auto& n : NEXT) { vm_write8(right + n[0], n[1]); vm_write8(left + n[1], n[0]); }
}

/* ---- portraits ---- */

LIFTED(0018306C);
void func_0018306C(ppu_context* ctx)      /* at the start: single pictures. The table of the cars' portraits is 25 long, so it moves; one of ours without files shows what car 903 has, the emblem (car 916 has nothing at all) */
{
    ORIGINAL(0018306C);
    for (uint32_t i = 0; i < CARS; i++) copy(TM_NC_PORTRAITS + 0x18u * i, 0x0120D898u + 0x18u * (tm_newcar_k(900u + i) < TM_NEWCARS ? 3u : i), 0x18);
    Frame f(ctx);
    for (uint32_t k = 0; k < TM_NEWCARS; k++) if (tm_newcar_there(tm_newcar_type(k))) {
        const char* file = tm_newcar(tm_newcar_type(k))->file; constexpr uint32_t PICTURES = 0x017DFC70u;
        if (left_in(PICTURES) < 0x8000u || !f.call(0x006BC190u, TM_NC_PORTRAITS + 0x18u * own_row(k), text8(f.local(0), "icons/", file, ".rtt"), PICTURES)) { fprintf(stderr, "[newcars] no portrait of %s\n", file); fflush(stderr); } }
}

/* ---- the 3D world of the menus ---- */

LIFTED(003D5BD0);
void func_003D5BD0(ppu_context* ctx)      /* fills the tables: where each car stands, where from it is seen */
{
    ORIGINAL(003D5BD0);
    for (uint32_t k = 0; k < TM_NEWCARS; k++) {
        const Stand& s = k_stand[k]; const uint32_t row = tm_newcar_menu_row(k);
        for (const auto& t : k_table) copy(t.at + t.size * row, t.at + t.size * s.like, t.size);
        for (const auto& t : k_table) if (s.far != 1.f && t.size == 0x18u && t.at != FACE) for (uint32_t i = 0; i < 3; i++) {
            const float seen = tm_float(PLACE + 0x14u * s.like + 4u * i); tm_float(t.at + 0x18u * row + 4u * i, s.place[i] + (tm_float(t.at + 0x18u * s.like + 4u * i) - seen) * s.far); }
        const float bigger = s.driver_size / tm_float(DRIVER_SIZE + 4u * s.like);
        for (uint32_t i = 0; i < 3; i++) {
            const float before = tm_float(FACE + 0x18u * s.like + 4u * i) - tm_float(DRIVER + 0xCu * s.like + 4u * i);
            tm_float(PLACE + 0x14u * row + 4u * i, s.place[i]); tm_float(DRIVER + 0xCu * row + 4u * i, s.driver[i]); tm_float(FACE + 0x18u * row + 4u * i, s.driver[i] + before * bigger); }
        if (bigger < .95f) tm_float(FACE + 0x18u * row, tm_float(FACE + 0x18u * row) + .2f);      /* straight away from his face (it looks along -x): so near to a small driver the picture's near limit cut the nose off in the main menu. Tried in the running game */
        tm_float(DRIVER_SIZE + 4u * row, s.driver_size); }
}
LIFTED(003D95DC); LIFTED(003D9B9C); LIFTED(003CFF90); LIFTED(003D9918); LIFTED(003D0CE0);
void func_003D95DC(ppu_context* ctx) { ctx->gpr[5] = row_of(r(ctx, 5) & 0xFFu); ORIGINAL(003D95DC); }      /* (ui, ., car): show him and nobody else */
void func_003D9B9C(ppu_context* ctx) { ctx->gpr[5] = row_of(r(ctx, 5) & 0xFFu); ORIGINAL(003D9B9C); }      /* (ui, ., car, player): the same in one part of a split screen */
void func_003CFF90(ppu_context* ctx) { const Lent row(r(ctx, 5)); ORIGINAL(003CFF90); }                     /* (which, ., player): another camera */
void func_003D9918(ppu_context* ctx)      /* (ui, ., player): the state of his side arm's switch. It writes through the pointer without looking */
{
    const uint32_t player = r(ctx, 5); const Lent row(player);
    if (player < 4u && !vm_read32(r(ctx, 3) + 0x3CD4u + 8u * vm_read32(LOOKS_AT + 4u * player))) return;
    ORIGINAL(003D9918);
}
/* Every frame of the menus. It begins with the pages, and they compare what a player looks at with what he has chosen: for them it has to stay as it is. Behind them, from tm_newcars_menu_row on, only the tables ask. */
void tm_newcars_menu_row(ppu_context*) { for (uint32_t p = 0; p < 4; p++) if (const uint32_t a = LOOKS_AT + 4u * p, car = vm_read32(a); row_of(car) != car) { s_own[p] = car; vm_write32(a, row_of(car)); } }
void func_003D0CE0(ppu_context* ctx)
{
    ORIGINAL(003D0CE0);
    for (uint32_t p = 0; p < 4; p++) if (const uint32_t a = LOOKS_AT + 4u * p; s_own[p]) { if (vm_read32(a) == row_of(s_own[p])) vm_write32(a, s_own[p]); s_own[p] = 0; }
}
LIFTED(003D3978);
void func_003D3978(ppu_context* ctx)      /* the world is new: every car is painted, first the one that is looked at. Ours too: a page says LOADING CUSTOM PAINT until its car is done */
{
    const uint32_t first = vm_read32(LOOKS_AT); ORIGINAL(003D3978);
    Frame f(ctx); for (uint32_t k = 0; k < TM_NEWCARS; k++) if (own_row(k) != first && tm_newcar_there(tm_newcar_type(k))) f.call(0x003D354Cu, own_row(k), 0);
}
/* A world's files are read, then it is built: comes every frame until then (r3 = 1: again). The game's own archive first, so all of it keeps its place; then ours, then both lists as one. */
LIFTED(0020F198);
void func_0020F198(ppu_context* ctx)
{
    if (vm_read32(LOADING) == UI_WORLD) {
        const bool in = vm_read8(UI_WORLD + W_IN) != 0;
        if (in ? order_models(ctx) : s_wait && !models_in()) { if (in) { s_wait = true; vm_write8(UI_WORLD + W_IN, 0); } ctx->gpr[3] = 1; return; }      /* the waiting picture stands as long as W_IN is 0 */
        if (!in && s_wait) { join_models(); vm_write8(UI_WORLD + W_IN, 1); }
        s_wait = false; }
    ORIGINAL(0020F198);
}

void tm_newcars_menu_start(void)
{
    for (uint32_t i = 0; i < 25; i++) vm_write32(TM_NC_TIPS + 4u * i, vm_read32(0x00F45034u + 4u * i));      /* number of tips of each car */
    for (uint32_t k = 0; k < TM_NEWCARS; k++) {
        const TmNewCar& c = *tm_newcar(tm_newcar_type(k)); const uint32_t row = own_row(k); tm_text_add("notrans", 1000u + row, c.name); tm_text_add("trans", 0x26AFu + row, k_newcar_special[k]);
        if (c.files && !c.ui_main) { fprintf(stderr, "[newcars] %s has no model for the menus (ui/%s.psarc): his place on the vehicle page stays empty\n", c.file, c.file); fflush(stderr); }
        uint32_t n = 0; while (n < 4 && k_newcar_tip[k][n]) { tm_text_add("trans", 17000u + 10u * row + n, k_newcar_tip[k][n]); n++; }
        vm_write32(TM_NC_TIPS + 4u * row, n); vm_write8(0x00F52384u + row, k_stand[k].arm); vm_write8(0x00F52384u + tm_newcar_menu_row(k), k_stand[k].arm); }
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The new cars in the menus: lists, order, texts, portraits, and the car that stands there with its driver. BCUS98106 1.06.
 *
 * The pages know a car by its number - 900. How long the lists are, the limits and the tables of names, portraits and tips are ours: TM_ROW_* in tm_newcars.h, up to 128 rows (numbers in the program's code: tools/post_lift.py).
 * The 3D world of the menus keeps its cars in some forty tables of 25 rows that touch each other. Cars 3, 11, 7 .. have no model there, so their rows are lent to ours, to each when somebody looks at him (tm_newcars_show.cpp): whoever goes to
 * these tables with a row of ours is sent to that one. Everybody else keeps seeing his own. A car whose model is not there leaves an empty place, never another car.
 */
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include "tm_newcars.h"
#include "tm_carsize.h"
#include "tm_cage_page.h"
#include "tm_sky_rows.h"
#include "tm_newcars_art.h"
#include "tm_newcars_hatch.h"
#include "tm_newcars_show.h"
#include "tm_watch.h"

const char* tm_newcars_why(void);      /* tm_newcars.cpp */
void tm_notice(const char* text);      /* tm_notice.cpp */

#define LIFTED(X) void func_##X##_lifted(ppu_context*)
#define ORIGINAL(X) do { func_##X##_lifted(ctx); drain(ctx); } while (0)

namespace {
uint32_t own_row(uint32_t k) { return tm_newcar_type(k) - 900u; }      /* what the pages call him */
constexpr uint32_t LOOKS_AT = 0x00F525E4u;      /* the car each of the four players looks at */

uint32_t r(const ppu_context* ctx, int i) { return (uint32_t)ctx->gpr[i]; }
uint32_t row_of_lender(uint32_t car) { const TmNewCar* c = tm_newcar(900u + car); return c ? c->lender - 900u : car; }
bool s_lent;      /* a row stands there where otherwise the car does: 6 and 16 are rows of the shelf and cars of ours, too */
uint32_t row_of(uint32_t car) { if (s_lent) return car; const uint32_t k = tm_newcar_k(900u + car); return k < TM_NEWCARS_MOST ? tm_show_row(k) : car; }
void copy(uint32_t to, uint32_t from, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4) vm_write32(to + i, vm_read32(from + i)); }
uint32_t left_in(uint32_t stack) { return vm_read32(stack + 0x10u) - vm_read32(stack + 4u); }      /* free bytes of a MemoryStack */
uint32_t text8(uint32_t at, const char* a, const char* b, const char* c) { uint32_t n = at; for (const char* s : { a, b, c }) while (*s) vm_write8(n++, (uint8_t)*s++); vm_write8(n, 0); return at; }

/* ---- texts ---- */
/* A table that only ever grows, so the game reads it without the lock: 2048 places, found by the number, the next free one behind it. */
struct Text { std::atomic<uint32_t> key, at; }; constexpr uint32_t TEXTS = 2048;
Text s_text[TEXTS]; uint32_t s_texts, s_room = TM_NC_TEXTS; std::mutex s_text_mx;
uint32_t key(bool trans, uint32_t id) { return (id & 0x7FFFFFFFu) << 1 | trans; }      /* 0 is no text of ours */
uint32_t place_of(uint32_t k) { return (k * 2654435761u) >> 21; }
uint32_t text_at(bool trans, uint32_t id) { const uint32_t k = key(trans, id); for (uint32_t i = place_of(k);; i = (i + 1) % TEXTS) { const uint32_t is = s_text[i].key.load(std::memory_order_acquire); if (is == k) return s_text[i].at.load(std::memory_order_acquire); if (!is) return 0; } }

/* ---- a player looks at the lent row for the time of one call ---- */
struct Lent {
    uint32_t a, own;
    explicit Lent(uint32_t player) : a(LOOKS_AT + 4u * (player & 3u)), own(player < 4u ? vm_read32(a) : 0) { if (const uint32_t row = row_of(own); row != own) vm_write32(a, row), s_lent = true; else own = 0; }
    ~Lent() { if (own) vm_write32(a, own), s_lent = false; }
    Lent(const Lent&) = delete;
};

/* Minion's driver stands in the open hatch (tm_newcars_hatch.cpp). `row` = place in the 3D world of the menus */
bool in_the_hatch(uint32_t row) { const TmNewCar* c = tm_newcar(tm_newcar_type(tm_show_car(row))); return c && c->files && c->like == TM_MINION_K; }

uint32_t s_own[4], s_row[4];      /* the same for the second half of a frame: tm_newcars_menu_row .. the end of 3D0CE0 */

/* ---- where he stands in the menus ---- */
/* From his entry (tm_newcars_list.h: TmNewCarStand). */
constexpr uint32_t PLACE = 0x017B63D4u, DRIVER = 0x017B7AF4u, DRIVER_SIZE = 0x00F52320u, FACE = 0x017B73ECu;      /* FACE: camera 0, right before the driver's face, the further the bigger he is */
const struct { uint32_t at, size; } k_table[] = { { PLACE, 0x14 }, { 0x017B65DCu, 0x18 }, { 0x017B6834u, 0x18 }, { 0x017B6A8Cu, 0x18 }, { 0x017B6CE4u, 0x18 }, { 0x017B6F3Cu, 0x18 }, { 0x017B7194u, 0x18 },
    { FACE, 0x18 }, { 0x017B7644u, 0x18 }, { 0x017B789Cu, 0x18 }, { DRIVER, 0xC }, { DRIVER_SIZE, 4 }, { 0x00F52420u, 0x10 } };

/* ---- lists of cars ---- */
uint32_t s_list[32]; unsigned s_lists;      /* those made here; a page that is gone leaves its address behind until somebody else gets it */

constexpr uint32_t UI_WORLD = 0x014E64D4u, LOADING = 0x00F485E0u /* the world that is being loaded */, W_IN = 0x3FCu /* 1: all is read */; bool s_wait;
}   // namespace

/* ---- texts ---- */

void tm_text_add(const char* set, uint32_t id, const char16_t* text)
{
    const std::lock_guard<std::mutex> hold(s_text_mx); const uint32_t k = key(!strcmp(set, "trans"), id); uint32_t n = 0; while (text[n++]) {}
    if (!id || s_texts >= TEXTS * 3u / 4u || s_room + 2u * n > TM_NC_TEXTS_END) { fprintf(stderr, "[newcars] no room for text %s %u\n", set, id); fflush(stderr); return; }
    const uint32_t at = s_room; s_room += 2u * n; for (uint32_t j = 0; j < n; j++) vm_write16(at + 2u * j, (uint16_t)text[j]);
    uint32_t i = place_of(k); while (s_text[i].key.load(std::memory_order_relaxed) && s_text[i].key.load(std::memory_order_relaxed) != k) i = (i + 1) % TEXTS;
    s_text[i].at.store(at, std::memory_order_release); if (!s_text[i].key.exchange(k, std::memory_order_acq_rel)) s_texts++;
}
uint32_t tm_text_own(const char16_t* text)      /* without a number: where it stands in the title's memory */
{
    const std::lock_guard<std::mutex> hold(s_text_mx); uint32_t n = 0; while (text[n++]) {} if (s_room + 2u * n > TM_NC_TEXTS_END) { fprintf(stderr, "[newcars] no room for a text\n"); fflush(stderr); return TM_NC_TEXTS; }
    const uint32_t at = s_room; s_room += 2u * n; for (uint32_t j = 0; j < n; j++) vm_write16(at + 2u * j, (uint16_t)text[j]); return at;
}
LIFTED(0035AE68);
void func_0035AE68(ppu_context* ctx)      /* (name of the set, number) -> UTF-16. The names of the sets stand in many places: compared by letters */
{
    uint32_t id = r(ctx, 4); const uint32_t set = r(ctx, 3), four = vm_read32(set);
    const bool trans = four == 0x7472616Eu && vm_read16(set + 4u) == 0x7300u, notrans = four == 0x6E6F7472u && vm_read32(set + 4u) == 0x616E7300u;
    if (trans) ctx->gpr[4] = id = tm_watch_words(id);      /* who has won, said to somebody who only watches */
    if (trans && (id == 0x102u || id == 0x103u || id == 0x27Au)) if (const uint32_t at = tm_cage_text((uint32_t)ctx->lr, id)) { ctx->gpr[3] = at; return; }      /* DEATH MATCH: it may be ELECTRIC CAGE */
    if (trans && !id && tm_sky_rows_here((uint32_t)ctx->lr)) tm_sky_rows_build(ctx);      /* a page GAME SETUP has all its rows: TIME OF DAY and WEATHER behind them */
    if (trans || notrans) if (const uint32_t at = text_at(trans, id)) { ctx->gpr[3] = at; return; }
    if (trans && id - TM_TEXT_SPECIAL < 25u) ctx->gpr[4] = id = 9903u + (id - TM_TEXT_SPECIAL);      /* the pages ask under numbers with room for 128 rows: the game's own 25 stand where they always did */
    else if (trans && id - TM_TEXT_TIPS < 250u) ctx->gpr[4] = id = 17000u + (id - TM_TEXT_TIPS);
    else if (trans && (id - TM_TEXT_SPECIAL < TM_ROWS || id - TM_TEXT_TIPS < 10u * TM_ROWS)) { const bool tip = id >= TM_TEXT_TIPS; const uint32_t row = tip ? (id - TM_TEXT_TIPS) / 10u : id - TM_TEXT_SPECIAL, lender = row_of_lender(row); ctx->gpr[4] = id = tip ? 17000u + 10u * lender + (id - TM_TEXT_TIPS) % 10u : 9903u + lender; }      /* a car without words of his own: the lender's */
    ORIGINAL(0035AE68);
    if (id == 0x2D4Cu) tm_newcars_announcer(ctx);      /* "%ls was destroyed by %ls": asked for once a player at this PC in the moment somebody is destroyed (26AB10), right behind the announcer's own turn (2696D0) */
}
LIFTED(003D308C);
void func_003D308C(ppu_context* ctx) { ORIGINAL(003D308C); for (uint32_t k = 0; k < tm_newcars_n; k++) if (own_row(k) < 25u) vm_write32(0x017BBA30u + 4u * own_row(k), text_at(false, tm_newcar_type(k) + 100u)); }      /* the table of the names, 32 places */
LIFTED(003D9290);
void func_003D9290(ppu_context* ctx) { const uint32_t row = r(ctx, 3); if (row >= 25u && row < TM_ROWS) ctx->gpr[3] = text_at(false, 1000u + row); else ORIGINAL(003D9290); }      /* (row): his name in there */

/* ---- lists of cars ---- */

LIFTED(005D2FBC);
void func_005D2FBC(ppu_context* ctx)      /* (manager, places, .) -> list. Nothing but the eleven lists of cars has 25 places */
{
    const bool cars = r(ctx, 4) == 25u; if (cars) ctx->gpr[4] = tm_newcar_rows_end();
    ORIGINAL(005D2FBC); const uint32_t list = r(ctx, 3); if (!list) return;
    for (uint32_t& l : s_list) if (l == list) l = 0;
    if (cars) s_list[s_lists++ % 32u] = list;
    static bool told; if (cars && !told) { told = true; if (const char* why = tm_newcars_why()) { fprintf(stderr, "[newcars] said on the vehicle page: %s\n", why); fflush(stderr); static const std::string stays = why; tm_notice(stays.c_str()); } }
}
/* The order: the page begins with Death Warrant, 10, goes on to Talon, 24, then from Darkside, 0, to Juggernaut, 9; ours come behind him in the order of the list, and then 10 again. Rows 7, 22, 23 and those without a car stand in no list. */
static uint32_t ring(uint8_t to[TM_ROWS])
{
    uint32_t n = 0; for (uint32_t i = 0; i < 25u; i++) if (const uint32_t row = (10u + i) % 25u; row != 7u && row != 22u && row != 23u && !tm_newcar_known(900u + row)) to[n++] = (uint8_t)row;
    for (uint32_t k = 0; k < tm_newcars_n; k++) to[n++] = (uint8_t)own_row(k);
    return n;
}
LIFTED(005F1874);
void func_005F1874(ppu_context* ctx)      /* (list, entry): one more. Rows without a car: hidden at once, and nobody's next */
{
    const uint32_t list = r(ctx, 3), entry = r(ctx, 4), end = tm_newcar_rows_end(); ORIGINAL(005F1874);
    bool cars = false; for (const uint32_t l : s_list) cars |= l == list;
    if (!cars || vm_read8(list + 0x21u) != end) return;
    if (const uint32_t row = r(ctx, 3); row >= 25u && row < TM_ROWS && !tm_newcar_known(900u + row)) { const uint64_t was = ctx->gpr[3]; { Frame f(ctx); f.call(0x005CE164u, entry, 4u, 1u); } ctx->gpr[3] = was; }
    if (vm_read8(list + 0x20u) != end || vm_read32(list + 0x4Cu) != 1u) return;
    static uint8_t order[TM_ROWS]; static const uint32_t n = ring(order); const uint32_t right = vm_read32(list + 0x44u), left = vm_read32(list + 0x48u);
    for (uint32_t i = 0; i < n; i++) { const uint32_t a = order[i], b = order[(i + 1) % n]; vm_write8(right + a, (uint8_t)b); vm_write8(left + b, (uint8_t)a); }
}

/* ---- portraits ---- */

LIFTED(0018306C);
void func_0018306C(ppu_context* ctx)      /* at the start: single pictures. The table of the cars' portraits is 25 long, so it moves; one of ours without files shows what car 903 has, the emblem (car 916 has nothing at all) */
{
    ORIGINAL(0018306C);
    for (uint32_t i = 0; i < TM_ROWS; i++) copy(TM_ROW_PORTRAITS + 0x18u * i, 0x0120D898u + 0x18u * (tm_newcar(900u + i) ? 3u : i < 25u ? i : 3u), 0x18);
    Frame f(ctx); uint32_t of[TM_NEWCARS] = {};      /* the same picture is read once, however many wear it */
    for (uint32_t k = 0; k < tm_newcars_n; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k)); c->files) {
        constexpr uint32_t PICTURES = 0x017DFC70u; const uint32_t at = TM_ROW_PORTRAITS + 0x18u * own_row(k); if (of[c->like]) { copy(at, of[c->like], 0x18); continue; }
        if (left_in(PICTURES) < 0x8000u || !f.call(0x006BC190u, at, text8(f.local(0), "icons/", c->file, ".rtt"), PICTURES)) { fprintf(stderr, "[newcars] no portrait of %s\n", c->file); fflush(stderr); } else of[c->like] = at; }
}

/* ---- the 3D world of the menus ---- */

LIFTED(003D5BD0);
void func_003D5BD0(ppu_context* ctx) { ORIGINAL(003D5BD0); tm_show_places(); tm_carsize_stand(); }      /* fills the tables: where each car stands, where from it is seen */
void tm_show_stand(uint32_t k, uint32_t row, bool he_is_there)
{
    const TmNewCar& c = *tm_newcar(tm_newcar_type(k)); static const TmNewCarStand none = {}; const TmNewCarStand& s = c.entry ? c.entry->stand : none; const bool own = s.driver_size > 0; const uint32_t like = own ? s.like : c.lender - 900u;
    for (const auto& t : k_table) copy(t.at + t.size * row, t.at + t.size * like, t.size);
    const uint8_t arm = own ? s.arm : vm_read8(0x00F52384u + like); vm_write8(TM_ROW_POSE + row, arm); vm_write8(0x00F52384u + row, arm);
    if (own) {      /* a car nobody has measured yet stands where his lender does */
        for (const auto& t : k_table) if (s.away != 1.f && t.size == 0x18u && t.at != FACE) for (uint32_t i = 0; i < 3; i++) {
            const float seen = tm_float(PLACE + 0x14u * s.like + 4u * i); tm_float(t.at + 0x18u * row + 4u * i, s.place[i] + (tm_float(t.at + 0x18u * s.like + 4u * i) - seen) * s.away); }
        if (s.cams) { uint32_t n = 0; for (const auto& t : k_table) if (t.size == 0x18u && t.at != FACE) { for (uint32_t i = 0; i < 3; i++) tm_float(t.at + 0x18u * row + 4u * i, s.cams[n][i]); n++; } }
        const float bigger = s.driver_size / tm_float(DRIVER_SIZE + 4u * s.like);
        for (uint32_t i = 0; i < 3; i++) {
            const float before = tm_float(FACE + 0x18u * s.like + 4u * i) - tm_float(DRIVER + 0xCu * s.like + 4u * i);
            tm_float(PLACE + 0x14u * row + 4u * i, s.place[i]); tm_float(DRIVER + 0xCu * row + 4u * i, s.driver[i]); tm_float(FACE + 0x18u * row + 4u * i, s.driver[i] + before * bigger); }
        if (bigger < .95f) tm_float(FACE + 0x18u * row, tm_float(FACE + 0x18u * row) + .2f);      /* straight away from his face (it looks along -x): so near to a small driver the picture's near limit cut the nose off in the main menu. Tried in the running game */
        tm_float(DRIVER_SIZE + 4u * row, s.driver_size);
        if (c.like == TM_MINION_K) {      /* he stands upright: camera 0 as for the game's car whose driver does */
            copy(0x00F52420u + 0x10u * row, 0x00F52420u + 0x10u * MINION_FACE, 0x10);      /* where the flame of Sweet Tooth's man burns: for the seated ones .35 ft lower, over his face */
            copy(FACE + 0x18u * row, FACE + 0x18u * MINION_FACE, 0x18); const float as = s.driver_size / tm_float(DRIVER_SIZE + 4u * MINION_FACE);
            for (uint32_t i = 0; i < 3; i++) tm_float(FACE + 0x18u * row + 4u * i, s.driver[i] + as * (tm_float(FACE + 0x18u * MINION_FACE + 4u * i) - tm_float(DRIVER + 0xCu * MINION_FACE + 4u * i))); } }
    if (!he_is_there) tm_float(DRIVER + 0xCu * row + 8u, tm_float(DRIVER + 0xCu * row + 8u) - 500.f);      /* nobody sits in the air while his car is on its way */
}
uint32_t tm_show_beside(uint32_t car, int steps)
{
    static uint8_t order[TM_ROWS]; static const uint32_t n = ring(order);
    for (uint32_t i = 0; i < n; i++) if (order[i] == car) return order[((int)(i + n) + steps) % (int)n];
    return car;
}
LIFTED(003D95DC); LIFTED(003D9B9C); LIFTED(003CFF90); LIFTED(003D9918); LIFTED(003D0CE0);
void func_003D95DC(ppu_context* ctx) { const uint32_t car = r(ctx, 5) & 0xFFu, row = row_of(car); ctx->gpr[5] = row; ORIGINAL(003D95DC); tm_show_asked(4, car); }      /* (ui, ., car): show him and nobody else */
void func_003D9B9C(ppu_context* ctx) { const uint32_t car = r(ctx, 5) & 0xFFu; const uint32_t part = r(ctx, 6); ctx->gpr[5] = row_of(car); ORIGINAL(003D9B9C); if (part < 4u) tm_show_asked(part, car); }      /* (ui, ., car, player): the same in one part of a split screen */
void func_003CFF90(ppu_context* ctx) { const Lent row(r(ctx, 5)); ORIGINAL(003CFF90); }                     /* (which, ., player): another camera */
void func_003D9918(ppu_context* ctx)      /* (ui, ., player): the state of his side arm's switch. It writes through the pointer without looking */
{
    const uint32_t player = r(ctx, 5); const Lent row(player);
    if (player < 4u && !vm_read32(r(ctx, 3) + 0x3CD4u + 8u * vm_read32(LOOKS_AT + 4u * player))) return;
    ORIGINAL(003D9918);
}
/* Every frame of the menus. It begins with the pages, and they compare what a player looks at with what he has chosen: for them it has to stay as it is. Behind them, from tm_newcars_menu_row on, only the tables ask. */
void tm_newcars_menu_row(ppu_context* ctx)
{
    const uint32_t views = [&] { Frame f(ctx); return f.call(0x006C0754u); }();      /* the others look at nothing, and take nobody's place */
    for (uint32_t p = 0; p < 4 && p < views; p++) { const uint32_t a = LOOKS_AT + 4u * p, car = vm_read32(a), row = row_of(car); if (row != car) { s_own[p] = car; s_row[p] = row; vm_write32(a, row); } }
    s_lent = true;
    bool stands[4]; for (uint32_t p = 0; p < 4; p++) stands[p] = in_the_hatch(vm_read32(LOOKS_AT + 4u * p)); tm_newcar_hatch(ctx, stands);
}
void func_003D0CE0(ppu_context* ctx)
{
    tm_show_frame(ctx); ORIGINAL(003D0CE0); s_lent = false; tm_newcars_menu_paints(ctx);
    for (uint32_t p = 0; p < 4; p++) if (const uint32_t a = LOOKS_AT + 4u * p; s_own[p]) { if (vm_read32(a) == s_row[p]) vm_write32(a, s_own[p]); s_own[p] = 0; }
}
LIFTED(003D3978);
void func_003D3978(ppu_context* ctx)      /* the world is new: every car is painted, first the one that is looked at. Ours too: a page says LOADING CUSTOM PAINT until its car is done */
{
    const uint32_t first = vm_read32(LOOKS_AT);
    ORIGINAL(003D3978); tm_newcar_hatch_new();
    Frame f(ctx); for (uint32_t k = 0; k < tm_newcars_n; k++) if (own_row(k) != first && tm_newcar_there(tm_newcar_type(k))) f.call(0x003D354Cu, own_row(k), 0);
}
/* A world's files are read, then it is built: comes every frame until then (r3 = 1: again). The game's own archive first, so all of it keeps its place; then the car that is looked at, so that he stands there from the first picture on. */
LIFTED(0020F198);
void func_0020F198(ppu_context* ctx)
{
    if (vm_read32(LOADING) == UI_WORLD) {
        const bool in = vm_read8(UI_WORLD + W_IN) != 0;
        if (in ? tm_show_begin(ctx) : s_wait && !tm_show_begun()) { if (in) { s_wait = true; vm_write8(UI_WORLD + W_IN, 0); } ctx->gpr[3] = 1; return; }      /* the waiting picture stands as long as W_IN is 0 */
        if (!in && s_wait) vm_write8(UI_WORLD + W_IN, 1);
        s_wait = false; if (in) tm_carsize_menu(UI_WORLD); }
    ORIGINAL(0020F198);
}

void tm_newcars_menu_start(void)
{
    for (uint32_t i = 0; i < 25u; i++) vm_write32(TM_ROW_TIPS + 4u * i, vm_read32(0x00F45034u + 4u * i)), vm_write8(TM_ROW_POSE + i, vm_read8(0x00F52384u + i));      /* number of tips of each car; how he holds the side arm */
    vm_write32(TM_ROW_LIMIT, tm_newcar_rows_end()); vm_write32(TM_ROW_LIMIT + 4u, tm_newcar_rows_end() - 1u); vm_write32(TM_ROW_LIMIT + 8u, 25u); vm_write32(TM_ROW_LIMIT + 12u, 24u);
    for (uint32_t k = 0; k < TM_NEWCARS_MOST; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k))) {
        const uint32_t row = own_row(k), lender = c->lender - 900u; tm_text_add("notrans", 1000u + row, c->name);
        const uint32_t drawn = c->like < sizeof k_newcar_special / sizeof *k_newcar_special ? c->like : ~0u; uint32_t n = 0; if (drawn != ~0u) { tm_text_add("trans", TM_TEXT_SPECIAL + row, k_newcar_special[drawn]); while (n < 4 && k_newcar_tip[drawn][n]) { tm_text_add("trans", TM_TEXT_TIPS + 10u * row + n, k_newcar_tip[drawn][n]); n++; } }
        if (c->files && !c->ui_main) { fprintf(stderr, "[newcars] %s has no model for the menus (ui/%s.psarc): his place stays empty\n", c->file, c->file); fflush(stderr); }
        vm_write32(TM_ROW_TIPS + 4u * row, drawn != ~0u ? n : vm_read32(0x00F45034u + 4u * lender)); vm_write8(TM_ROW_POSE + row, c->entry && c->entry->stand.driver_size > 0 ? c->entry->stand.arm : vm_read8(0x00F52384u + lender)); }
}

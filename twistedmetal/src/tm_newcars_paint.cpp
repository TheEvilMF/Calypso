// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The paint of Crazy 8, Yellow Jacket, Twister, the Dragula and Mr. Slam (cars 925, 926, 927, 916, 906). BCUS98106 1.06.
 *
 * The game makes the picture of a painted car itself: the mixer at 0xFD6E50 takes _colr, _prot and a skin and writes the result over the picture in the loaded model. It has two lists, one for the
 * menus (CA7F0, worked off by CA928) and one for the match (CBBF0, CB110). Both know a car by its number alone: they ask who receives the picture (84A38 notes it, 84AF8 tells it), whether the car can
 * be painted (85964) and what its files are called (84B18, 84BA0, 84E74). The answers stand in tables with rows for 900 .. 924; for ours they are given here.
 * What a car wears are 16 bytes in the player's record, +0x128 .. +0x137 (the "look"). They go to the other PCs with the car, so everybody sees the same.
 *
 *   The factory paint is the picture the car was built with: <pre>_look.rtt goes to the mixer as _colr AND as _prot. Where both are equal the mixer changes nothing, whatever the colours are; that it packs the
 *   picture once more costs .1 to .4 of 255 (measured with the game's own program on our files: our notes).
 *   Every other colour and skin is mixed from the real _colr and _prot, made from the same picture (a tool of ours).
 *
 * The records with the own colours and the number of the chosen look are ours (TM_NC_PAINT, s_scheme, saves\newcars.json): the game's save and its colour tables end after 25 cars and are never touched for ours.
 * A PC without a car's files shows the lender's body and with it the lender's own factory paint, never a paint made for another shape.
 * What the paint shop adds here: our notes.
 */
#include "tm_test_env.h"
#include "tm_newcars.h"
#include "tm_newcars_show.h"
#include "tm_designs.h"
#include "tm_designs_on.h"
#include <io.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#define GAME(X) do { func_##X##_lifted(ctx); drain(ctx); } while (0)
#define HOOK(X) void func_##X##_lifted(ppu_context*); void func_##X(ppu_context* ctx)

namespace {

constexpr uint32_t MIXER = 0x00FD6E50u, PATH = 0x00FCBCCCu, READY = TM_ROW_READY;      /* the game's mixer; its buffer for file names; "this menu car has its paint", one byte a row */
constexpr uint32_t PLAYERS = 0x01695300u, MENU_OBJECT = 0x017B9AECu;                 /* the four players of this PC; the picture object of each menu car, by row */
constexpr uint32_t PAL_CAR = 0x017B9834u, PAL_SKIN = 0x017B9858u, PAL_WHEEL = 0x017B987Cu;
constexpr uint32_t SKIN_NAMES = 0xE925u;                                             /* set "notrans", + 2 row: 256 numbers nobody else uses */
constexpr uint32_t OWN = 8, WHITE = TM_NEWCAR_WHITE;

/* ---- the five factory looks of each car and the names of the first two: tm_newcars_list.h ---- */
const TmNewCarFactory& factory_of(uint32_t k, uint32_t s) { return tm_newcar(tm_newcar_type(k))->entry->paint[s]; }

std::atomic<uint32_t> s_target[TM_NEWCARS_MOST];      /* the node that receives the paint: the menu model, or the car of the match that was made last (84A38) */
uint8_t s_scheme[4][TM_NEWCARS_MOST];                 /* which of the five looks each player of this PC has chosen */
bool s_pair;                                     /* test: the factory paint is mixed from the pair too */
const char* s_worn;                              /* test, TM_NEWCAR_PAINT: 0..4 = everybody on this PC wears this look; 5 = the factory paint, but mixed from the real layers; @<file> = the number that stands in the file when the car is made */
bool s_swapped;                                  /* test: TM_NEWCAR and TM_NEWCAR_BOTS give a player another car behind the menus' back, his record still has the look of the one he chose */

/* ---- a look ---- */
struct Look {
    uint32_t w[4];      /* car RGBA, skin RGBA, wheels RGBA, skin << 24 | record+0x28 << 16 | number of an own design */
    void put(uint32_t a) const { for (uint32_t i = 0; i < 4; i++) vm_write32(a + 4 * i, w[i]); }
    uint64_t half(int i) const { return (uint64_t)w[2 * i] << 32 | w[2 * i + 1]; }
};
uint32_t turned(uint32_t rgba) { return rgba >> 8 | rgba << 24; }      /* RGBA -> the mixer's ARGB */
uint32_t last_word(uint32_t skin, uint32_t r28) { return skin << 24 | (r28 & 0xFFu) << 16 | (skin >= 13 ? (skin - 12) & 0x7Fu : 0); }

uint32_t rgba(float h, float s, float v)      /* as the game reckons (4EC530): H 0..360, S and V 0..100, cut to 8 bits */
{
    if (!(v > 0)) return 0xFFu;
    h = h >= 0 && h < 1e6f ? h / 60 : 0; s /= 100; v /= 100;
    const int i = (int)h; const float f = h - (float)i, p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - s * (1 - f));
    const float c[6][3] = { { v, t, p }, { q, v, p }, { p, v, t }, { p, q, v }, { t, p, v }, { v, p, q } }; uint32_t o = 0;
    for (float x : c[i % 6]) o = o << 8 | (uint32_t)((x > 1 ? 1.f : x > 0 ? x : 0.f) * 255.f);
    return o << 8 | 0xFFu;
}
void put_hsv(uint32_t a, uint32_t rgb)      /* the middle of the 8-bit step, so that cutting gives the same colour back */
{
    const float r = ((float)(rgb >> 16 & 255) + .5f) / 255, g = ((float)(rgb >> 8 & 255) + .5f) / 255, b = ((float)(rgb & 255) + .5f) / 255;
    const float hi = r > g ? r > b ? r : b : g > b ? g : b, lo = r < g ? r < b ? r : b : g < b ? g : b, d = hi - lo;
    const float h = d <= 0 ? 0 : hi == r ? (g - b) / d + (g < b ? 6.f : 0.f) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4;
    tm_float(a, h * 60); tm_float(a + 4, d / hi * 100); tm_float(a + 8, (hi > 1 ? 1.f : hi) * 100);
}
uint32_t colour(uint32_t a, uint32_t palette) { const uint32_t i = vm_read32(a); return i < OWN ? vm_read32(palette + 4 * i) : rgba(tm_float(a + 4), tm_float(a + 8), tm_float(a + 12)); }

/* ---- the records: 48 bytes as in the game's save (+0 car colour or 8 = own, +4 H S V, +0x10 skin, +0x14 skin colour, +0x18 H S V, +0x24 wheels, +0x28), 5 looks a car. The paint page reads and writes them where they lie. ---- */
/* What the players of this PC have chosen and mixed for our cars lies in saves\newcars.json, beside the game's own save. Missing or damaged = as from the factory, never an error.
 *   { "calypso new cars": 1, "925": { "chosen": [0,0,0,0], "looks": ["the 48 bytes of a record as 96 hex digits", .. five ] }, "926": .. }     A car that is not in there (1.1.2 knew three) is as from the factory. A car that is in there and not known here (a newer version's, one from outside) is kept word for word. */
constexpr uint32_t WORDS = 12; std::string s_stored, s_strangers; bool s_test;
uint32_t place(uint32_t k, uint32_t s) { return TM_NC_PAINT + k * 0xF0u + s * 0x30u; }
std::string store_path() { const char* r = getenv("PS3_GAMEDATA_ROOT"); return r && *r ? std::string(r) + "/newcars.json" : std::string(); }
bool sound(const uint32_t* w)      /* would the game take this record? */
{
    const auto in = [&](uint32_t i, float most) { float f; memcpy(&f, &w[i], 4); return f >= 0 && f <= most; };
    return w[0] <= OWN && in(1, 360) && in(2, 100) && in(3, 100) && w[4] < 13 && w[5] <= OWN && in(6, 360) && in(7, 100) && in(8, 100) && w[9] < 8 && w[10] < 8 && !w[11];
}
std::string store_text()
{
    std::string t = "{ \"calypso new cars\": 1"; char b[64];
    for (uint32_t k = 0; k < tm_newcars_n; k++) {
        if (tm_newcar(tm_newcar_type(k))->test) continue;
        snprintf(b, sizeof b, ",\n  \"%u\": { \"chosen\": [%u,%u,%u,%u], \"looks\": [", tm_newcar_type(k), s_scheme[0][k], s_scheme[1][k], s_scheme[2][k], s_scheme[3][k]); t += b;
        for (uint32_t s = 0; s < 5; s++) { t += s ? ",\n    \"" : "\n    \""; for (uint32_t i = 0; i < WORDS; i++) { snprintf(b, sizeof b, "%08x", vm_read32(place(k, s) + 4 * i)); t += b; } t += '"'; }
        t += " ] }"; }
    return t + s_strangers + "\n}\n";
}
/* The versions before this one read 8192 bytes of the file, write it anew and forget the rest: a copy as it was before this one touched it, made once. */
void keep_first(const std::string& p) { std::error_code e; const std::string copy = p + ".before_1.1.5"; if (!s_test && !std::filesystem::exists(copy, e)) std::filesystem::copy_file(p, copy, e); }
void load()
{
    const std::string p = store_path(); std::string t; if (FILE* f = p.empty() ? nullptr : fopen(p.c_str(), "rb")) { char b[8192]; for (size_t n; t.size() < 1u << 20 && (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); }
    if (t.find("\"calypso new cars\": 1") == std::string::npos) return;
    keep_first(p); int taken = 0;
    for (size_t at = 0; (at = t.find('"', at)) != std::string::npos;) {      /* "<number>": { .. } of a car we do not know */
        const size_t end = t.find('"', at + 1); if (end == std::string::npos) break;
        const std::string name = t.substr(at + 1, end - at - 1); size_t q = t.find_first_not_of(" \t\r\n", end + 1); const bool number = name.size() >= 3 && name.size() <= 4 && name.find_first_not_of("0123456789") == std::string::npos;
        if (!number || q == std::string::npos || t[q] != ':' || (q = t.find_first_not_of(" \t\r\n", q + 1)) == std::string::npos || t[q] != '{') { at = end + 1; continue; }
        const size_t close = t.find('}', q); if (close == std::string::npos) break;      /* nothing in there has braces of its own */
        const uint32_t car = tm_newcar_k((uint32_t)atoi(name.c_str())); if (car >= tm_newcars_n || tm_newcar(tm_newcar_type(car))->test) s_strangers += ",\n  " + t.substr(at, close + 1 - at);
        at = close + 1; }
    for (uint32_t k = 0; k < tm_newcars_n; k++) {
        if (tm_newcar(tm_newcar_type(k))->test) continue;
        const size_t at = t.find('"' + std::to_string(tm_newcar_type(k)) + "\": {"); if (at == std::string::npos) continue;
        unsigned c[4]; if (const char* q = strstr(t.c_str() + at, "\"chosen\": ["); q && sscanf(q + 11, "%u,%u,%u,%u", &c[0], &c[1], &c[2], &c[3]) == 4) for (int i = 0; i < 4; i++) if (c[i] < 5) s_scheme[i][k] = (uint8_t)c[i];
        size_t q = t.find("\"looks\": [", at); if (q == std::string::npos) continue;
        q += 9;
        for (uint32_t s = 0; s < 5; s++) {
            q = t.find('"', q); if (q == std::string::npos || q + 8 * WORDS + 1 >= t.size() || t[q + 8 * WORDS + 1] != '"') break;
            uint32_t w[WORDS]; bool ok = true; for (uint32_t i = 0; i < WORDS; i++) { char h[9] = {}, *e; memcpy(h, t.c_str() + q + 1 + 8 * i, 8); w[i] = (uint32_t)strtoul(h, &e, 16); ok = ok && e == h + 8; }
            if (ok && sound(w)) { taken++; for (uint32_t i = 0; i < WORDS; i++) vm_write32(place(k, s) + 4 * i, w[i]); }
            q += 8 * WORDS + 2; } }
    fprintf(stderr, "[newcars] paint: %d of %u looks from %s\n", taken, 5u * tm_newcars_n, p.c_str());
}
bool fill()
{
    for (uint32_t k = 0; k < TM_NEWCARS_MOST; k++) for (uint32_t s = 0; tm_newcar_type(k) && s < 5; s++) {
        const TmNewCarFactory& f = factory_of(k, s); const uint32_t a = place(k, s);
        vm_write32(a, OWN); put_hsv(a + 4, f.car); vm_write32(a + 0x10, s); vm_write32(a + 0x14, f.skin == TM_NEWCAR_WHITE ? 0 : OWN); put_hsv(a + 0x18, f.skin); vm_write32(a + 0x24, f.wheel); vm_write32(a + 0x28, 0); vm_write32(a + 0x2C, 0);
    }
    s_stored = store_text(); if (!s_test) { load(); s_stored = store_text(); }
    return true;
}
void ready() { static const bool filled = fill(); (void)filled; }      /* before the first look at s_scheme or a record */
uint32_t record(uint32_t k, uint32_t scheme) { ready(); return place(k, scheme % 5); }
Look look_of(uint32_t rec) { return { { colour(rec, PAL_CAR), colour(rec + 0x14, PAL_SKIN), vm_read32(PAL_WHEEL + 4 * (vm_read32(rec + 0x24) & 7)), last_word(vm_read32(rec + 0x10), vm_read32(rec + 0x28)) } }; }
Look worn(uint32_t pad, uint32_t k) { ready(); return look_of(record(k, s_scheme[pad & 3][k])); }
Look factory(uint32_t k, uint32_t scheme) { const uint32_t s = scheme % 5; const TmNewCarFactory& f = factory_of(k, s); return { { f.car << 8 | 0xFFu, f.skin << 8 | 0xFFu, vm_read32(PAL_WHEEL + 4u * f.wheel), last_word(s, 0) } }; }
void look_for_test()
{
    if (!s_worn) return;
    int n = 0; if (*s_worn != '@') n = atoi(s_worn); else if (FILE* f = fopen(s_worn + 1, "rb")) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
    s_test = true; s_pair = n == 5; for (auto& p : s_scheme) for (uint8_t& s : p) s = (uint8_t)(n > 0 && n < 5 ? n : 0);
    static int was = -1; if (n != was) { was = n; fprintf(stderr, "[newcars] paint for a test: look %d%s\n", s_pair ? 0 : (int)s_scheme[0][0], s_pair ? ", mixed" : ""); }
}
int pad_of(uint32_t player) { for (int i = 0; i < 4; i++) if (player && vm_read32(PLAYERS + 4 * (uint32_t)i) == player) return i; return -1; }

/* ---- file names ---- */
void answer(ppu_context* ctx, const char* path) { uint32_t i = 0; for (; path[i] && i < 0xFF; i++) vm_write8(PATH + i, (uint8_t)path[i]); vm_write8(PATH + i, 0); ctx->gpr[3] = PATH; }
bool as_built(ppu_context* ctx, const TmNewCar& c)      /* one of the mixer's two lists is at work (lr: who asks) and the car it is at wears skin 0 in the factory colour */
{
    const uint32_t lr = (uint32_t)ctx->lr; uint32_t e;
    if (lr > 0x000CA928u && lr < 0x000CAFDCu) e = MIXER + 40 * vm_read32(MIXER + 0x520) + 0x128;
    else if (lr > 0x000CB110u && lr < 0x000CBB40u) e = MIXER + 40 * vm_read32(MIXER + 0x14BC) + 0x568;
    else return false;      /* the paint page: always the real layers */
    return !s_pair && vm_read32(e + 4) == c.type && vm_read32(e + 8) == 0 && (vm_read32(e + 0x10) & WHITE) == factory_of(c.k, 0).car;
}
void layer(ppu_context* ctx, const TmNewCar& c, const char* which)
{
    char b[96]; const bool look = as_built(ctx, c); snprintf(b, sizeof b, "cars/%s/%s_%s.rtt", c.file, c.pre, look ? "look" : which); answer(ctx, b);
    static std::atomic<int> said; if (which[0] == 'c' && said < 60) { said++; fprintf(stderr, "[newcars] paint of %u: %s (asked at 0x%X)\n", c.type, look ? "as built" : "mixed", (uint32_t)ctx->lr); }
}

}   // namespace

/* ======== the mixer's questions ======== */
HOOK(00084A38)      /* (car, node): the node that receives the paint. The menus clear ours with node 0 when their world is loaded anew */
{
    if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) { s_target[c->k] = (uint32_t)ctx->gpr[4]; return; }
    GAME(00084A38);
}
HOOK(00084AF8) { if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) { ctx->gpr[3] = c->files ? s_target[c->k].load() : 0; return; } GAME(00084AF8); }
HOOK(00085964) { if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) { ctx->gpr[3] = c->files; return; } GAME(00085964); }      /* can it be painted? */
HOOK(00084B18) { if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) { layer(ctx, *c, "colr"); return; } GAME(00084B18); }
HOOK(00084BA0) { if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) { layer(ctx, *c, "prot"); return; } GAME(00084BA0); }
HOOK(00084E74)      /* (car, skin): 0..4 the car's own, 5..12 the packs (12 = golden: any will do), above: no file */
{
    const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3]); if (!c) { GAME(00084E74); return; }
    const uint32_t skin = (uint32_t)ctx->gpr[4]; char b[96];
    if (skin < 5) snprintf(b, sizeof b, "cars/%s/%s_%c_sk.rtt", c->file, c->pre, "auigh"[skin]);
    else if (skin < 13) snprintf(b, sizeof b, "cars/skpacks/p%u/%s.rtt", skin == 12 ? 0 : skin - 5, c->file);
    else { ctx->gpr[3] = PATH; return; }
    answer(ctx, b);
}
HOOK(0008599C)      /* (car, skin): does this player have the skin? The packs belong to the player, not to the car */
{
    if (tm_newcar((uint32_t)ctx->gpr[3]) && (int32_t)ctx->gpr[4] < 5) { ctx->gpr[3] = 1; return; }
    GAME(0008599C);
}

/* ======== what a car wears ======== */
HOOK(00085A94)      /* (car, out, look): as it comes from the factory: computer drivers, players without a record */
{
    const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3]); if (!c) { GAME(00085A94); return; }
    const Look l = factory(c->k, (uint32_t)ctx->gpr[5]); l.put((uint32_t)ctx->gpr[4]); ctx->gpr[3] = l.w[3] & 0x7Fu;
}
HOOK(00085BCC)      /* (look, car, out): as the player has it in his record */
{
    const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[4]); if (!c) { GAME(00085BCC); return; }
    const Look l = look_of(record(c->k, (uint32_t)ctx->gpr[3] & 0xFFu)); l.put((uint32_t)ctx->gpr[5]); ctx->gpr[3] = l.w[3] & 0x7Fu;
}
/* The game's save: (save, look, row) -> record; (save, player, row) -> chosen look; the same with a fourth value to set it. of_row: k of a row of ours. */
static uint32_t of_row(uint64_t row) { return tm_newcar_k(900u + ((uint32_t)row & 0xFFu)); }
HOOK(00159F94) { const uint32_t k = of_row(ctx->gpr[5]); if (k < TM_NEWCARS_MOST) { ctx->gpr[3] = record(k, (uint32_t)ctx->gpr[4] & 0xFFu); return; } GAME(00159F94); }
HOOK(00159FBC) { const uint32_t k = of_row(ctx->gpr[5]); if (k < TM_NEWCARS_MOST) { ready(); ctx->gpr[3] = s_scheme[ctx->gpr[4] & 3][k]; return; } GAME(00159FBC); }
HOOK(00159FE8) { const uint32_t k = of_row(ctx->gpr[5]); if (k < TM_NEWCARS_MOST) { ready(); s_scheme[ctx->gpr[4] & 3][k] = (uint8_t)((uint32_t)ctx->gpr[6] % 5u); return; } GAME(00159FE8); }

void tm_newcars_paint_save(void)      /* for the paint page, when a player leaves it: writes the file if a record or a choice has changed */
{
    ready(); const std::string p = store_path(), t = store_text(); if (s_test || p.empty() || t == s_stored) return;
    const std::string n = p + ".new"; FILE* f = fopen(n.c_str(), "wb"); bool ok = f && fwrite(t.data(), 1, t.size(), f) == t.size() && !fflush(f) && !_commit(_fileno(f)); if (f) ok = !fclose(f) && ok;      /* polish's write_file_safely takes this over when it is there */
    std::error_code e; if (ok) std::filesystem::rename(n, p, e);
    if (ok && !e) s_stored = t; else fprintf(stderr, "[newcars] paint: %s could not be written\n", p.c_str());
}
void tm_newcar_look(uint32_t k, uint8_t look[16])
{
    const Look l = worn(0, k < TM_NEWCARS_MOST ? k : 0);
    for (uint32_t i = 0; i < 16; i++) look[i] = (uint8_t)(l.w[i / 4] >> (24 - 8 * (i & 3)));
}
HOOK(002B8168)      /* (player, car): the menus set the car of a player. For a car without a paint page the game leaves the colours of the car before in his record: ours get their own */
{
    const uint32_t player = (uint32_t)ctx->gpr[3];
    const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[4]);
    if (const int pad = c ? pad_of(player) : -1; pad >= 0) worn((uint32_t)pad, c->k).put(player + 0x128u);
    GAME(002B8168);
}
static void set_look(ppu_context* ctx)      /* call of 2B8214(player, car, colours, colours) with a car chosen in the respawn menu */
{
    const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[4]); if (!c) return;
    const int pad = pad_of((uint32_t)ctx->gpr[3]); const Look l = worn(pad < 0 ? 0 : (uint32_t)pad, c->k); ctx->gpr[5] = l.half(0); ctx->gpr[6] = l.half(1);
}
void tm_newcars_look_46E6A0(ppu_context* ctx) { set_look(ctx); }
void tm_newcars_look_46EC6C(ppu_context* ctx) { set_look(ctx); }
HOOK(0026CF3C)      /* (net, player, row, mode): the message with my car and look. For rows over 24 the game would take its colours from behind its tables */
{
    const uint32_t net = (uint32_t)ctx->gpr[3], k = of_row(ctx->gpr[5]), mode = (uint32_t)ctx->gpr[6] & 0xFFu; uint64_t asked[5]; for (int i = 0; i < 5; i++) asked[i] = ctx->gpr[3 + i];
    GAME(0026CF3C);
    if (k < TM_NEWCARS_MOST && mode == 1 && (uint32_t)ctx->gpr[3] == 1) worn(0, k).put(vm_read32(net + 0x63548u) - 0x14u + 4u);
    if (const uint64_t said = ctx->gpr[3]; (uint32_t)said && tm_designs_on()) { for (int i = 0; i < 5; i++) ctx->gpr[3 + i] = asked[i]; tm_design_request(ctx); ctx->gpr[3] = said; }      /* then the paint shop's: the words of a design (tm_designs_car.cpp) */
}
HOOK(002B82E0) { GAME(002B82E0); }      /* (player, car): number of the own design he wears; 0 for ours: the paint shop's place */

/* ======== the match ======== */
void tm_newcars_target(ppu_context* ctx) { if (const TmNewCar* c = tm_newcar_body((uint32_t)ctx->gpr[30])) ctx->gpr[3] = c->type; }      /* 63C88: a car notes its node, under the number in its file: ours under their own */
void tm_newcars_paint(ppu_context* ctx)      /* 60278: its paint is ordered: r4 car, r5 skin, r8 r9 colours, r31 vehicle, u32[r30 + 0x130] the rims */
{
    const TmNewCar* c = tm_newcar_of((uint32_t)ctx->gpr[31]); if (!c) return;
    ctx->gpr[4] = c->files ? c->type : c->lender; if (c->files && !s_swapped) return;
    look_for_test();
    Look l; if (c->files) l = worn(0, c->k); else { Frame f(ctx); const uint32_t a = f.local(0); f.call(0x00085A94u, c->lender, a, 0); for (uint32_t i = 0; i < 4; i++) l.w[i] = vm_read32(a + 4 * i); }
    const uint32_t rims = TM_NC_RIMS + 4 * c->k; vm_write32(rims, l.w[2]);
    ctx->gpr[5] = l.w[3] >> 24; ctx->gpr[8] = turned(l.w[0]); ctx->gpr[9] = turned(l.w[1]); ctx->gpr[30] = rims - 0x130u;
}

/* ======== the menus ======== */
void tm_newcars_menu_target(ppu_context* ctx) { if (const uint32_t t = tm_newcar_type(tm_show_car((uint32_t)ctx->gpr[3] - 900u))) ctx->gpr[3] = t; }      /* 3D4FD4: the menu models have the number of their place there */
/* The mixer's list of orders for the menus has 25 places, then its own numbers begin (+0x500), and it is only emptied when the menus' world is made: 17 of the game's cars and ours, more when something is painted anew while it works.
 * What finds no room waits here until it is through, then the list begins anew. */
void func_000CA320_lifted(ppu_context* ctx); void func_000CA320(ppu_context* ctx) { func_000CA320_lifted(ctx); for (uint32_t i = 0; i < TM_ROWS; i++) vm_write8(READY + i, 0); }      /* it begins anew, in the menus .. */
void func_000CBB40_lifted(ppu_context* ctx); void func_000CBB40(ppu_context* ctx) { func_000CBB40_lifted(ctx); for (uint32_t i = 0; i < TM_ROWS; i++) vm_write8(READY + i, 0); }      /* .. and in a match */
constexpr uint32_t JOBS = 24; static uint8_t s_later[TM_NEWCARS_MOST];      /* the pad + 1 */
void tm_newcars_menu_paints(ppu_context* ctx)
{
    static const uint8_t none[TM_NEWCARS_MOST] = {}; if (!memcmp(s_later, none, sizeof none) || vm_read32(MIXER + 0x110) || vm_read32(MIXER + 0x528) != 1u) return;
    for (uint32_t o : { 0x51Cu, 0x520u, 0x524u, 0x528u }) vm_write32(MIXER + o, 0);
    Frame f(ctx); for (uint32_t k = 0; k < tm_newcars_n && vm_read32(MIXER + 0x51C) < JOBS; k++) if (const uint8_t pad = s_later[k]) { s_later[k] = 0; f.call(0x003D354Cu, tm_newcar_type(k) - 900u, pad - 1u); }
    if (vm_read32(MIXER + 0x51C)) f.call(0x000CA8C8u, MIXER); else vm_write32(MIXER + 0x528, 1);
}
/* The mixer's list: 40 bytes an order, +4 the car; +0x51C how many, +0x520 the one it works on, +0x528 = 1 when it has gone home (what comes then is never looked at: s_later wakes it again). */
void tm_newcars_menu_order(ppu_context* ctx, uint32_t k, uint32_t pad)
{
    const uint32_t row = tm_newcar_type(k) - 900u, before = vm_read32(MIXER + 0x51C); if (vm_read32(MIXER + 0x528) == 1u || before >= JOBS) { s_later[k] = (uint8_t)((pad & 3u) + 1u); vm_write8(READY + row, 0); return; }
    { Frame f(ctx); f.call(0x003D354Cu, row, pad); }
    const uint32_t first = vm_read32(MIXER + 0x520) + 1u; if (vm_read32(MIXER + 0x51C) != before + 1u) return;
    for (uint32_t i = before; i > first; i--) for (uint32_t w = 0; w < 0x28u; w += 4) { const uint32_t a = MIXER + 0x128u + 0x28u * i + w, v = vm_read32(a); vm_write32(a, vm_read32(a - 0x28u)); vm_write32(a - 0x28u, v); }      /* somebody looks at him: not behind the seventeen of the game */
}
bool tm_newcars_menu_forget(uint32_t k)
{
    const uint32_t type = tm_newcar_type(k); if (vm_read32(MIXER + 0x528) != 1u) {
        uint32_t n = vm_read32(MIXER + 0x51C); const uint32_t at = vm_read32(MIXER + 0x520);
        for (uint32_t i = at + 1u; i < n; i++) if (vm_read32(MIXER + 0x12Cu + 0x28u * i) == type) { for (uint32_t w = 0x28u * i; w < 0x28u * (n - 1u); w += 4) vm_write32(MIXER + 0x128u + w, vm_read32(MIXER + 0x150u + w)); n--; i--; }
        vm_write32(MIXER + 0x51C, n); if (at < n && vm_read32(MIXER + 0x12Cu + 0x28u * at) == type) return false; }
    s_later[k] = 0; s_target[k] = 0; return true;
}
bool tm_newcars_menu_paint(ppu_context* ctx)      /* 3D354C (row, player): a menu car gets its paint. The function is in tm_designs_car.cpp */
{
    const uint32_t row = (uint32_t)ctx->gpr[3], k = tm_newcar_k(900u + row); if (k >= TM_NEWCARS_MOST) return false;
    const uint32_t object = tm_newcar_show(k) != ~0u ? vm_read32(MENU_OBJECT + 4 * tm_newcar_show(k)) : 0, node = object && tm_newcar_there(900u + row) ? s_target[k].load() : 0;
    tm_show_pad(k, (uint32_t)ctx->gpr[4]);
    if (!node || vm_read8(node) != 6 || vm_read16(node + 4) != 78) { vm_write8(READY + row, tm_show_waits(k) ? 0 : 1); return true; }      /* no model there (6, 78: what 3D4F70 takes for the paint; the memory of a node from before may be something else by now): nothing to wait for, or his model is still on its way and brings the order itself */
    if (vm_read32(MIXER + 0x51C) >= JOBS) { s_later[k] = (uint8_t)((ctx->gpr[4] & 3u) + 1u); vm_write8(READY + row, 0); return true; }
    const Look l = worn((uint32_t)ctx->gpr[4], k); const uint32_t skin = l.w[3] >> 24; const bool plain = skin >= 5 && skin < 13 && !vm_read8(0x00F3AB13u + skin);      /* packs whose picture takes no colour */
    vm_write8(READY + row, 0);
    if (object) {
        for (uint32_t i = 0; i < 3; i++) vm_write8(object + 0x6C + i, (uint8_t)(l.w[2] >> (24 - 8 * i)));
        const uint8_t b = vm_read8(object + 0xF); vm_write8(object + 0xF, (uint8_t)(skin == 12 ? b | 0x10 : b & ~0x10));      /* golden */
    }
    Frame f(ctx); f.c->gpr[9] = plain ? ~0u : turned(l.w[1]); f.call(0x000CA7F0u, MIXER, 900u + row, skin < 13 ? skin : 0, node, 1, plain ? ~0u : turned(l.w[0]));
    return true;
}

/* ======== the paint page (not open to ours yet): the names it shows ======== */
HOOK(00084CC8)      /* (car, skin) */
{
    if (const TmNewCar* c = tm_newcar((uint32_t)ctx->gpr[3])) {
        const uint32_t skin = (uint32_t)ctx->gpr[4];
        if (skin < 2) { uint32_t t; { Frame f(ctx); t = tm_text(f, "notrans", SKIN_NAMES + 2 * (c->type - 900u) + skin); } ctx->gpr[3] = t; return; }
        ctx->gpr[3] = 900;
    }
    GAME(00084CC8);
}
HOOK(00084D48) { if (tm_newcar((uint32_t)ctx->gpr[3])) ctx->gpr[3] = 900; GAME(00084D48); }      /* the colours have the same names for every car */
HOOK(00084DAC) { if (tm_newcar((uint32_t)ctx->gpr[3])) ctx->gpr[3] = 900; GAME(00084DAC); }
HOOK(00084E10) { if (tm_newcar((uint32_t)ctx->gpr[3])) ctx->gpr[3] = 900; GAME(00084E10); }

void tm_newcars_paint_start(void)
{
    for (uint32_t k = 0; k < TM_NEWCARS_MOST; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k))) for (uint32_t i = 0; i < 2; i++) tm_text_add("notrans", SKIN_NAMES + 2 * (c->type - 900u) + i, c->entry->paints[i]);
    s_swapped = tm_test_env("TM_NEWCAR") || tm_test_env("TM_NEWCAR_BOTS");
    s_worn = getenv("TM_NEWCAR_PAINT"); look_for_test();
}

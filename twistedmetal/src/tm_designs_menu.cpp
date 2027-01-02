// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The paint of a car, chosen inside the game: its five factory paints, then the player's own designs (tm_designs.h), then the ready coats of colour shift and pearl (tm_designs_coats.cpp), in one ring.
 *
 * On all seven pages that show a car L2 / R2 go to the paint before / after this one, and a line of text says its name. SELECT VEHICLE has the row PAINT for
 * it, between faction and button. CUSTOM PAINT SHOP has the row DESIGN under PAINT SCHEME as soon as there is a design or a coat, and is one line higher then
 * (tm_designs_film.cpp); while a design is on, the four rows of colours below it are off. A name that is too long for its place is drawn narrower.
 * A film without the clips for that (a mod's own ui.gfx) has no rows and no line; L2 / R2 work all the same.
 * BCUS98106 1.06. Pages, lists, wheels, the film's clips: our notes.
 */
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include "tm_designs.h"
#include "tm_designs_film.h"
#include "tm_designs_on.h"
#include "tm_guest.h"
#include "tm_honors.h"
#include "tm_newcars.h"

extern "C" {
void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
int cellPad_prompt_kind(void); int cellPad_port_kind(uint32_t port); int cellPad_keyboard_player(int on); int cellPad_key_for(uint16_t button, int driving); const char* cellPad_key_name(int key); const char* cellPad_pad_name_for(uint16_t button, int driving);
}

namespace {
enum : uint32_t { VEHICLE = 0x00D07618u, SPLIT = 0x00D07718u, NET = 0x00D08028u, STORY = 0x00D05140u, COOP = 0x00D051C0u, ROOM = 0x00D06098u, MATCH = 0x00D06910u };      /* the seven pages, by their vtables */
enum : uint32_t { L2 = 2, R2 = 5, TRIANGLE = 9 };      /* as a page names its buttons */
constexpr uint32_t FRONT_END = 0x00F52408u, SOUND = 0x00F58BBCu, RECORDS = 0x01695300u, ONLINE = 0x0156CF24u, TELL = 0x015D21D0u;      /* TELL: a pad's record goes to the others again */
constexpr uint32_t PROFILE = 0x011F83B8u, HAS_PAINTS = TM_ROW_PAINTS, PAINTER = 0x00FD6E50u, READY = TM_ROW_READY, PAINTED = 0x00FD7378u;
constexpr uint32_t EMPTY = 0x00CD30A8u, PAINT_CLIP = TM_DESIGN_TEXT_MENU, DESIGN_LABEL = TM_DESIGN_TEXT_MENU + 0x40u, MATCH_LINE = TM_DESIGN_TEXT_MENU + 0x80u;      /* texts that a page's items keep pointing at; MATCH_LINE: 0x80 bytes a pad */
constexpr uint32_t CARS = 25u;      /* 900 .. 924 have a row in the game's tables, the new cars have none, nor a use for it (916, 906) */
bool its_own(uint32_t veh) { return veh - 900u < CARS && !tm_newcar(veh); }

uint32_t put8(uint32_t at, const std::string& s) { for (uint32_t i = 0; i <= s.size(); i++) vm_write8(at + i, (uint8_t)s.c_str()[i]); return at; }
uint32_t put16(uint32_t at, const std::u16string& s) { for (uint32_t i = 0; i <= s.size(); i++) vm_write16(at + 2u * i, (uint16_t)s.c_str()[i]); return at; }
std::u16string get16(uint32_t at) { std::u16string s; for (uint16_t c; at && s.size() < 60u && (c = vm_read16(at)) != 0; at += 2u) s += (char16_t)c; return s; }
std::u16string wide(const char* s) { std::u16string w; while (*s) w += (char16_t)(uint8_t)*s++; return w; }
int place(uint32_t wheel) { return (int8_t)vm_read8(wheel + 0x30u); }      /* which entry a list or a wheel stands on */
uint32_t item(Frame& f, uint32_t group, uint32_t i) { return f.call(0x005D8C24u, group, i); }      /* group: a row, or a list + 4 */
uint32_t own_call(Frame& f, uint32_t object, uint32_t at) { return f.call(vm_read32(vm_read32(vm_read32(object) + at)), object); }
uint32_t words(Frame& f, uint32_t id) { return f.call(0x0035AE68u, 0x00CFABA0u, id); }      /* the game's text in the player's language */

/* A page's Flash film. Names are those inside the page's clip. */
struct Film : Frame {
    uint32_t movie; std::string page;
    Film(ppu_context* ctx, uint32_t p, const char* clip = "") : Frame(ctx), movie(vm_read32(p + 0x58u)), page(clip) { if (page.empty()) for (uint32_t a = p + 0x5Du; vm_read8(a) && page.size() < 40u; a++) page += (char)vm_read8(a); }
    uint32_t path(const std::string& name) { return put8(local(0x60u), page + "." + name); }
    uint32_t code(uint32_t at) const { return vm_read32(vm_read32(vm_read32(movie) + at)); }
    uint32_t value(uint32_t at, uint32_t type, uint64_t is) { vm_write32(at, 0); vm_write32(at + 4u, type); vm_write64(at + 8u, is); return at; }
    uint32_t value(uint32_t at, bool b) { return value(at, 2u, (uint64_t)b << 56); }
    uint32_t value(uint32_t at, double d) { uint64_t u; memcpy(&u, &d, 8); return value(at, 3u, u); }
    uint32_t value(uint32_t at, const char* s) { return value(at, 4u, (uint64_t)put8(local(0xE0u), s) << 32); }
    uint32_t value(uint32_t at, const std::u16string& s) { return value(at, 5u, (uint64_t)put16(local(0xE0u), s) << 32); }
    bool get(const std::string& name, double& d)
    {
        const uint32_t v = local(0); if (!movie) return false; value(v, 0u, 0ull);
        if (!(call(code(0x44u), movie, v, path(name)) & 0xFFu) || (vm_read32(v + 4u) & 0x3Fu) != 3u) return false;
        const uint64_t u = vm_read64(v + 8u); memcpy(&d, &u, 8); return true;
    }
    template <class T> void set(const std::string& name, const T& to) { if (movie) { const uint32_t v = value(local(0x10u), to); call(code(0x40u), movie, path(name), v, 1); } }
    template <class... T> void run(const std::string& name, const T&... a)
    {
        if (!movie) return;
        uint32_t at = local(0x20u); ((value(at, a), at += 16u), ...); const uint32_t r = value(local(0), 0u, 0ull); call(code(0x58u), movie, path(name), r, local(0x20u), (uint32_t)sizeof...(a));
    }
};

/* A text that is wider than its place is drawn narrower, and half as much lower, about its own middle line. room: in the units of its field, which cuts off what does not fit into it, so it gets
 * as wide as its text first, and goes on in no second line; middle: the text stands in the middle of its place and stays there. Says how much of its width it keeps, 1 = all. */
double fit(Film& f, const std::string& field, double room, bool middle)
{
    double text; f.set(field + ".wordWrap", false); f.set(field + ".autoSize", middle ? "center" : "left"); if (!f.get(field + ".textWidth", text) || text < 1.0) return 1.0;
    const double k = text + 4.0 > room ? room / (text + 4.0) : 1.0;
    const auto scale = [&](const char* how, const char* size, const char* at, double to, bool stays) { double x = 0, was = 0, is = 0; const bool there = stays && f.get(field + at, x) && f.get(field + size, was); f.set(field + how, to); if (there && f.get(field + size, is) && is != was) f.set(field + at, x + (was - is) / 2); };
    scale("._xscale", "._width", "._x", 100.0 * k, middle); scale("._yscale", "._height", "._y", 50.0 + 50.0 * k, true); return k;
}

/* ---- the ring ------------------------------------------------------------------------------------------------------------------------------ */
struct Paint { int design; uint32_t scheme; bool operator==(const Paint&) const = default; };      /* scheme: the factory paint, beneath a design too */

bool has_paints(uint32_t veh) { return its_own(veh) && vm_read8(HAS_PAINTS + veh - 900u); }
bool can_wear(Frame& f, uint32_t veh) { return its_own(veh) ? f.call(0x00084AF8u, veh) != 0 : tm_newcar_there(veh); }
uint32_t taste(uint32_t pad, uint32_t veh) { return pad && !tm_design_chose((int)pad, veh) ? 0u : pad; }      /* a guest who has chosen nothing for this car has the first player's factory paint, as in a match */
uint32_t scheme(Frame& f, uint32_t pad, uint32_t veh) { const uint32_t s = f.call(0x00159FBCu, PROFILE, pad, veh - 900u) & 0xFFu; return s < 5u ? s : 0u; }
Paint paint_of(Frame& f, uint32_t pad, uint32_t veh) { return { tm_design_for((int)pad, veh), has_paints(veh) ? scheme(f, taste(pad, veh), veh) : 0u }; }
int design_beside(uint32_t veh, int n, int step) { TmDesign d; for (int i = 0; i < 1000; i++) if (!(n = tm_design_next(veh, n, step)) || tm_design_get(n, &d)) return n; return 0; }
Paint beside(uint32_t veh, const Paint& p, int step)
{
    const uint32_t last = has_paints(veh) ? 4u : 0u;
    if (!p.design && (step > 0 ? p.scheme < last : p.scheme > 0u)) return { 0, p.scheme + (uint32_t)step };
    const int d = design_beside(veh, p.design, step); return d ? Paint{ d, p.scheme } : Paint{ 0, step > 0 ? 0u : last };
}
std::u16string name_of(Frame& f, uint32_t veh, const Paint& p)
{
    TmDesign d; if (p.design && tm_design_get(p.design, &d)) return wide(d.name);
    std::u16string s;
    if (has_paints(veh)) { const uint32_t skin = vm_read32(f.call(0x00159F94u, PROFILE, p.scheme, veh - 900u) + 0x10u); s += (char16_t)(u'1' + p.scheme); if (skin < 13u) s += u' ' + get16(f.call(0x00084CC8u, veh, skin)); }
    else s = get16(words(f, 0x2EF6u));      /* Stock */
    for (char16_t& c : s) if ((c >= u'a' && c <= u'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) c = (char16_t)(c - 0x20);
    return s;
}
/* What he presses for L2 / R2, as the other texts call it (tm_prompts.cpp) */
std::u16string key(bool next, uint32_t pad)
{
    const uint16_t b = next ? 1u << 9 : 1u << 8; int kind = cellPad_prompt_kind(); if (cellPad_keyboard_player(-1) && kind == cellPad_port_kind(1)) kind = cellPad_port_kind(pad);      /* keyboard and controllers are players of their own: each has his (tm_names in tm_page_draw.cpp) */
    const char* n = kind == 1 ? cellPad_pad_name_for(b, 0) : kind == 4 ? (next ? "ZR" : "ZL") : kind ? (next ? "R2" : "L2") : cellPad_key_name(cellPad_key_for(b, 0));
    return *n ? u"[" + wide(n) + u"]" : std::u16string();
}
std::u16string aura_key(uint32_t pad)      /* the same for triangle */
{
    const uint16_t b = 1u << 12; int kind = cellPad_prompt_kind(); if (cellPad_keyboard_player(-1) && kind == cellPad_port_kind(1)) kind = cellPad_port_kind(pad);
    const char* n = kind == 1 ? cellPad_pad_name_for(b, 0) : kind == 4 ? "X" : kind ? "TRIANGLE" : cellPad_key_name(cellPad_key_for(b, 0)); return *n ? u"[" + wide(n) + u"]" : std::u16string();
}

/* ---- onto the car ---------------------------------------------------------------------------------------------------------------------------
 * A design is a mark in the car's picture (tm_designs_car.cpp), a factory paint is mixed into the picture by a job of the game's. There is one picture a type of
 * car: two pads with the same car see what was chosen last, and a design stays when the other pad only comes by with a factory paint. */
struct Shown { uint32_t page, car, beat; bool put_on; } s_shown[4]; uint32_t s_beat;      /* what the page of each pad shows, and when it was seen last */
uint8_t s_mix[CARS], s_holds[CARS];      /* the pad (+ 1) whose factory paint the picture has to get; the scheme (+ 1) it holds, 0: the first player's, which the game mixes at the start */

uint32_t pad_of(Frame& f, uint32_t page) { const uint32_t p = own_call(f, page, 0x60u); return p < 4u ? p : 0u; }
/* The car a page shows, 0 = none just now. free: he has not taken it yet */
uint32_t car_of(uint32_t page, uint32_t pad, bool& free)
{
    const auto on = [&](uint32_t at) { const uint32_t w = vm_read32(page + at), veh = w ? 900u + (uint32_t)place(w) : 0u; return veh - 900u < TM_DESIGN_CARS ? veh : 0u; }; free = true;
    switch (vm_read32(page)) {
    case VEHICLE: return on(0x90u);
    case SPLIT: free = !vm_read8(page + 0x168u); return on(0x11Cu);
    case NET: free = !vm_read8(page + 0x1A0u); return on(0x100u);
    case STORY: {      /* steps 0 to 2: the wheel holds the car of this step; behind them it holds the sidearm, and the page shows the last car chosen. An event without a garage (5A6E0) goes from the first step to the fourth */
        if (vm_read8(page + 0xCDu) < 3u) return on(0xC4u);
        const uint32_t e = 0x00F37884u + 79u * (uint32_t)(int16_t)vm_read16(page + 0xDAu), veh = 900u + vm_read16(page + (vm_read8(e) != 4u && !vm_read8(e + 1u) ? 0xD0u : 0xD4u)); return veh - 900u < TM_DESIGN_CARS ? veh : 0u; }
    case COOP: return vm_read8(page + 0xC1u) < 2u ? on(0xB8u) : s_shown[pad].page == page ? s_shown[pad].car : 0u;      /* the wheel holds the sidearm then */
    case ROOM: return place(vm_read32(page + 0x1F8u) + 0x1Au) == 2 ? on(0x810u) : 0u;      /* its row of tabs stands on VEHICLE */
    case MATCH: free = !vm_read8(page + 0x128u); return on(0xF0u); }
    free = false; return 0;
}
void show(Frame& f, uint32_t pad, uint32_t veh, bool chosen)
{
    const Paint p = paint_of(f, pad, veh); const uint32_t i = veh - 900u;
    if (!chosen && !p.design) for (uint32_t o = 0; o < 4u; o++) if (o != pad && s_shown[o].car == veh && s_beat - s_shown[o].beat < 8u && tm_design_for((int)o, veh)) return;
    if (has_paints(veh) && vm_read32(FRONT_END)) s_mix[i] = !p.design && p.scheme != (s_holds[i] ? s_holds[i] - 1u : scheme(f, 0, veh)) ? (uint8_t)(taste(pad, veh) + 1u) : 0;
    s_shown[pad].put_on = true;
}
/* Once a frame. The job has one list of cars, which is not to be touched while it runs. */
void carry_out(ppu_context* ctx)
{
    Frame f(ctx); bool any = false;
    if (vm_read32(FRONT_END) && !vm_read32(PAINTER + 0x110u)) for (uint32_t i = 0; i < CARS; i++) if (s_mix[i]) {
        const uint32_t pad = s_mix[i] - 1u; s_mix[i] = 0; s_holds[i] = (uint8_t)(scheme(f, pad, 900u + i) + 1u);
        if (!any) for (uint32_t o : { 0x51Cu, 0x520u, 0x524u, 0x528u }) vm_write32(PAINTER + o, 0);
        any = true; vm_write8(READY + i, 0); f.call(0x003D354Cu, i, pad); }
    if (any) f.call(0x000CA8C8u, PAINTER);
    for (uint32_t pad = 0; pad < 4u; pad++) if (s_shown[pad].put_on && tm_design_put_on(ctx, (int)pad, s_shown[pad].car)) s_shown[pad].put_on = false;
}
/* The paint before (-1) or after (1) this one */
void change(ppu_context* ctx, uint32_t page, int step, bool sound)
{
    Frame f(ctx); const uint32_t pad = pad_of(f, page); bool free; const uint32_t veh = car_of(page, pad, free); if (!veh || !free || !can_wear(f, veh)) return;
    const Paint was = paint_of(f, pad, veh), p = beside(veh, was, step); if (p == was) return;
    if (!p.design && has_paints(veh)) { uint8_t& holds = s_holds[veh - 900u]; if (!holds) holds = (uint8_t)(scheme(f, 0, veh) + 1u); f.call(0x00159FE8u, PROFILE, pad, veh - 900u, p.scheme); }
    tm_design_choose((int)pad, veh, p.design); s_shown[pad].car = veh; show(f, pad, veh, true);
    const uint32_t r = vm_read32(RECORDS + 4u * pad);
    if (!p.design && has_paints(veh) && !vm_read32(FRONT_END) && r && vm_read32(r + 0x124u) == veh) {      /* in a match: his next car of this type gets the look that stands in his record, and the page only writes another type into it */
        const uint32_t w = f.local(0); f.call(0x00085BCCu, p.scheme, veh, w);
        ctx->gpr[3] = r; ctx->gpr[4] = veh; ctx->gpr[5] = vm_read64(w); ctx->gpr[6] = vm_read64(w + 8u); ppu_lookup_function(0x002B8214u)(ctx); drain(ctx);
        if ((int32_t)vm_read32(ONLINE) > 0) vm_write32(TELL + 4u * pad, vm_read32(TELL + 4u * pad) | 1u); }
    if (const uint32_t o = sound ? vm_read32(SOUND) : 0u) own_call(f, o, 0x10u);
    std::string said; for (char16_t c : name_of(f, veh, p)) said += c < 0x80 ? (char)c : '?'; fprintf(stderr, "[design] menu: pad %u, car %u: %s\n", pad, veh, said.c_str());
}

/* ---- its name ------------------------------------------------------------------------------------------------------------------------------- */
struct { uint32_t page; double alpha; std::u16string text; } s_line[4];
/* The line under the car. The film has one that the game never uses, for a car's price (20 pictures, the last one is the whole line); the pages of online play get the
 * copy of a row. Neither fades with its page by itself: it follows a neighbour that does. */
void line(ppu_context* ctx, uint32_t page, uint32_t kind, uint32_t pad, const std::u16string& says, const std::u16string& name)
{
    Film f(ctx, page, kind == ROOM ? "_pane_carsel" : ""); auto& s = s_line[pad]; if (!f.movie) return;
    const std::string n = kind == ROOM || kind == STORY ? "" : std::to_string(own_call(f, page, 0x50u) & 3u), like = kind == STORY ? "Title" : "sidearm_names" + n; const bool copy = kind == NET || kind == ROOM; const std::string clip = (copy ? "paint_name" : "carPrice") + n;
    static const double STORY_AT[2] = { 361.0, 285.0 };      /* over the plate that says what is chosen here: where the film has it, the names of the cars chosen so far appear one below the other */
    double is; if (s.page != page) s = { page, -1.0, {} };
    if (copy && !f.get(clip + "._y", is)) {
        static const double TWO[2][2] = { { 387.8, -46.0 }, { 387.8, 262.0 } }, FOUR[4][2] = { { 28.0, -92.0 }, { 608.0, -92.0 }, { 28.0, 218.0 }, { 608.0, 218.0 } }, CAR[2] = { 70.0, 462.7 };
        const uint32_t i = n.empty() ? 0u : (uint32_t)(n[0] - '0'); const double* at = kind == ROOM ? CAR : f.page.back() == '2' ? TWO[i & 1u] : FOUR[i];
        f.run(like + ".duplicateMovieClip", clip.c_str(), 600.0 + i); f.set(clip + "._x", at[0]); f.set(clip + "._y", at[1]); s = { page, -1.0, {} }; if (!f.get(clip + "._y", is)) return; }
    if (!copy) { if (!f.get(clip + "._currentframe", is)) return; if (is != 20.0) { f.run(clip + ".gotoAndStop", 20.0); s = { page, -1.0, {} }; }
        if (kind == STORY && f.get(clip + "._x", is) && is != STORY_AT[0]) { f.set(clip + "._x", STORY_AT[0]); f.set(clip + "._y", STORY_AT[1]); } }
    if (says.empty()) is = 0.0; else if (kind == ROOM) is = 100.0; else if (!f.get(like + "._alpha", is)) return;
    if (is != s.alpha) f.set(clip + "._alpha", s.alpha = is);
    if (says != s.text) {      /* no wider than the plate behind it. A long name in a small place: without the keys, which stand beside every other paint */
        const std::string field = clip + (copy ? ".Text" : ".text") + ".DynText"; const double room = copy ? 200.0 : 480.0; f.set(field + ".text", s.text = says);
        if (fit(f, field, room, true) < 0.6 && !name.empty() && name != says) { f.set(field + ".text", name); fit(f, field, room, true); } }
}
/* GHOST AURA: ON, for whoever the server gave one (tm_honors.h): a line of its own below the paint's, a copy of the same clip, in letters that glow by themselves. */
struct { uint32_t page; std::u16string text; double alpha; } s_aura[4]; constexpr double AURA_LOWER = 48.0;      /* as high as the plate behind it */
void aura_line(ppu_context* ctx, uint32_t page, uint32_t kind, uint32_t pad, const std::u16string& says)
{
    auto& s = s_aura[pad]; if (says.empty() && s.page != page) return; Film f(ctx, page, kind == ROOM ? "_pane_carsel" : ""); if (!f.movie) return;
    const std::string n = kind == ROOM || kind == STORY || kind == VEHICLE ? "" : std::to_string(own_call(f, page, 0x50u) & 3u); const bool copy = kind == NET || kind == ROOM || kind == VEHICLE; const std::string like = (copy ? "paint_name" : "carPrice") + n, clip = "aura_name" + n, field = clip + (copy ? ".Text" : ".text");
    double x, y, is; if (!f.get(clip + "._y", is)) {
        if (!f.get(like + "._x", x) || !f.get(like + "._y", y)) return; f.run(like + ".duplicateMovieClip", clip.c_str(), 620.0 + pad); if (!f.get(clip + "._y", is)) return;
        f.set(clip + "._x", x); f.set(clip + "._y", kind == ROOM ? y - AURA_LOWER : y + AURA_LOWER);      /* in the room the buttons stand below */
        if (!copy) f.run(clip + ".gotoAndStop", 20.0); s = { page, {}, -1.0 }; }
    if (s.page != page) s = { page, {}, -1.0 };
    is = 100.0; if (says.empty()) is = 0.0; else if (kind != ROOM) f.get((kind == STORY ? "Title" : kind == VEHICLE ? "sidearm_names" : "sidearm_names" + n) + "._alpha", is);
    if (is != s.alpha) f.set(clip + "._alpha", s.alpha = is);
    if (says != s.text) { f.set(field + ".DynText.text", s.text = says); fit(f, field + ".DynText", copy ? 200.0 : 480.0, true); }
    static const TmHonor GLOWS = { 0, 9, 3, { { 0xE4, 0xFF, 0xF0 }, { 0x7F, 0xE8, 0xB4 }, { 0x1E, 0x8C, 0x5A } } }; if (!says.empty()) tm_honors_mark(ctx, f.movie, (f.page + "." + field).c_str(), &GLOWS);
}
/* Triangle: on or off for the car on the page. 009B3108 is an empty function of the title which only the tables of its pages name (button +0x3C): all seven pages have given it to nobody. */
void (*s_empty)(ppu_context*);
void aura_button(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3];
    if (vm_read32(page + 0x3Cu) == TRIANGLE && tm_honors_have()) {
        Frame f(ctx); const uint32_t pad = pad_of(f, page); bool free; const uint32_t veh = car_of(page, pad, free);
        if (!pad && veh && free && can_wear(f, veh)) { tm_honors_wear(veh, !tm_honors_wears(veh)); if (const uint32_t o = vm_read32(SOUND)) own_call(f, o, 0x10u); } }
    if (s_empty) { s_empty(ctx); drain(ctx); }
}
/* The page of a match has no film. Its line over the car's name says the paint's instead of VEHICLE SELECT, if there is something to choose. */
void match_line(Frame& f, uint32_t page, uint32_t pad, const std::u16string& says)
{
    const uint32_t t = vm_read32(page + 0xE4u), ours = MATCH_LINE + 0x80u * pad; if (!t || (says.empty() ? vm_read32(t + 0x24u) != ours : vm_read32(t + 0x24u) == ours && get16(ours) == says)) return;
    vm_write32(t + 0x24u, says.empty() ? words(f, 0x202u) : put16(ours, says)); vm_write32(t + 0x1Cu, 0); vm_write16(t + 0x20u, 0xFFFFu);
}
void row(ppu_context* ctx, uint32_t page, bool wears, const std::u16string& says);
/* After each update of a page with a car */
void follow(ppu_context* ctx, uint32_t page)
{
    Frame f(ctx); const uint32_t kind = vm_read32(page), pad = pad_of(f, page); bool free; const uint32_t veh = car_of(page, pad, free); const bool wears = veh && can_wear(f, veh); auto& s = s_shown[pad]; s_beat++;
    const bool other = s.page != page || s.car != veh; s.page = page; s.car = veh; s.beat = s_beat; if (other) { s.put_on = false; if (wears) show(f, pad, veh, false); }
    carry_out(ctx);
    std::u16string says, name; if (wears) { const Paint p = paint_of(f, pad, veh); says = name = name_of(f, veh, p); if (kind == VEHICLE) {} else if (free && !(beside(veh, p, 1) == p)) says = key(false, pad) + u"  " + says + u"  " + key(true, pad); else if (kind == MATCH) says.clear(); }
    if (kind == VEHICLE) row(ctx, page, wears, says); else if (kind != MATCH) line(ctx, page, kind, pad, says, name);
    std::u16string aura; if (!pad && wears && free && tm_honors_have()) aura = aura_key(pad) + u"  GHOST AURA: " + (tm_honors_wears(veh) ? u"ON" : u"OFF");
    if (kind != MATCH) aura_line(ctx, page, kind, pad, aura); else match_line(f, page, pad, says.empty() || aura.empty() ? says + aura : says + u"     " + aura);
    tm_honors_page(ctx, page, pad, wears ? veh : 0u);
}

/* LOADING CUSTOM PAINT. The two pages with that text (the story's and challenge's, SELECT VEHICLE) show it while the car on the page has no paint yet, and also while the mixer works on any other
 * car. The game painted its seventeen once, when the menus opened. Ours are read and painted while he goes through the cars, always the next ones in advance, so the text stood over every car for a
 * sixth of a second although that car was finished (until 1.1.8). Now it comes only when the car he looks at has had no paint for a second. Both flags are looked at by the two updates for
 * nothing but this text (listing 3FD50C, 49C8E4), and nothing they call begins or ends the mixer's work: so they see what we want them to while they run. */
struct Quiet {
    uint32_t row; bool ready, idle;
    Quiet(uint32_t page, uint32_t r) : row(r), ready(false), idle(false)
    {
        using Clock = std::chrono::steady_clock; static struct { uint32_t page, row; Clock::time_point since; } s[8]; static uint32_t next;
        if (row >= TM_ROWS) return;
        auto* w = &s[0]; bool known = false; for (auto& e : s) if (e.page == page) { w = &e; known = true; break; }
        if (!known) { w = &s[next++ & 7u]; *w = { page, ~0u, {} }; }
        const bool has = vm_read8(READY + row) != 0; const auto now = Clock::now(); if (has || w->row != row) { w->row = row; w->since = now; }
        if (!has && now - w->since > std::chrono::seconds(1)) return;
        if (!has) { ready = true; vm_write8(READY + row, 1); }
        if (!vm_read32(PAINTED)) { idle = true; vm_write32(PAINTED, 1); }
    }
    ~Quiet() { if (ready) vm_write8(READY + row, 0); if (idle) vm_write32(PAINTED, 0); }
    Quiet(const Quiet&) = delete; Quiet& operator=(const Quiet&) = delete;
};

/* The pages whose update has no hook of its own: they are only ever called through their vtables, so the table of functions is told about ours. */
void (*s_was[7])(ppu_context*);
void story(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3];
    { const Quiet q(page, vm_read8(page + 0xCDu) < 3u ? (uint32_t)place(vm_read32(page + 0xC4u)) : (uint32_t)(int16_t)vm_read16(page + 0xD4u)); s_was[2](ctx); drain(ctx); }
    follow(ctx, page);
}
template <int N> void after(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; s_was[N](ctx); drain(ctx); follow(ctx, page); }
void match_opens(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; s_was[6](ctx); drain(ctx); vm_write32(page + 0x30u, R2); vm_write32(page + 0x34u, L2); vm_write32(page + 0x3Cu, TRIANGLE); }
void listen()
{
    static const struct { uint32_t fn; void (*ours)(ppu_context*); } T[7] = { { 0x0049F6B8u, after<0> }, { 0x004BF6F0u, after<1> }, { 0x003FD50Cu, story }, { 0x003FF504u, after<3> }, { 0x00458A48u, after<4> }, { 0x0046D920u, after<5> }, { 0x0046D05Cu, match_opens } };
    if (!s_empty) { s_empty = (void (*)(ppu_context*))ppu_lookup_function(0x009B3108u); ppu_register_function(0x009B3108u, aura_button); }
    for (int i = 0; i < 7; i++) if (!s_was[i] && (s_was[i] = (void (*)(ppu_context*))ppu_lookup_function(T[i].fn))) ppu_register_function(T[i].fn, T[i].ours);
}

/* A wheel with three places that always goes back to the middle one: what it stands for may be a ring of any length. */
uint32_t wheel(Frame& f, uint32_t mgr) { const uint32_t w = f.call(0x005F12A0u, mgr, 3); f.call(0x005CE164u, w + 4u, 8, 1); for (int i = 0; i < 3; i++) f.call(0x005F1874u, w, f.call(0x005F7F54u, mgr, 0, 0, EMPTY)); f.call(0x005F1DB8u, w, 1); return w; }
int turned(Frame& f, uint32_t w) { const int by = w ? place(w) - 1 : 0; if (by) f.call(0x005F1DB8u, w, 1); return by; }

/* ---- SELECT VEHICLE: the row PAINT ------------------------------------------------------------------------------------------------------------
 * Row 3 of its list; the button, which the game knows as row 3, is row 4. Its clip is a copy of the sidearm's; title and rows above it go up to make room.
 * There are four such pages, one a pad, which share the one clip of the film. */
const struct { const char* clip; double y; } MOVED[] = { { "Title", -197.5 }, { "localMpCarSel_name1", 154.0 }, { "sidearm_names", 183.4 }, { "faction_name", 239.2 }, { "paint_name", 296.1 } };
struct Row { uint32_t page, wheel; bool training; int off; double alpha; std::u16string text; } s_row[4]; uint32_t s_made, s_making, s_maker;      /* s_making: the page while it is being made, s_maker: what makes its parts */
Row* row_of(uint32_t page) { for (Row& r : s_row) if (r.page == page && page) return &r; return nullptr; }

void add_row(ppu_context* ctx, uint32_t page, uint32_t list)
{
    Film f(ctx, page); double y; f.run("sidearm_names.duplicateMovieClip", "paint_name", 600.0); if (!f.get("paint_name._y", y)) return;
    Row& r = s_row[s_made++ & 3u]; r = { page, wheel(f, s_maker), false, -1, -1.0, {} }; f.call(0x005F1A0Cu, list, r.wheel + 4u, put8(PAINT_CLIP, f.page + ".paint_name"), f.movie); for (const auto& m : MOVED) f.set(std::string(m.clip) + "._y", m.y);
}
void row(ppu_context* ctx, uint32_t page, bool wears, const std::u16string& says)
{
    Row* const r = row_of(page); if (!r) return;
    Film f(ctx, page); double a; const int off = r->training || !wears;
    if (off != r->off) { r->off = off; f.call(0x005CE164u, item(f, vm_read32(page + 0xA0u) + 4u, 3), 4, (uint32_t)off); f.set("paint_name._visible", !off); }
    if (f.get("cs_custom_btn._alpha", a) && a != r->alpha) { r->alpha = a; for (const auto& m : MOVED) f.set(std::string(m.clip) + "._alpha", a); }      /* a clip that a script has moved does not fade with its page any more; the button still does */
    if (says != r->text) { f.set("paint_name.Text.DynText.text", r->text = says); fit(f, "paint_name.Text.DynText", 172.0, true); }      /* between the arrows */
}

/* ---- CUSTOM PAINT SHOP: the row DESIGN --------------------------------------------------------------------------------------------------------
 * Row 7 of its list, in the film's own fifth line, which the game never uses. It is there while the player has a design for any car, so that the page does not jump
 * from car to car; without one everything on the page stands where the title has it. With the row the page is one line higher: the five places are the
 * title's own, and box, dotted lines and blood show their higher drawing. A film without those (another ui.gfx) has the old height and the rows closer together. */
struct { uint32_t page, wheel; bool on, saving, stale, seen, moved; int off; double alpha; std::u16string text; } s_shop;      /* on: the rows of colours are off; stale: the page has painted, or is about to; moved: the film's time line does not fade the rows any more */
const struct { const char* clip; double own, six, close; } SHOP_ROWS[] = { { "custom5", 365.85, 254.3, 248.3 }, { "custom1", 254.3, 281.9, 271.3 }, { "custom2", 281.9, 310.5, 294.3 }, { "custom3", 310.5, 338.1, 317.3 }, { "custom4", 338.1, 365.85, 340.3 } };
const char16_t* const DESIGN_WORDS[3][2] = { { u"DESIGN", u"NONE" }, { u"MOTIF", u"AUCUN" }, { u"MI DISE\u00D1O", u"NINGUNO" } };      /* English, French, Spanish, where the title says DISENO to PAINT SCHEME and to SKIN already */

void shop_height(Film& f, bool six)
{
    double is; bool high = false; const double want = six ? 2.0 : 1.0;
    for (const char* clip : { TM_FILM_BLOOD, TM_FILM_BOX, TM_FILM_LINES }) if (f.get(std::string(clip) + "._currentframe", is)) { high = true; if (is != want) f.run(std::string(clip) + ".gotoAndStop", want); }      /* looked at every time: the page's time line makes the box and its lines anew whenever it opens */
    if (six) s_shop.moved = true;
    const auto y = [&](const auto& r) { return !six ? r.own : high ? r.six : r.close; }; if (!f.get("custom5._y", is) || std::abs(is - y(SHOP_ROWS[0])) < 0.5) return;
    s_shop.moved = true; s_shop.alpha = -1.0; for (const auto& r : SHOP_ROWS) f.set(std::string(r.clip) + "._y", y(r));
}

/* From top to bottom: car, scheme, DESIGN, colour (2), skin, its colour, wheels (5), downloaded skins (6). With a design on 2 to 5 are passed over. */
void order(uint32_t list, bool design)
{
    static const uint8_t DOWN[2][8] = { { 1, 7, 3, 4, 5, 6, 0, 2 }, { 1, 7, 6, 6, 6, 6, 0, 6 } }, UP[2][8] = { { 6, 0, 7, 2, 3, 4, 5, 1 }, { 6, 0, 7, 7, 7, 7, 7, 1 } };
    for (uint32_t i = 0; i < 8u; i++) { vm_write8(vm_read32(list + 0x3Cu) + i, DOWN[design][i]); vm_write8(vm_read32(list + 0x40u) + i, UP[design][i]); }
}
/* The page paints the car anew by itself in its next update, wheels included, and asks for the design then (CA6C0). */
void repaint(uint32_t page) { if (!vm_read32(page + 0x274u)) vm_write32(page + 0x274u, 1); vm_write32(page + 0x268u, ~0u); }
void shop_before(ppu_context* ctx, uint32_t page, uint32_t veh)
{
    Frame f(ctx); const uint32_t i = veh - 900u; const int was = tm_design_for(0, veh), by = turned(f, s_shop.wheel); int to = was;
    if (by) to = design_beside(veh, was, by);
    else if (was && vm_read32(page + 0x250u) == i && (uint32_t)place(vm_read32(page + 0x98u)) != vm_read32(page + 0x258u)) to = 0;      /* PAINT SCHEME was moved: the car gets that one */
    if (to != was) { tm_design_choose(0, veh, to); if (i < CARS) repaint(page); else s_shop.stale = true; fprintf(stderr, "[design] shop: car %u: design %d\n", veh, to); }
    if (i < CARS) s_holds[i] = 0;
    s_shop.stale |= vm_read32(page + 0x250u) != i || vm_read32(page + 0x268u) != (uint32_t)place(vm_read32(page + 0xB8u));
}
void shop_after(ppu_context* ctx, uint32_t page, uint32_t veh)
{
    if (s_shop.stale && vm_read32(page + 0x250u) == veh - 900u && vm_read32(page + 0x268u) == (uint32_t)place(vm_read32(page + 0xB8u)) && tm_design_put_on(ctx, 0, veh)) s_shop.stale = false;      /* after the page's own wheels */
    if (!s_shop.wheel) return;
    Film f(ctx, page); const uint32_t list = vm_read32(page + 0x88u); const bool six = tm_designs_any(); const int design = tm_design_for(0, veh), off = s_shop.saving || !six || !can_wear(f, veh); const bool on = design != 0;
    shop_height(f, six);
    if (on != s_shop.on) order(list, s_shop.on = on);
    if (on) {      /* the page switches the rows on and writes their texts in each of its updates */
        for (uint32_t r : { 0xA4u, 0x9Cu, 0xACu, 0xB4u }) f.call(0x005CE560u, vm_read32(page + r));
        for (const char* t : { "custom1", "custom2", "custom3", "custom4" }) f.run(std::string(t) + ".ChangeText_noTTY", std::u16string(), 1.0);
        if (place(list) >= 2 && place(list) <= 5) f.call(0x005F1DB8u, list, 7); }
    if (off != s_shop.off) { s_shop.off = off; f.call(0x005CE164u, item(f, list + 4u, 7), 4, (uint32_t)off); f.run("custom5.SetTextVisibility", !off); }
    TmDesign d; const std::u16string says = on && tm_design_get(design, &d) ? wide(d.name) : DESIGN_WORDS[tm_tongue() + 1][1]; if (says != s_shop.text) { f.run("custom5.ChangeText_noTTY", s_shop.text = says, 1.0); fit(f, "custom5.Button1.Text.DynText", 184.0, false); }      /* between the arrows */
    double a; if (!s_shop.moved || !f.get("paintScheme_num._alpha", a)) return;
    if (a > 99.0) s_shop.seen = true; else if (a < 1.0) s_shop.seen = false;
    if (!s_shop.seen) a = 0.0;      /* these lines come when their page is there, and go with it */
    if (a != s_shop.alpha) { s_shop.alpha = a; for (const auto& r : SHOP_ROWS) f.set(std::string(r.clip) + "._alpha", a); }
}
}   // namespace

/* ---- the hooks -------------------------------------------------------------------------------------------------------------------------------- */
/* Switched off (tm_designs_on.h) every function is the game's own. */
#define GAMES_OWN(X) func_##X##_lifted(ctx); drain(ctx)
#define HOOK(X) void func_##X##_lifted(ppu_context* ctx); static void ours_##X(ppu_context* ctx); void func_##X(ppu_context* ctx) { if (tm_designs_on()) ours_##X(ctx); else { GAMES_OWN(X); } } static void ours_##X(ppu_context* ctx)

bool tm_designs_page_building(void) { return s_making != 0; }

/* L2 and R2: nobody uses them on these pages. (page, with the codes of its buttons from +0x30 on) */
static void button(ppu_context* ctx, uint32_t code) { const uint32_t page = (uint32_t)ctx->gpr[3], is = vm_read32(page + code); if (is == L2 || is == R2) change(ctx, page, is == R2 ? 1 : -1, true); }
HOOK(009B30FC) { button(ctx, 0x30u); GAMES_OWN(009B30FC); }
HOOK(009B3100) { button(ctx, 0x34u); GAMES_OWN(009B3100); }
HOOK(009B3104) { button(ctx, 0x38u); GAMES_OWN(009B3104); }
/* The pages that have not named the two yet (SELECT VEHICLE and the story's have) are made. The game room's third button is taken. */
HOOK(0049E818) { const uint32_t page = (uint32_t)ctx->gpr[3]; GAMES_OWN(0049E818); vm_write32(page + 0x30u, R2); vm_write32(page + 0x34u, L2); vm_write32(page + 0x3Cu, TRIANGLE); listen(); }
HOOK(004BD590) { const uint32_t page = (uint32_t)ctx->gpr[3]; GAMES_OWN(004BD590); vm_write32(page + 0x30u, R2); vm_write32(page + 0x34u, L2); vm_write32(page + 0x3Cu, TRIANGLE); listen(); }
HOOK(003FE9F0) { const uint32_t page = (uint32_t)ctx->gpr[3]; GAMES_OWN(003FE9F0); vm_write32(page + 0x30u, R2); vm_write32(page + 0x34u, L2); vm_write32(page + 0x3Cu, TRIANGLE); listen(); }
HOOK(004367B0) { const uint32_t page = (uint32_t)ctx->gpr[3]; GAMES_OWN(004367B0); vm_write32(page + 0x34u, L2); vm_write32(page + 0x38u, R2); vm_write32(page + 0x3Cu, TRIANGLE); listen(); }

/* A SELECT VEHICLE is made, with the other pages of the menus: at the first of the four everything begins anew */
HOOK(0049B628)
{
    static uint32_t menus, n; const uint32_t page = (uint32_t)ctx->gpr[3];
    if (vm_read32(page + 0xCu) != menus || !(n & 3u)) { menus = vm_read32(page + 0xCu); n = s_made = 0; for (auto& r : s_row) r = {}; for (auto& s : s_shown) s = {}; for (auto& s : s_line) s = {}; memset(s_mix, 0, sizeof s_mix); memset(s_holds, 0, sizeof s_holds); }
    n++; s_making = page; s_maker = (uint32_t)ctx->gpr[4]; GAMES_OWN(0049B628); s_making = 0; listen();
}
/* (list, item, clip, film): a row comes to a list */
HOOK(005F1A0C)
{
    const uint32_t list = (uint32_t)ctx->gpr[3]; if (s_making && (uint32_t)ctx->gpr[4] == vm_read32(s_making + 0xA4u) && vm_read8(list + 0x20u) + 2u <= vm_read8(list + 0x21u)) add_row(ctx, s_making, list);
    GAMES_OWN(005F1A0C);
}
/* (page, the page before): it opens */
HOOK(0049BFC8)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], before = (uint32_t)ctx->gpr[4]; GAMES_OWN(0049BFC8); Row* const r = row_of(page); if (!r) return;
    Film f(ctx, page); const uint32_t rows = vm_read32(page + 0xA0u) + 4u; const auto off = [&](uint32_t i) { return vm_read16(item(f, rows, i) + 2u) >> 2 & 1u; };
    const uint32_t button_off = off(3); f.call(0x005CE164u, item(f, rows, 4), 4, button_off); f.set("paint_name._y", off(2) ? 239.2 : 296.1);      /* without a faction in the faction's place */
    turned(f, r->wheel); r->training = before == vm_read32(vm_read32(FRONT_END) + 0x3B70u); r->off = -1; r->alpha = -1.0; r->text.clear();
}
HOOK(0049C8E4)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; { const Quiet q(page, (uint32_t)place(vm_read32(page + 0x90u))); GAMES_OWN(0049C8E4); }
    if (const Row* const r = row_of(page)) { int by; { Frame f(ctx); by = turned(f, r->wheel); } if (by) change(ctx, page, by, false); }
    follow(ctx, page);
}
/* Cross: on PAINT it takes the car, as on the rows above it */
HOOK(0049CF54)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], list = vm_read32(page + 0xA0u); const int at = row_of(page) ? place(list) : 0; if (at >= 3) vm_write8(list + 0x30u, at == 3 ? 0 : 3);
    GAMES_OWN(0049CF54); if (at >= 3) vm_write8(list + 0x30u, (uint8_t)at);
}

/* CUSTOM PAINT SHOP is made */
HOOK(004A2700)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], mgr = (uint32_t)ctx->gpr[4]; GAMES_OWN(004A2700); s_shop = {}; s_shop.page = page;
    Film f(ctx, page); double y; const uint32_t list = vm_read32(page + 0x88u), like = vm_read32(page + 0xB4u); if (vm_read8(list + 0x20u) != 7u || vm_read8(list + 0x21u) < 8u || !f.get("custom5._y", y)) return;
    const uint32_t r = f.call(0x005E6348u, mgr, 3), l = item(f, like, 0); s_shop.wheel = wheel(f, mgr);      /* like WHEEL COLOR */
    vm_write8(r + 0x84u, vm_read8(like + 0x84u)); vm_write32(r + 0x20u, vm_read32(like + 0x20u)); vm_write32(r + 0x2Cu, vm_read32(like + 0x2Cu));
    f.call(0x005E696Cu, r, f.call(0x005F7F54u, mgr, vm_read16(l + 8u), vm_read16(l + 10u), put16(DESIGN_LABEL, DESIGN_WORDS[tm_tongue() + 1][0]))); f.call(0x005CE164u, item(f, r, 0), 0x10u, 1); f.call(0x005E696Cu, r, s_shop.wheel + 4u);
    f.call(0x005F1874u, list, r); f.call(0x005CE504u, item(f, list + 4u, 7), 4, 1); order(list, false);
    f.run("SetChildNameAtIndex", "custom5", 7.0); f.run("custom5.SetText", std::u16string(DESIGN_WORDS[tm_tongue() + 1][0]), 0.0); f.run("custom5.SetTextVisibility", false);
}
HOOK(004A5BD0) { const uint32_t page = (uint32_t)ctx->gpr[3]; tm_newcars_not_here = true; GAMES_OWN(004A5BD0); tm_newcars_not_here = false; if (page != s_shop.page) return; Frame f(ctx); turned(f, s_shop.wheel); s_shop.saving = false; s_shop.stale = true; s_shop.off = -1; s_shop.alpha = -1.0; s_shop.text.clear(); }      /* it opens */
HOOK(004A66C0)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], veh = 900u + vm_read8(vm_read32(page + 0x90u) + 0x30u); const bool ours = page == s_shop.page;
    if (ours) shop_before(ctx, page, veh);
    GAMES_OWN(004A66C0); if (ours) shop_after(ctx, page, veh);
}
/* DEFAULT: the design goes, too. While paint is being mixed the button does nothing. */
HOOK(004A8298)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], i = vm_read8(vm_read32(page + 0x90u) + 0x30u); const bool deaf = !vm_read8(READY + i) || !vm_read32(PAINTED); GAMES_OWN(004A8298);
    if (page == s_shop.page && !deaf && tm_design_for(0, 900u + i)) { tm_design_choose(0, 900u + i, 0); repaint(page); }
}
/* SAVE: the page puts its rows away one by one, and comes back when it is done. Row 6 is another button. */
HOOK(004A7C4C)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], veh = 900u + vm_read8(vm_read32(page + 0x90u) + 0x30u); const bool save = page == s_shop.page && place(vm_read32(page + 0x88u)) != 6; GAMES_OWN(004A7C4C); if (!save) return;
    tm_design_choose(0, veh, tm_design_for(0, veh));      /* factory paint is a choice, too */
    if (s_shop.wheel) { s_shop.saving = true; Film f(ctx, page); f.run("custom5.SetTextVisibility", false); }
}
HOOK(004A6524) { GAMES_OWN(004A6524); }

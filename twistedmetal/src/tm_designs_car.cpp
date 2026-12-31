// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The player's own design on his own car, in the menus and in a match, and the marks of all cars. What happens when: our notes 5.7.
 *
 * A car's picture belongs to the game: factory paint is mixed into it as ever. Ours are 32 bytes at its end that the paint job never touches: "car of player i, type t"
 * (rsx_livery.h). What it wears is one word in the renderer's table. So a design may come late, change or go at any moment, and beneath it there is always the right factory car.
 * Every car is marked, also those of the bots and those without a design. Tried in the game's own code without the game: our notes. */
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include "tm_designs.h"
#include "tm_designs_on.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_fullcars.h"
#include "rsx_livery.h"
#define OFF(X) if (!tm_designs_on()) { func_##X##_lifted(ctx); drain(ctx); return; }      /* the new paint shop is off: the game's own */

namespace {
constexpr uint32_t PLAYERS = 0x01695380u, PLAYER = 0x200u, CARS = 0x012BB0F0u;      /* the places of a match; their cars, by [record+0x169] */
constexpr uint32_t R_CAR = 0x124u, R_LOOK = 0x128u, R_SEAT = 0x175u;                /* in a record: car, the four words of its look, pad on this PC (above 3: bot, or a player elsewhere) */
constexpr uint32_t FRONT_END = 0x00F52408u, PAINTER = 0x00FD6E50u, PAINTED = PAINTER + 0x528u;                  /* not 0: the menus with their cars are there; 1: no paint is being mixed */
constexpr uint32_t ROWS = 25u, ALL_ROWS = TM_DESIGN_CARS;                                      /* the menu cars 900 + row; from 925 on, and 916 and 906, the new ones, whose looks are not in the game's tables */
constexpr uint32_t BODY = 0x017B9AECu, BODY_OF_PAD = 0x017B9B50u, KIND = 0x017B9B60u, TRAILER = 0x017B9BC4u, RIMS = TM_ROW_RIMS, SKINS = TM_ROW_SKINS;      /* RIMS, SKINS: what 3D354C has ordered last */
constexpr uint32_t NET_TYPE = 0x0156CF08u, CONNECTED = 0x0156CF24u;      /* 1: an online room; above 0: we are in it */
constexpr uint32_t PROFILE = 0x011F83B8u, GOLDEN = 12u; constexpr int IN_THE_MENUS = 32 /* no place of a match */;

struct Worn { uint32_t tex, design; };
thread_local Worn s_worn;                                /* the car that is being dressed just now (60064) */
std::atomic<uint64_t> s_place[TM_DRIVERS];                       /* car << 32 | design: what the own cars of the match wear */
std::atomic<int> s_pad[ALL_ROWS], s_on[ALL_ROWS];        /* menu cars: the pad that had it last; the design it shows + 1, 0: not marked since the menus are there */

uint32_t rgb(const uint8_t c[3]) { return (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | 0xFFu; }
bool is_new(uint32_t veh) { return veh >= 900u + ROWS || tm_newcar(veh); }
int own(uint32_t pad, uint32_t veh) { return is_new(veh) && !tm_newcar_there(veh) ? 0 : tm_design_for((int)pad, veh); }      /* 0 for a new car whose files are not on this PC */
void say(uint32_t pad, uint32_t veh, int design)
{
    static std::atomic<int> before[4]; TmDesign d; if (!before[pad & 3u].exchange(design) && !design) return;
    fprintf(stderr, "[design] own: pad %u, car %u: %s", pad, veh, design ? "design " : "factory paint\n"); if (design) fprintf(stderr, "%d %s\n", design, tm_design_get(design, &d) ? d.name : "?");
}

/* Where a car's picture lies: 1024 x 1024, or 512 x 512 for the cars of others and in split screen. 0: there is none. */
uint32_t texels(Frame& f, uint32_t tex, uint32_t& bytes)
{
    const uint32_t head = f.local(0);
    for (uint32_t half = 0; half < 2u && tex; half++) {      /* 6BCCF4 halves the head it is given, so it is written anew */
        vm_write32(head, 0x801555ECu); vm_write32(head + 4u, 0x0800AAE4u); vm_write32(head + 8u, 0x04000400u); vm_write32(head + 12u, 0x00010B02u);
        if (const uint32_t at = f.call(0x006BCCF4u, 0, tex, 0, half, head)) { bytes = half ? 0x55570u : 0x155570u; return at; }
    }
    return 0;
}

/* The player's own designs on the card, 53 MB each: the four used last. Asked again and again while a car shows one. 2: it is there, 1: on its way, below 0: not to be had */
int on_card(int design)
{
    static std::mutex lock; static struct { int design; bool said; uint32_t used; ULONGLONG at; } card[4]; static uint32_t beat;
    if (!design) return 0;
    if (const int r = tm_design_ready(design); r < 1) return r ? r : 1;      /* a ready coat that is being made */
    std::lock_guard<std::mutex> g(lock); auto* c = card; for (auto& x : card) if (x.design == design) { c = &x; break; } else if (x.used < c->used) c = &x;
    const bool mine = c->design == design; const int state = mine ? rsx_live_draw_livery_state((u32)design) : 0; if (mine) c->used = ++beat;
    if (state < 0 && !c->said) { c->said = true; fprintf(stderr, "[design] own: design %d cannot be shown (%d): factory paint\n", design, state); }
    if (mine && (state || GetTickCount64() < c->at + 2000)) return state;
    TmDesign d; float look[16]; if (!tm_design_get(design, &d)) return 0;
    if (!mine && c->design) rsx_live_draw_livery_drop((u32)c->design);
    *c = { design, false, ++beat, GetTickCount64() }; tm_design_params(d.look, look); rsx_live_draw_livery_load((u32)design, d.colour.c_str(), d.finish.c_str(), look); return rsx_live_draw_livery_state((u32)design);
}
bool shows(int design) { return design && rsx_live_draw_livery_state((u32)design) == 2; }

/* The golden skin is a pixel program of its own that never looks at the car's picture: off while a design is shown. The same byte: 0x80 = this body is drawn */
void golden(uint32_t body, bool on) { if (!body) return; const uint8_t is = vm_read8(body + 0xFu), to = (uint8_t)(on ? is | 0x10u : is & 0xEFu); if (is != to) vm_write8(body + 0xFu, to); }
void rims(uint32_t body, uint32_t colour) { for (uint32_t k = 0; k < 3u && body; k++) vm_write8(body + 0x6Cu + k, (uint8_t)(colour >> (24u - 8u * k))); }
bool drawn(uint32_t body) { return body && (vm_read8(body + 0xFu) & 0x80u); }

/* ---- the words of a look: K1, K2, wheels (RRGGBBFF); skin, number, logo, place of a downloaded skin (one byte each; the last one is never ours) ---- */
uint32_t scheme(Frame& f, uint32_t pad, uint32_t row) { return f.call(0x00159FBCu, PROFILE, pad, row); }
uint32_t factory(Frame& f, uint32_t pad, uint32_t row) { return f.call(0x00159F94u, PROFILE, scheme(f, pad, row), row); }
/* The factory look this pad has chosen for the car. As 85BCC makes it, but that one takes the colours the car in the menus shows just now, whoever has touched it last. */
void own_words(Frame& f, uint32_t pad, uint32_t row, uint32_t w[4])
{
    const uint32_t r = factory(f, pad, row), skin = vm_read32(r + 0x10u); const bool pack = skin >= 5u && !vm_read8(0x00F3AB13u + skin);      /* a skin with colours of its own */
    const auto colour = [&](uint32_t at, uint32_t palette) { const uint32_t n = vm_read32(r + at); if (n == 8u) { f.call(0x004EC530u, f.local(0x20u), r + at + 4u); return vm_read32(f.local(0x20u)); } return pack ? 0xFFFFFFFFu : vm_read32(palette + 4u * n); };
    w[0] = colour(0, 0x017B9834u); w[1] = colour(0x14u, 0x017B9858u); w[2] = vm_read32(0x017B987Cu + 4u * vm_read32(r + 0x24u)); w[3] = (skin <= GOLDEN ? skin << 24 : 0) | (vm_read32(r + 0x28u) & 0xFFu) << 16 | (w[3] & 0x80u);
}
bool design_words(int design, uint32_t w[4]) { TmDesign d; if (!design || !tm_design_get(design, &d)) return false; w[0] = rgb(d.k1); w[1] = rgb(d.k2); w[2] = rgb(d.wheel); w[3] = (uint32_t)d.skin << 24 | (w[3] & 0x00FF0080u); return true; }
uint32_t taste(uint32_t pad, uint32_t veh) { return pad && !tm_design_chose((int)pad, veh) ? 0u : pad; }      /* a guest of the split screen who has chosen nothing for this car has the first player's paint, as in the menus */

/* ---- a match ---- */
/* A computer driver in an online room. The host draws his vehicle and gives him its factory look (85A94, look 0), but his messages say only the vehicle (04 and 5B, by 2B8168): the look stayed the one this PC had drawn for
 * another vehicle, or that of the person who had the place before. So on everybody's screen but the host's he drove in the colours, skin and rims of some other car, for the whole match. On the host it was so with the one who takes the place of a person who leaves. */
void bot_look(ppu_context* ctx)
{
    if (vm_read32(NET_TYPE) != 1u || (int32_t)vm_read32(CONNECTED) <= 0) return;
    const uint32_t driver = vm_read32((uint32_t)ctx->gpr[3] + 0x41F0u), i = driver ? vm_read32(driver + 0x951Cu) & 0xFFu : ~0u; if (i >= TM_DRIVERS) return;
    const uint32_t r = PLAYERS + PLAYER * i, veh = vm_read32(r + R_CAR); if (!(vm_read32(driver + 0x8E94u) & 2u) /* a person */ || vm_read8(r + R_SEAT) < 4u || (veh - 900u >= ROWS && !tm_newcar(veh))) return;
    Frame f(ctx); const uint32_t a = f.local(0); f.call(0x00085A94u, veh, a, 0);
    bool other = false; for (uint32_t k = 0; k < 4u; k++) { const uint32_t w = vm_read32(a + 4u * k); other |= vm_read32(r + R_LOOK + 4u * k) != w; vm_write32(r + R_LOOK + 4u * k, w); }
    static int said; if (other && said++ < 40) fprintf(stderr, "[design] computer driver %u gets the look of his car %u\n", i, veh);
}
void dress(ppu_context* ctx, uint32_t at, void (*lifted)(ppu_context*))
{
    const uint32_t car = (uint32_t)ctx->gpr[3], i = vm_read32(vm_read32(car + 0x41F0u) + 0x951Cu) & 0xFFu; const Worn outer = s_worn; s_worn = {};
    if (i < TM_DRIVERS) {
        const uint32_t r = PLAYERS + PLAYER * i, veh = vm_read32(r + R_CAR), pad = vm_read8(r + R_SEAT), tex = vm_read32(car + at), d = pad < 4u ? (uint32_t)own(pad, veh) : tm_design_of(i, veh);
        if (pad < 4u) { on_card((int)d); s_place[i] = (uint64_t)veh << 32 | d; say(pad, veh, (int)d); if (!pad) tm_designs_last(veh); }
        Frame f(ctx); uint32_t bytes = 0; if (const uint32_t pic = texels(f, tex, bytes)) rsx_live_draw_livery_stamp(vm_base + pic, bytes, (int)i, (int)veh, d);
        s_worn = { tex, d };
    }
    lifted(ctx); drain(ctx); s_worn = outer;
}
/* The list or the choice has changed while a match runs. false: not yet, again in the next frame. */
bool follow(ppu_context* ctx, uint32_t i, uint32_t car)
{
    const uint32_t r = PLAYERS + PLAYER * i, veh = vm_read32(r + R_CAR), pad = vm_read8(r + R_SEAT); const uint64_t is = s_place[i]; if (is >> 32 != veh) return true;      /* he gets a car just now: it asks by itself */
    const int d = own(pad, veh), was = (int)(uint32_t)is; if (d == was || (d && on_card(d) == 1 && shows(was))) return d == was;      /* the old one stays until the new one is on the card */
    if (!d && car && vm_read32(PAINTED) != 1u) return false;
    Frame f(ctx); uint32_t w[4]; for (uint32_t k = 0; k < 4u; k++) w[k] = vm_read32(r + R_LOOK + 4u * k);
    if (!design_words(d, w) && !is_new(veh)) own_words(f, taste(pad, veh), veh - 900u, w);
    for (uint32_t k = 0; k < 4u; k++) vm_write32(r + R_LOOK + 4u * k, w[k]);      /* the look of his next car, too */
    if (d) { rsx_live_draw_livery_bind((int)i, (int)veh, (u32)d); s_place[i] = (uint64_t)veh << 32 | (uint32_t)d; say(pad, veh, d); if (car) rims(vm_read32(car + 8u), w[2]); }
    else if (car) f.call(vm_read32(car + 0x68u) == 924u ? 0x0011C8BCu : 0x00060064u, car);      /* back to the factory: his own paint is mixed once more, as the game does it (25E5DC) */
    else s_place[i] = (uint64_t)veh << 32;
    return true;
}

/* ---- the menus ---- */
uint32_t stand(uint32_t row) { const uint32_t k = tm_newcar_k(900u + row); return k != ~0u ? std::min(tm_newcar_show(k), ALL_ROWS) : row < ROWS ? row : ALL_ROWS; }      /* the new cars stand in places the game left empty; one without a place: his lender's model stands there, which is not to be painted for him */
uint32_t body(uint32_t row) { const uint32_t p = stand(row); return p < ROWS ? vm_read32(BODY + 4u * p) : 0; }
/* everything with this car's picture: the row's own body (pad 4), those of the split screen, the trailers of 909 (their bit "drawn" is always set) */
template <class F> void each_body(uint32_t row, bool trailers, F what)
{
    const uint32_t p = stand(row); if (p >= ROWS) return; what(vm_read32(BODY + 4u * p), 4u);
    for (uint32_t pad = 0, kind = vm_read32(KIND + 4u * p); pad < 4u; pad++) { if (const uint32_t o = vm_read32(BODY_OF_PAD + 4u * pad); o && kind && vm_read32(o) == kind) what(o, pad); if (trailers && row == 9u) what(vm_read32(TRAILER + 4u * pad), pad); }
}
void wears(uint32_t row, int design) { s_on[row] = design + 1; if (shows(design)) each_body(row, true, [](uint32_t o, uint32_t) { golden(o, false); }); }
}   // namespace

/* The car in the menus shows now what tm_design_for says. false: not possible in this frame. */
bool tm_design_put_on(ppu_context* ctx, int seat, uint32_t veh)
{
    const uint32_t row = veh - 900u; if (row >= ALL_ROWS || seat < 0 || seat > 3 || (is_new(veh) && !tm_newcar_there(veh)) || !tm_designs_on() || !vm_read32(FRONT_END)) return true;
    Frame f(ctx); const uint32_t tex = f.call(0x00084AF8u, veh); if (!tex) return true;
    s_pad[row] = seat; if (vm_read32(PAINTED) != 1u) return false;      /* false: a car that is drawn is asked for again by tm_designs_own_frame, too */
    const int d = own((uint32_t)seat, veh), was = s_on[row] - 1; if (d && on_card(d) == 1 && was != d && shows(was)) return false;      /* the old one stays until the new one is on the card */
    const bool mix = was > 0 && !d && is_new(veh); if (mix && vm_read32(PAINTER + 0x110u)) return false;      /* its list of orders is not to be touched while it works */
    uint32_t bytes = 0; if (const uint32_t pic = texels(f, tex, bytes)) rsx_live_draw_livery_stamp(vm_base + pic, bytes, IN_THE_MENUS, (int)veh, (u32)d); rsx_live_draw_livery_bind(IN_THE_MENUS, (int)veh, (u32)d);
    TmDesign t; if (d && tm_design_get(d, &t)) rims(body(row), rgb(t.wheel));
    if (mix) {      /* a new car: its own look is ordered by the hook of the new cars, and mixed as carry_out in tm_designs_menu.cpp does it. Without the start LOADING CUSTOM PAINT stood over it for good */
        for (uint32_t o : { 0x51Cu, 0x520u, 0x524u, 0x528u }) vm_write32(PAINTER + o, 0);
        f.call(0x003D354Cu, row, (uint32_t)seat); if (vm_read32(PAINTER + 0x51Cu)) f.call(0x000CA8C8u, PAINTER); else vm_write32(PAINTED, 1); }
    else if (was > 0 && !is_new(veh)) {      /* wheels and golden skin as the game has ordered them */
        if (!d) rims(body(row), vm_read32(RIMS + 4u * row));
        if (!shows(d)) each_body(row, true, [&](uint32_t o, uint32_t pad) { golden(o, pad < 4u ? vm_read32(factory(f, pad, row) + 0x10u) == GOLDEN : vm_read32(SKINS + 4u * row) == GOLDEN); });
    }
    wears(row, d); return true;
}

/* After 26CF3C (network, player, row of the car, 1 = with a look): the request to the host carries the design's factory look. */
void tm_design_request(ppu_context* ctx)
{
    const uint32_t net = (uint32_t)ctx->gpr[3], player = (uint32_t)ctx->gpr[4] & 0xFFu, row = (uint32_t)ctx->gpr[5] & 0xFFu, p = vm_read32(net + 0x63548u) - 0x14u;
    if ((ctx->gpr[6] & 0xFFu) != 1u || player >= TM_DRIVERS || row >= ALL_ROWS || vm_read8(p + 2u) != 1u || vm_read8(p + 3u) != row) return;      /* it was not written */
    uint32_t pad = vm_read8(PLAYERS + PLAYER * player + R_SEAT), w[4]; if (pad > 3u) pad = 0;
    Frame f(ctx); for (uint32_t k = 0; k < 4u; k++) w[k] = vm_read32(p + 4u + 4u * k);
    if (!design_words(own(pad, 900u + row), w)) { if (is_new(900u + row)) return; own_words(f, taste(pad, 900u + row), row, w); }
    for (uint32_t k = 0; k < 4u; k++) vm_write32(p + 4u + 4u * k, w[k]);
}

/* Once a frame, offline too: list or choice has changed (launcher, another page) -> the own cars follow; what is shown stays on the card; golden skin off as soon as a design is there. */
void tm_designs_own_frame(ppu_context* ctx)
{
    static uint32_t seen; static bool left, front; const uint32_t is = tm_designs_changed(); const bool look = is != seen || left; seen = is; left = false;
    if (!vm_read32(FRONT_END)) {
        if (front) { front = false; for (auto& o : s_on) o = 0; }      /* the menu cars are gone, their memory is somebody else's now */
        for (uint32_t i = 0; i < TM_DRIVERS; i++) {
            const uint32_t r = PLAYERS + PLAYER * i; if (vm_read32(r + 0x170u) != 12u || vm_read8(r + R_SEAT) > 3u) continue;
            const uint32_t place = vm_read8(r + 0x169u); uint32_t car = place < TM_DRIVERS ? vm_read32(CARS + 4u * place) : 0; if (car && vm_read8(car + 0x94u) != (vm_read32(car + 0x68u) == 924u ? 2u : 1u)) car = 0;
            if (look && !follow(ctx, i, car)) left = true;
            if (const int d = (int)(uint32_t)s_place[i].load(); d && on_card(d) == 2 && car) golden(vm_read32(car + 8u), false);
        }
        return;
    }
    front = true;
    for (uint32_t row = 0; row < ALL_ROWS; row++) {
        const int d = s_on[row] - 1; if (d < 0) continue;
        bool now = false; each_body(row, false, [&](uint32_t o, uint32_t) { now |= drawn(o); });
        if ((look || now) && own((uint32_t)s_pad[row], 900u + row) != d) left |= !tm_design_put_on(ctx, s_pad[row], 900u + row);
        else if (now && on_card(d) == 2) wears(row, d);
    }
}

/* ---- the hooks ------------------------------------------------------------------------------------------------------------------------- */
void func_00060064_lifted(ppu_context* ctx); void func_00060064(ppu_context* ctx) { bot_look(ctx); OFF(00060064) dress(ctx, 0xA900u, func_00060064_lifted); }      /* a car of a match gets its paint */
void func_0011C8BC_lifted(ppu_context* ctx); void func_0011C8BC(ppu_context* ctx) { bot_look(ctx); OFF(0011C8BC) dress(ctx, 0x7D40u, func_0011C8BC_lifted); }      /* the helicopter */
/* "Is it the golden skin?" No paint is ordered for it. With a design: no, and what is mixed then is skin 0. */
void func_00085A84_lifted(ppu_context* ctx); void func_00085A84(ppu_context* ctx) { if (s_worn.design && (uint32_t)ctx->gpr[3] == GOLDEN) ctx->gpr[3] = 0; else { func_00085A84_lifted(ctx); drain(ctx); } }
/* (this, vehicle type, skin, texture, full size, colour 1, colour 2): factory paint is ordered */
void func_000CBBF0_lifted(ppu_context* ctx);
void func_000CBBF0(ppu_context* ctx) { if (s_worn.design && (uint32_t)ctx->gpr[6] == s_worn.tex && (uint32_t)ctx->gpr[5] == GOLDEN) ctx->gpr[5] = 0; const uint32_t mixer = (uint32_t)ctx->gpr[3], tex = (uint32_t)ctx->gpr[6]; uint32_t bytes = 0; if (tex && tm_fullcars_on()) { Frame f(ctx); texels(f, tex, bytes); } func_000CBBF0_lifted(ctx); drain(ctx); if (bytes == 0x155570u) tm_fullcars_paint(mixer, tex); }

/* (this, colour 1, colour 2): the menus and the paint page mix the picture at [this+0x544]. Whose is it? */
void func_000CA6C0_lifted(ppu_context* ctx);
void func_000CA6C0(ppu_context* ctx)
{ OFF(000CA6C0)
    if (const uint32_t to = vm_read32((uint32_t)ctx->gpr[3] + 0x544u)) {
        Frame f(ctx);
        for (uint32_t row = 0; row < ALL_ROWS; row++) {
            uint32_t bytes = 0; if ((is_new(900u + row) && !tm_newcar_there(900u + row)) || texels(f, f.call(0x00084AF8u, 900u + row), bytes) != to) continue;
            const int d = own((uint32_t)s_pad[row], 900u + row); rsx_live_draw_livery_stamp(vm_base + to, bytes, IN_THE_MENUS, (int)(900u + row), (u32)d); wears(row, d); break;
        }
    }
    func_000CA6C0_lifted(ctx); drain(ctx);
}
/* (row, pad): a menu car's paint is ordered, wheels and golden skin are set at once. Rows 25 to 27 and 16: the first part is the new cars' (tm_newcars_paint.cpp), also with the paint shop off */
void func_003D354C_lifted(ppu_context* ctx);
void func_003D354C(ppu_context* ctx)
{
    const uint32_t row = (uint32_t)ctx->gpr[3], pad = (uint32_t)ctx->gpr[4]; if (!tm_newcars_menu_paint(ctx)) { func_003D354C_lifted(ctx); drain(ctx); }
    if (!tm_designs_on() || row >= ALL_ROWS || pad > 3u) return;
    s_pad[row] = (int)pad; TmDesign d; const int n = own(pad, 900u + row); if (!n || !tm_design_get(n, &d)) return;
    rims(body(row), rgb(d.wheel)); if (shows(n)) each_body(row, true, [](uint32_t o, uint32_t) { golden(o, false); });
}
/* (record, car, K1 << 32 | K2, wheels << 32 | skin, number, logo, place): a look goes into a player's record */
void func_002B8214_lifted(ppu_context* ctx);
void func_002B8214(ppu_context* ctx)
{ OFF(002B8214)
    const uint32_t veh = (uint32_t)ctx->gpr[4], row = veh - 900u, pad = vm_read8((uint32_t)ctx->gpr[3] + R_SEAT);
    if (pad < 4u && row < ALL_ROWS) {
        uint32_t w[4] = { (uint32_t)(ctx->gpr[5] >> 32), (uint32_t)ctx->gpr[5], (uint32_t)(ctx->gpr[6] >> 32), (uint32_t)ctx->gpr[6] };
        if (!design_words(own(pad, veh), w) && !is_new(veh)) {
            /* A look out of a paint scheme: this pad's own one, not player 0's, and in its own colours. A look the game has set itself (a campaign's cars) stays. */
            Frame f(ctx); const uint32_t t = f.local(0x40u);
            for (uint32_t p = 0; p <= pad; p += pad ? pad : 1u) { f.call(0x00085BCCu, scheme(f, p, row), veh, t); if (vm_read32(t) == w[0] && vm_read32(t + 4u) == w[1] && vm_read32(t + 8u) == w[2] && vm_read32(t + 12u) == (w[3] & ~0x80u)) { own_words(f, taste(pad, veh), row, w); break; } }
        }
        ctx->gpr[5] = (uint64_t)w[0] << 32 | w[1]; ctx->gpr[6] = (uint64_t)w[2] << 32 | w[3];
    }
    func_002B8214_lifted(ctx); drain(ctx);
}
/* 26CF3C, the request to the host, is a function of the new cars (tm_newcars_paint.cpp); it calls tm_design_request at its end. */

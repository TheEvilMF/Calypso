// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Watching a match, for the one who streams it. BCUS98106 1.06.
 *
 * Who watches keeps his driver's place and is what a driver is who has lost his last life: no car, no target, no row, he starts and ends the match with the others. The title has that state and a
 * way into it at the start of a match (0x002C8744): bit 0x80 of u8[P+0x17C] of the first player at this PC, and the camera goes to the others. Bit 0x40 leaves a place out of the score, the winner
 * and the results. Neither travels in any record of the title's: a side packet 'W' (np_vlan.h) tells everybody, and every PC sets both bits itself.
 * Here: who watches, the choice in the room, whom he follows. The cameras: tm_watch_cam.cpp. The pictures and the keys: tm_watch_draw.cpp, tm_watch_keys.cpp.
 * TM_WATCH=0: nobody can choose it on this PC. Tests: TM_TEST_WATCH=room (chooses it), TM_WATCH_LOG=1 (a line a second), TM_WATCH_HIT=file ("1 0" in it: player 0 blows up player 1; on the PC of player 1. "99 1": bots blow up bots, "99 0": not).
 */
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "tm_watch.h"
#include "tm_watch_in.h"
#include "tm_test_env.h"
#include "../../ps3recomp/libs/network/np_vlan.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void tm_notice(const char* text);

using namespace tm_watch_in;
namespace {
constexpr uint32_t TYPE = 0x0156CF08u /* 1 LAN: our rooms */, NUMBER = 0x0156CF30u /* this PC's */, CLIENT_SIZE = 0xE8u /* a PC's record: its number, negative: nobody; +0x10 the address as text */,
    AT_PC = 0x01220A94u /* players at this PC */, ROOM_STEP = 0x01652074u /* 1, 2: the room is open; 3: the match begins */, SOUNDS = 0x00F58BBCu;
constexpr uint32_t ROOM = 0x00D06098u /* UiGameRoom */, TABS = 0x1F8u, FILM = 0x58u, TRIANGLE = 9u;
constexpr uint8_t OUT = 0x80, NO_SCORE = 0x40;
typedef std::chrono::steady_clock Clock;

std::atomic<uint32_t> s_on;      /* a bit for each place that watches */
bool s_wish, s_told;             /* this player wants to; the others have been told something in this room */
uint32_t s_wrote; int8_t s_owner[PLACES];      /* places whose bits are ours; whose places they were */

std::mutex s_lock; struct Said { uint8_t ip[4], place, on; }; Said s_said[32]; uint32_t s_said_n;      /* what the network's thread has brought */
void heard(const uint8_t ip[4], const void* data, uint32_t len)
{
    const uint8_t* const b = (const uint8_t*)data; if (len < NP_SIDE_HEAD + 4u || b[1] != NP_SIDE_VERSION || b[2] != NP_W_WATCH) return;
    std::lock_guard<std::mutex> hold(s_lock); if (s_said_n < 32u) { Said& s = s_said[s_said_n++]; memcpy(s.ip, ip, 4); s.on = b[3] & 1u; s.place = b[NP_SIDE_HEAD]; }
}

bool off() { static const bool v = tm_test_env("TM_WATCH") && !atoi(tm_test_env("TM_WATCH")); return v; }
bool in_room() { const int32_t c = (int32_t)vm_read32(CLIENT); return vm_read32(TYPE) == 1u && c >= 3 && c <= 6; }
bool match_runs() { const uint32_t l = vm_read32(LEVEL); return vm_read32(STATE) == 9u && l && vm_read32(l + 0x1C6Cu) == 2u; }
bool address(uint32_t client, uint8_t ip[4])      /* where a PC's packets go */
{
    const uint32_t row = CLIENTS + client * CLIENT_SIZE; if ((int32_t)vm_read32(row) < 0) return false;
    char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0; unsigned n[4]; char more;
    if (sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) != 4 || n[0] != 10 || n[1] != 77 || n[2] > 255 || n[3] > 255) return false;
    for (int k = 0; k < 4; k++) ip[k] = (uint8_t)n[k]; return true;
}
void tell()      /* everybody in the room, for this player's place */
{
    const int me = my_place(); if (me < 0) return; uint8_t b[NP_SIDE_HEAD + 4] = {}, ip[4]; np_side_head(b, NP_VLAN_WATCH, NP_W_WATCH, s_wish, 0)[0] = (uint8_t)me;
    for (uint32_t c = 0; c < PEOPLE; c++) if (c != vm_read32(NUMBER) && address(c, ip)) np_vlan_side(ip, b, sizeof b);
}
void set(uint32_t place, bool on, const char* who)
{
    const uint32_t bit = 1u << place; if (((s_on & bit) != 0) == on) return; if (on) s_on |= bit; else s_on &= ~bit;
    fprintf(stderr, "[watch] place %u %s%s\n", place, on ? "watches" : "drives", who); fflush(stderr);
}
void listen()      /* what the others have said. During a match nobody becomes a driver, and nobody who has a car becomes one who watches */
{
    Said said[32]; uint32_t n; { std::lock_guard<std::mutex> hold(s_lock); n = s_said_n; memcpy(said, s_said, n * sizeof *said); s_said_n = 0; }
    for (uint32_t k = 0; k < n; k++) {
        const Said& s = said[k]; if (s.place >= PLACES) continue; const int8_t c = (int8_t)vm_read8(OWNER + s.place); uint8_t ip[4]; if (c < 0 || (uint32_t)c == vm_read32(NUMBER) || !address((uint32_t)c, ip) || memcmp(ip, s.ip, 4)) continue;
        if (vm_read32(STATE) == 9u && vm_read32(LEVEL) && (!s.on || !(is_out(s.place) || !on_map(s.place) || vm_read32(player(s.place) + P_STATE) < 12u))) continue;
        set(s.place, s.on, ""); }
}
int drivers(bool me_too = false)      /* people who drive, without this player, and the bots the room is set to */
{
    const int me = me_too ? -1 : my_place(), last = vm_read8(MODE) == 6u ? 0 : last_bot(), most = vm_read8(MOST) - 1; int n = 0;
    for (int i = 0; i < (int)PLACES && i < most; i++) { const bool man = (int8_t)vm_read8(OWNER + (uint32_t)i) >= 0; n += man ? i != me && !(s_on >> i & 1u) : last > 0 && i <= last; }
    return n;
}
void sound(ppu_context* ctx) { const auto ok = [](uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }; const uint32_t o = vm_read32(SOUNDS), t = ok(o) ? vm_read32(o) : 0, opd = ok(t) ? vm_read32(t + 0x1Cu) : 0; if (ok(opd)) { Frame f(ctx); f.call(vm_read32(opd), o); } }      /* a chosen row's */

/* ---- the page GAME ROOM ---- */
bool may_choose()      /* in the room; and who comes into a running match, before he has a car */
{
    if (off() || !in_room() || vm_read32(CLIENT) != 3u || my_place() < 0) return false; const uint32_t step = vm_read32(ROOM_STEP), state = vm_read32(STATE);
    return step >= 1u && step <= 2u && (state == 2u || (state == 9u && vm_read32(player((uint32_t)my_place()) + P_STATE) < 8u));
}
bool start_tab(uint32_t page) { const uint32_t t = page && vm_read32(page) == ROOM ? vm_read32(page + TABS) : 0; return t && !vm_read8(t + 0x4Au) && !vm_read8(t + 0x49u); }
void choose(bool on)
{
    if (on && vm_read32(AT_PC) > 1u) { tm_notice("WATCH\n\nONLY ONE PLAYER AT THIS PC CAN WATCH."); return; }
    if (on && !drivers()) { tm_notice("WATCH\n\nSOMEBODY HAS TO DRIVE."); return; }
    s_wish = on;
}
/* X on the page (its class's onSelect, 0x0044DEF4). On START the host begins the match: two may have chosen to watch in the same moment, or the last one who drives has left since. */
void (*s_select)(ppu_context*);
void select(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; if (s_on && start_tab(page) && in_room() && vm_read32(ROOM_STEP) < 3u && !drivers(true)) { bool host; { Frame f(ctx); host = f.call(0x002543E8u) & 0xFFu; } if (host) { fprintf(stderr, "[watch] nobody would drive: no start\n"); fflush(stderr); tm_notice("START\n\nSOMEBODY HAS TO DRIVE."); return; } }
    s_select(ctx);
}
uint32_t put8(uint32_t at, const char* s) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t put16(uint32_t at, const char* s) { uint32_t i = 0; do vm_write16(at + 2 * i, (uint8_t)s[i]); while (s[i++]); return at; }
void (*s_page)(ppu_context*);
void page_done(ppu_context* ctx)      /* the room's page, once a frame, behind everything the title has put into it (0x00455F68 clears the foot, 0x00455450 writes every line of the list anew) */
{
    static bool foot; const uint32_t page = (uint32_t)ctx->gpr[3]; s_page(ctx); drain(ctx); if (vm_read32(page) != ROOM || !vm_read32(page + FILM)) return;
    Frame f(ctx); const uint32_t room = put8(f.local(0), "_gameRoom"), legend = put8(f.local(0x10), "legend"), tri = put8(f.local(0x20), "tri"), text = put8(f.local(0x28), "triTxt");
    const bool here = start_tab(page), may = here && may_choose(); if (may || (foot && here)) { f.call(0x005E30CCu, page, room, legend, tri, may); f.call(0x005E30CCu, page, room, legend, text, may); }
    if (may) f.call(0x005DEBC8u, page, room, put8(f.local(0x30), "legend.triTxt"), put16(f.local(0x40), s_wish ? "DRIVE" : "WATCH"), 0); foot = may;
    if (const uint32_t on = s_on) { const uint32_t pane = put8(f.local(0x60), "_pane_start"), field = put8(f.local(0x70), "skillFld"), words = put16(f.local(0x80), "WATCHES") /* seven letters fit */; uint32_t line = 0;
        for (uint32_t i = 0; i + 1u < vm_read8(MOST) && i < PLACES; i++) { if ((int32_t)vm_read32(player(i) + P_STATE) < 2) continue; char n[12]; snprintf(n, sizeof n, "line%u", line++); if (on >> i & 1u) f.call(0x005E0340u, page, room, pane, put8(f.local(0xA0), n), field, words); } }
}

/* ---- once a frame ---- */
void bits()      /* both bits for all who watch, on every PC: the title makes a place's record anew when somebody takes it */
{
    for (uint32_t i = 0; i < PLACES; i++) { const bool on = s_on >> i & 1u; if (!on && !(s_wrote >> i & 1u)) continue; const uint32_t a = player(i) + P_BITS; const uint8_t v = vm_read8(a), w = on ? v | OUT | NO_SCORE : v & 0x3F; if (v != w) vm_write8(a, w); if (on) s_wrote |= 1u << i; else s_wrote &= ~(1u << i); }
}
void out(ppu_context* ctx)      /* the match runs: they are out of it on this PC, too, without waiting for the title's record of it (every 5 s). As its reader does it (0x00274DC0) */
{
    for (uint32_t i = 0; i < PLACES; i++) {
        if (!(s_on >> i & 1u) || is_out(i) || vm_read32(player(i) + P_STATE) != 12u || !(vm_read32(driver_of(i) + C_WHO) & 1u) || !vehicle(i)) continue; const uint32_t c = driver_of(i);
        { Frame f(ctx); f.call(0x000D446Cu, c); f.call(0x000D44FCu, c); } fprintf(stderr, "[watch] place %u is out of the match\n", i); fflush(stderr); }
}
void watch_log()
{
    static const bool on = tm_test_env("TM_WATCH_LOG") && atoi(tm_test_env("TM_WATCH_LOG")); static Clock::time_point next; const auto now = Clock::now(); if (!on || now < next) return; next = now + std::chrono::seconds(1);
    char b[240]; int k = 0; for (uint32_t i = 0; i < PLACES; i++) if (vm_read32(player(i) + P_STATE) > 1u || vm_read32(driver_of(i) + C_WHO) & 4u) k += snprintf(b + k, sizeof b - k, " %u:%u/%02X/%X%s", i, vm_read32(player(i) + P_STATE), vm_read8(player(i) + P_BITS), vm_read32(driver_of(i) + C_WHO), on_map(i) ? "+" : "");
    fprintf(stderr, "[watch] state %u/%u client %u, wish %d, watch %05X, view %d, follows %d (the title: %u, vehicle %u, way %u)%s\n", vm_read32(STATE), vm_read32(LEVEL) ? vm_read32(vm_read32(LEVEL) + 0x1C6Cu) : 0, vm_read32(CLIENT), s_wish, (uint32_t)s_on, tm_watch_view(), followed(), vm_read8(driver_of((uint32_t)std::max(my_place(), 0)) + 0x10u), vm_read8(CAMERA + 0x21u), vm_read32(CAMERA + 0x174u), b); fflush(stderr);
}
}   // namespace

/* ---- what the other two files use ---- */
int tm_watch_in::my_place() { const uint32_t p = vm_read32(ME), i = p >= PLAYERS ? (p - PLAYERS) / P_SIZE : PLACES; return i < PLACES && (int8_t)vm_read8(OWNER + i) == (int32_t)vm_read32(NUMBER) ? (int)i : -1; }

bool     tm_watching(void) { return s_wish && in_room(); }
bool     tm_watches(uint32_t i) { return i < PLACES && (s_on >> i & 1u); }
bool     tm_watches_pc(uint32_t c) { for (uint32_t i = 0, on = s_on; on; i++, on >>= 1) if (on & 1u && vm_read8(OWNER + i) == c) return true; return false; }
uint32_t tm_watchers(uint8_t*) { return 0; }      /* seat 16 is not built (plan_eighteen.md) */
static bool view_now()
{
    if (!s_wish || vm_read32(CLIENT) != 6u || !match_runs()) return false; const int me = my_place(); if (me < 0 || !(s_on >> me & 1u) || !is_out((uint32_t)me) || !vm_read8(driver_of((uint32_t)me) + C_GONE)) return false;
    const uint32_t v = vehicle((uint32_t)me); return !v || !(vm_read32(v + V_ON_MAP) >> 30 & 1u);
}
bool     tm_watch_bare(void)      /* also in the match's last picture, when its end is said */
{
    if (!s_wish || vm_read32(CLIENT) != 6u || !vm_read32(LEVEL)) return false; const int me = my_place(); if (me < 0 || !(s_on >> me & 1u)) return false; const uint32_t v = vehicle((uint32_t)me); return !v || !(vm_read32(v + V_ON_MAP) >> 30 & 1u);
}
bool     tm_watch_in::last_picture() { return vm_read32(STATE) == 12u && tm_watch_bare(); }
bool     tm_watch_view(void) { return view_now() || last_picture(); }
int      tm_watch_alone(void)
{
    if (!s_on || !in_room() || vm_read32(STATE) != 9u) return -1; int who = -1; bool bots = false;
    for (uint32_t i = 0; i < drivers_most(); i++) { const uint32_t s = vm_read32(player(i) + P_STATE), w = vm_read32(driver_of(i) + C_WHO); if (s != 12u && s != 13u) continue; if (w & 2u) bots |= !(w & 4u); else if (w & 1u) { if (!(s_on >> i & 1u)) return -1; if (w & 4u) who = (int)i; } }
    return bots ? who : -1;
}
static void test_hit(ppu_context* ctx)      /* the title's own way: the routine of the car that is hit (its class, +0x14) gets the blow */
{
    static const char* const file = tm_test_env("TM_WATCH_HIT"); static Clock::time_point next; const auto now = Clock::now(); if (!file || now < next) return; next = now + std::chrono::milliseconds(200);
    FILE* const h = fopen(file, "rb"); if (!h) return; unsigned who = 99, by = 99; const int n = fscanf(h, "%u %u", &who, &by); fclose(h); remove(file); if (n == 2 && who == 99u) { tm_watch_bots_die(by != 0); return; } if (n != 2 || !seat((int)who) || !seat((int)by)) return;
    const uint32_t v = vehicle(who), from = vehicle(by); if (!v || !from) return; Frame f(ctx); const uint32_t e = f.local(0x100); memset(vm_base + e, 0, 0x80); const uint32_t opd = vm_read32(vm_read32(v) + 0x14u); if (opd < 0x10000u) return;
    vm_write32(e, 0x461C4000u /* 10000 points */); vm_write32(e + 8, from); vm_write32(e + 0xC, from + 0x2D40u); vm_write32(e + 0x18, 0x3C23D70Au); if (vm_read32(v + V_NODE)) { const uint32_t at = f.call(vm_read32(vm_read32(vm_read32(v) + 0x10u)), v) & ~15u; if (at >= 0x10000u) memcpy(vm_base + e + 0x30, vm_base + at, 16); }
    vm_write16(e + 0x50, 0x21); vm_write8(e + 0x52, 0xFF); vm_write8(e + 0x54, 0xFF); vm_write8(e + 0x57, 0xB0); f.call(vm_read32(opd), v, e); fprintf(stderr, "[watch] test: player %u is hit by player %u\n", who, by); fflush(stderr);
}
void     tm_watch_hook(void)
{
    np_vlan_side_to(NP_VLAN_WATCH, heard); s_page = (void (*)(ppu_context*))ppu_lookup_function(0x00458A48u); if (s_page) ppu_register_function(0x00458A48u, page_done);      /* called through its class only */
    s_select = (void (*)(ppu_context*))ppu_lookup_function(0x0044DEF4u); if (s_select) ppu_register_function(0x0044DEF4u, select);      /* the same */
    keys_hook(); tm_watch_bots_hook(); tm_watch_words_hook();
}
void     tm_watch_frame(ppu_context* ctx)
{
    static bool was; static Clock::time_point next; static bool said; static int tested;
    if (!in_room()) { if (was) { was = false; s_on = 0; bits(); s_told = false; tested = 0; keys_frame(false); cam_frame(ctx, false); draw_frame(ctx, false); } if (const uint32_t p = vm_read32(ME); p < PLAYERS || p > PLAYERS + PLACES * P_SIZE) tm_watch_ask(false); return; }      /* not one of the places: he is out of the room, and in no match offline either */
    if (!was) { was = true; s_on = 0; memset(s_owner, -1, sizeof s_owner); std::lock_guard<std::mutex> hold(s_lock); s_said_n = 0; }
    for (uint32_t i = 0; i < PLACES; i++) { const int8_t c = (int8_t)vm_read8(OWNER + i); if (c != s_owner[i]) { s_owner[i] = c; set(i, false, ", somebody else's now"); } }
    static const bool test = tm_test_env("TM_TEST_WATCH") && !strcmp(tm_test_env("TM_TEST_WATCH"), "room"); if (test && tested < 60 && may_choose() && drivers() && ++tested == 60) choose(true);
    listen(); const int me = my_place(); if (me >= 0) set((uint32_t)me, s_wish, ", this player");
    const auto now = Clock::now(); if (s_wish || s_told) if (s_wish != said || !s_told || now >= next) { said = s_wish; s_told = true; next = now + std::chrono::seconds(2); tell(); }
    bits(); if (s_on && match_runs()) out(ctx); if (match_runs()) test_hit(ctx);
    const bool view = view_now(); keys_frame(view); if (!view && last_picture()) cam_end(ctx); else cam_frame(ctx, view); draw_frame(ctx, view); watch_log();
}
void     tm_watch_ask(bool)      /* he goes into another room, or is in none: the wish does not come along. With the bits the title would ask for its own seat of those who watch (0x002556C0): no place, no car, not counted.
                                   Outside of a room ME is not one of the places: the title takes the record along into one of its own (0x01608880), bits and all, some pictures after he has left. The seat itself is the record behind the places */
{
    s_wish = false; const uint32_t p = vm_read32(ME); if (p >= 0x10000u && p < 0xC0000000u) { const uint8_t v = vm_read8(p + P_BITS); if (v & (OUT | NO_SCORE)) { vm_write8(p + P_BITS, v & 0x3F); fprintf(stderr, "[watch] who leaves drives in the next room\n"); fflush(stderr); } }
}
int      tm_watch_seats(uint32_t) { return 0; }
uint8_t  tm_watch_room(void) { return 0; }
void     tm_watch_buttons(ppu_context* ctx, uint32_t page)
{
    if (!start_tab(page) || !may_choose()) return; bool pressed; { Frame f(ctx); pressed = f.call(0x005CDC68u, vm_read32(page + 0xCu) + 0xB4u, TRIANGLE, 1) & 0xFFu; }
    if (pressed) { sound(ctx); choose(!s_wish); }
}
void     tm_watch_page(ppu_context*, uint32_t) {}      /* too early in the frame: page_done() */
bool     tm_watch_swallow(ppu_context*) { return false; }

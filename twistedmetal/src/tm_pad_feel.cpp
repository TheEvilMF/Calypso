// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * A DualSense feels the car (tm_pad_feel.h): once a picture the cars of this PC's players are looked at, and what the triggers and the light bar should do goes to
 * cellPad_feel. A pause, a menu, a loading screen: nothing is said, and half a second later the triggers are loose (pad_hid.c). Nothing is read for players with another
 * controller, or with TRIGGER EFFECTS and LIGHT BAR off. It also has the touch pad (the radar becomes the big map, and back) and says once when a battery runs low.
 * TM_PAD_FEEL=0: none of it. TM_PAD_FEEL_LOG=1: a line with every shot, hit and change of roles.
 */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_pad_feel.h"
#include "../../ps3recomp/libs/input/cellPad.h"
using namespace tmfeel;

uint32_t tm_mouse_act(int a, int layout);      /* tm_mouse.cpp: which buttons do what in the game's three control layouts */

namespace {
constexpr uint32_t LOCAL = 0x01695300u, PLAYERS = 0x01695380u, PLAYER = 0x200u, PLAYER_SIDE = 0x50u, PLAYER_PLAYS = 0x104u, LAYOUT = 0x00FCAC40u, VEHICLES = 0x012BB0F0u, MODE = 0x016519D5u, GAME_TIME = 0x017DFD70u;
constexpr uint32_t V_MOST = 0x10, V_HEALTH = 0x28, V_TYPE = 0x68, V_KIND = 0x94, V_LIST = 0x168, V_GUN = 0x300, V_TURBO = 0x3E3C, V_PLAYER = 0x41F0, V_LIFE = 0x4CE0, P_PAD = 0x9524;
constexpr uint32_t L_CHOSEN = 8, L_FIRST = 0x20, W_ID = 0xD0, W_AMMO = 0x11C, W_INDEX = 0x124, G_NEXT = 0x170;      /* of a list, of a weapon, of the gun: when it may fire again */
constexpr uint32_t HUDS = 0x00FBB020u, HUD = 0x24A0u, RADAR = 0xF0u, RADAR_SIZE = 0x190, RADAR_LENT = 0x194 /* the mode has changed it for the moment */, RADAR_ON = 0x19C, BIG_MAP = 4, MESSAGES = 0x00F3F0A8u, NO_TEXT = 0x00CFB000u;

bool there(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
double rd(uint32_t a) { const uint64_t v = vm_read64(a); double d; memcpy(&d, &v, 8); return d; }

struct Seat { Player feels; uint32_t car = 0, weapon = 0, index = 0; int ammo = 0; float gun_next = 0; int roles = -1; double since = 0; bool wrecked = false; uint32_t touches = 0; bool counts = false, told_low = false; uint32_t small = 2; } s_seat[4];
bool s_log;

Role role_of(uint32_t button, int layout)
{
    static const struct { int act; Role role; } k[] = { { PAD_ACT_FIRE, FIRE }, { PAD_ACT_SIDEARM, SIDEARM }, { PAD_ACT_SPECIAL, SPECIAL }, { PAD_ACT_GAS, GAS }, { PAD_ACT_REVERSE, REVERSE }, { PAD_ACT_BRAKE, BRAKE } };
    for (const auto& i : k) if (button & tm_mouse_act(i.act, layout) & 0xFFFFu) return i.role;
    return NOTHING;
}
uint32_t car_of(uint32_t plays)      /* the vehicle of a player's record */
{
    for (uint32_t i = 0; i < TM_DRIVERS; i++) { const uint32_t v = vm_read32(VEHICLES + 4u * i); if (there(v) && vm_read32(v + V_PLAYER) == plays) return v; }
    return 0;
}
void feel(ppu_context* ctx, uint32_t port, uint32_t person, uint32_t plays, int feels, uint16_t lt, uint16_t rt)
{
    Seat& s = s_seat[port]; const uint32_t v = car_of(plays); if (!v) { s.car = 0; return; }      /* in somebody's turret, or not yet in the world: loose, his own colour */
    Now n; static const auto t0 = std::chrono::steady_clock::now(); n.t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const bool heli = vm_read8(v + V_KIND) == 2; const uint32_t l = vm_read32(LAYOUT + 4u * port); const int layout = heli || l > 2 ? 0 : (int)l;
    const TmNewCar* ours = tm_newcar_of(v); n.car = ours ? ours->entry->number : vm_read32(v + V_TYPE);
    n.left = role_of(lt, layout); n.right = role_of(rt, layout); n.plays = !cellPad_port_drives_hook || cellPad_port_drives_hook(port);
    const float most = rf(v + V_MOST), has = rf(v + V_HEALTH); n.health = most > 0 ? std::clamp(100.0 * has / most, 0.0, 100.0) : 100; n.wrecked = (int32_t)vm_read32(v + V_LIFE) < 0 || !(has > 0); n.turbo = vm_read8(v + V_TURBO) != 0;
    const uint8_t mode = vm_read8(MODE); if (const uint32_t side = vm_read32(person + PLAYER_SIDE); mode >= 3 && mode <= 6 && side < 2) n.side = (int)side;

    if (s.car != v || n.wrecked || s.wrecked) s.since = n.t; s.car = v; s.wrecked = n.wrecked;
    const bool same = n.t - s.since > .4;      /* a new car's numbers are set in its first moments: no shots */
    const float next = rf(v + V_GUN + G_NEXT), was = s.gun_next; if (same && next > was) { n.gun_shot = true; n.gun_gap = next - rd(GAME_TIME); if (next - was < 1.6 * n.gun_gap) n.gun_gap = next - was; /* from shot to shot, as it really goes */ } s.gun_next = next;
    const uint32_t at = vm_read32(v + V_LIST + L_CHOSEN), w = at < 32 ? vm_read32(v + V_LIST + L_FIRST + 4 * at) : 0;
    if (there(w)) {
        n.weapon = vm_read32(w + W_ID); const uint32_t index = vm_read32(w + W_INDEX); n.ammo = (int)vm_read32(w + W_AMMO);
        if ((feels & PAD_FEELS_TRIGGERS) && n.ammo <= 0) { Frame f(ctx); n.ammo = (int)f.call(0x00329F34u, w); }      /* the game's own answer: a match without end of ammunition says 99 */
        n.shot = same && s.weapon == w && (index != s.index || n.ammo < s.ammo); s.weapon = w; s.index = index; s.ammo = n.ammo; }
    else { s.weapon = 0; n.ammo = 0; }
    const float health_was = (float)s.feels.health; const pad_feel f = s.feels.step(n); cellPad_feel(port, &f);
    if (s_log) {
        const int roles = n.left | n.right << 4 | layout << 8 | n.plays << 12;
        if (roles != s.roles) fprintf(stderr, "[feel] %.3f player %u: car %u, layout %d, L2 role %d, R2 role %d%s\n", n.t, port + 1, n.car, layout, n.left, n.right, n.plays ? "" : ", a page is before him"); s.roles = roles;
        if (n.gun_shot) fprintf(stderr, "[feel] %.3f player %u: gun, next shot in %.3f s\n", n.t, port + 1, n.gun_gap);
        if (n.shot) fprintf(stderr, "[feel] %.3f player %u: weapon %u fired, %d left\n", n.t, port + 1, n.weapon, n.ammo);
        if (s.feels.flash_at == n.t) fprintf(stderr, "[feel] %.3f player %u: hit, %.1f -> %.1f %%%s\n", n.t, port + 1, health_was, n.health, n.wrecked ? ", wrecked" : ""); }
}
/* The touch pad, or a button or key with MAP: the radar's fifth size, the big map in the middle, that the pause page has under Toggle Radar; again: what it was before. */
void touch(uint32_t port, uint32_t person_no)
{
    Seat& s = s_seat[port]; const uint32_t n = cellPad_touch_presses(port) + cellPad_act_presses(port, PAD_ACT_MAP); const bool pressed = s.counts && n != s.touches; s.touches = n; s.counts = true;
    if (!pressed || (cellPad_port_drives_hook && !cellPad_port_drives_hook(port))) return;
    const uint32_t r = HUDS + person_no * HUD + RADAR, size = vm_read32(r + RADAR_SIZE); if (!vm_read32(r + RADAR_ON) || vm_read8(r + RADAR_LENT) || size > BIG_MAP) return;
    if (size != BIG_MAP) { s.small = size; vm_write32(r + RADAR_SIZE, BIG_MAP); } else vm_write32(r + RADAR_SIZE, s.small < BIG_MAP ? s.small : 2u);
    if (s_log) fprintf(stderr, "[feel] player %u: big map, radar %u -> %u\n", port + 1, size, vm_read32(r + RADAR_SIZE));
}
/* One sentence beside the radar, as the game's own messages there: once, and again only after the pad was charged. */
void battery(ppu_context* ctx, uint32_t port)
{
    Seat& s = s_seat[port]; int cable = 0; const int left = cellPad_battery(port, &cable); if (left < 0) return;
    if (cable || left > 30) { s.told_low = false; return; } if (s.told_low || left > 10) return;
    const uint32_t m = vm_read32(MESSAGES); if (!there(m)) return; s.told_low = true;
    Frame f(ctx, 0x400u); const uint32_t text = f.local(0x100u); uint32_t a = text; for (const char* c = "Controller battery low"; ; c++, a += 2) { vm_write16(a, (uint16_t)*c); if (!*c) break; }
    const uint64_t r[] = { m, text, NO_TEXT, 0, port, 0, ~0ull, ~0ull }; for (int i = 0; i < 8; i++) ctx->gpr[3 + i] = r[i];
    for (int i = 1; i < 4; i++) ctx->fpr[i] = -1.0; for (uint32_t i = 0; i < 4; i++) vm_write64(f.sp + 0x70u + 8u * i, 0);
    f.run(0x0013D6ACu); fprintf(stderr, "[feel] player %u: his controller's battery is at %d %%\n", port + 1, left);
}
}   // namespace

void tm_pad_feel_frame(ppu_context* ctx)
{
    static const bool off = getenv("TM_PAD_FEEL") && getenv("TM_PAD_FEEL")[0] == '0'; if (off) return;
    s_log = [] { static const bool l = getenv("TM_PAD_FEEL_LOG") != nullptr; return l; }();
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t person = vm_read32(LOCAL + 4u * i); if (person < PLAYERS || person >= PLAYERS + TM_DRIVERS * PLAYER) continue;
        const uint32_t plays = vm_read32(person + PLAYER_PLAYS); if (!there(plays)) continue; const uint32_t port = vm_read32(plays + P_PAD); if (port > 3) continue;
        const int kind = cellPad_port_kind(port); touch(port, i); if (kind != 2 && kind != 3) { s_seat[port].car = 0; continue; }      /* DualShock 4, DualSense */
        uint16_t lt = 0, rt = 0; const int feels = cellPad_feels(port, &lt, &rt); if (feels) feel(ctx, port, person, plays, feels, lt, rt); else s_seat[port].car = 0;
        battery(ctx, port);
    }
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_aim.cpp - the mouse in every view that aims, and on the weapons a player steers himself.
 *
 * The title knows only sticks: how far the stick is tilted is how fast the aim turns. Here the mouse's counts go straight into the angle:
 * 0.07 degrees a count at 100 % (as behind the car, tm_look.cpp), at every picture rate, within the title's own limits. The stick keeps doing what it did.
 *
 *   an aim          Reaper's sight, Talon's gunner, both turrets of a Juggernaut's trailer, how high Shadow's coffin flies: N counts = N times the angle, at once
 *   a weapon that   the Nuke missile, Vermin's rat rocket, Sweet Tooth's baby head, the gurney: the title's limit on how fast it turns stays (it is part of the
 *   flies           balance, and all others see the weapon fly). The mouse says how far it is to turn from here, this file holds the stick for it.
 *
 * Only for the player with the keyboard and mouse (pad 0). TM_MOUSE_AIM=0: as before, the mouse is a stick. TM_AIM_LOG=1: what is aimed, four times a second. */
#ifndef TM_AIM_BENCH
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstring>
#include "tm_guest.h"
#include "tm_rate.h"
#include "../../ps3recomp/libs/input/cellPad.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

void func_002D4438_lifted(ppu_context* ctx);    /* (sight, player here, car's rows): Reaper's sight: angles, zoom, camera */
void func_002E5C58_lifted(ppu_context* ctx);    /* (Talon's gun): the gunner turns it */
void func_001632F0_lifted(ppu_context* ctx);    /* (truck): the turret of its first seat */
void func_001631C0_lifted(ppu_context* ctx);    /* (truck): the turret of its second seat */
void func_002E3B38_lifted(ppu_context* ctx);    /* (Shadow's special): the coffin on its launcher */
void func_000E14C8_lifted(ppu_context* ctx);    /* (weapon): the Nuke missile turns */
void func_002D8AE8_lifted(ppu_context* ctx);    /* (weapon): the ridden rat rocket turns */
void func_0034F7A0_lifted(ppu_context* ctx);    /* (weapon): the baby head turns */
void func_002CD840_lifted(ppu_context* ctx);    /* (weapon): the gurney drives and turns */

namespace aim {
constexpr double SIDE_RIGHT = 1, UP_UP = -1, SIGHT_RIGHT = -1, SIGHT_UP = 1, GUN_RIGHT = -1, GUN_UP = 1, SEAT_RIGHT = 1, SEAT_UP = 1, SEAT2_RIGHT = 1, SEAT2_UP = 1;      /* which way the title counts */
constexpr double PER_COUNT = 0.07 /* degrees */, RAD = 57.29577951308232;
constexpr uint32_t PICTURE = 0x017DFE60, DT_A = 0x017DFD88, DT_B = 0x017DFD94, PLAYERS = 0x01695380 /* 0x200 each, +0x104: the controller's object */;
constexpr uint32_t V_NODE = 8, V_KIND = 0x94, V_PLAYER = 0x41F0, V_CONTROL = 0x4CDC, P_FLAGS = 0x8E94 /* 0x10 this PC's, 2 the computer */, P_PAD = 0x9524;
constexpr uint32_t W_CAR = 0x3CC, W_TIME = 0x8CC, W_TIME_ALL = 0x8D0, W_BY_CAR = 0x8C4, W_BY_HELI = 0x8C8, W_UP = 0x180, W_SIDE_NOW = 0xA74, W_UP_NOW = 0xA78, W_UP_TURN = 0xA98, W_SIDE_TURN = 0xA9C, C_UP = 0x3C, C_SIDE = 0x40, C_TIGHT = 0x74;

bool ok(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
double num(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void put(uint32_t a, double d) { const float f = (float)d; uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }
double seconds() { return (double)((float)num(DT_A) * (float)num(DT_B)); }
bool on() { static const bool v = [] { const char* e = getenv("TM_MOUSE_AIM"); return !e || *e != '0'; }(); return v; }
bool mine(uint32_t car)
{
    if (!ok(car)) return false;
    const uint32_t p = vm_read32(car + V_PLAYER); return ok(p) && vm_read32(p + P_PAD) == 0 && (vm_read32(p + P_FLAGS) & 0x12) == 0x10;
}
bool sits(uint32_t seat_player) { const uint32_t p = vm_read32(seat_player), c = ok(p) ? vm_read32(p + 0x104) : 0; return ok(c) && vm_read32(c + P_PAD) == 0; }

/* The way of the mouse since the picture before, in degrees to the right and up. What it did before the view was there is not for the view. */
double s_all[2]; volatile ULONGLONG s_took;
bool take(double& right, double& up)
{
    static uint32_t picture; static ULONGLONG at; static double r, u; static bool plays;
    const uint32_t n = vm_read32(PICTURE); const ULONGLONG now = GetTickCount64();
    if (!at || n != picture) {
        plays = cellPad_mouse_aim(&r, &u) != 0; if (!at || now - at > 250) r = u = s_all[0] = s_all[1] = 0;
        s_all[0] += r; s_all[1] += u; r *= PER_COUNT; u *= PER_COUNT; picture = n; s_took = at = now; }
    right = r; up = u; return plays;
}
void tell(const char* what, double side, double up)
{
    static const bool log = getenv("TM_AIM_LOG") != nullptr; static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (!log || now - last < 250) return;
    last = now; const uint32_t v = vm_read32(0x01A41570); double h = 0, p = 0;
    if (ok(v)) { h = std::atan2(num(v + 0x2F0), num(v + 0x2F4)) * RAD; p = std::asin(std::clamp(num(v + 0x2F8), -1.0, 1.0)) * RAD; }
    fprintf(stderr, "[aim] %s: counts %.0f %.0f, aim %.2f %.2f, camera %.2f %.2f\n", what, s_all[0], s_all[1], side, up, h, p); fflush(stderr);
}
/* The last 3 degrees before an end get slower the nearer it is; back again at once. The same way at every picture rate (steps add up exactly). */
double soft(double step, double room)
{
    constexpr double S = 3; const double a = std::abs(step), plain = std::max(room, 0.0) - S; if (a <= plain) return step;
    const double d = plain > 0 ? plain + S * (1 - std::exp((plain - a) / S)) : (S + plain) * (1 - std::exp(-a / S)); return step < 0 ? -d : d;
}
/* The title's own code runs once with this much more in one of its inputs. */
struct Lent { uint32_t at, was; Lent(uint32_t a, double v) : at(a), was(vm_read32(a)) { put(a, v); } ~Lent() { vm_write32(at, was); } };

/* ---- weapons that fly ---- */
struct Want { double left = 0; bool on = false; };      /* how far it is still to turn, radians */
uint32_t s_weapon; ULONGLONG s_at; Want s_side, s_up; volatile ULONGLONG s_steers;
/* The stick that brings it there without going past: now = how fast it turns, 0..1 of the most; full = the most, radians a second. The title follows the
 * stick with 1.2 to 1.5 (gurney: 2.1 to 3) of the way a second. */
double hold(Want& w, double now, double full, double follows, double most)
{
    constexpr double T = 0.2; if (std::abs(w.left) < 0.003 / RAD && std::abs(now) < 0.0005) w = {};
    return w.on ? std::clamp(now + (w.left / (T * T * full) - 2 * now / T) / follows, -most, most) : 0;
}
double stick(double u, double most) { u /= most; return u < 0 ? -std::sqrt(-u) : std::sqrt(u); }      /* the title squares it */
void steer(ppu_context* ctx, void (*body)(ppu_context*), uint32_t control, double up_most /* degrees; 0: only to the side */, const char* what)
{
    const uint32_t w = (uint32_t)ctx->gpr[3]; const ULONGLONG now = GetTickCount64(); double r, u;
    if (w != s_weapon || now - s_at > 250) { s_side = s_up = {}; s_weapon = w; }
    s_at = now; const bool plays = take(r, u); const double dt = seconds();
    if (!plays || !ok(control) || dt <= 0) { body(ctx); drain(ctx); return; }
    const double cap = 60 / RAD; if (r != 0) { s_side.on = true; s_side.left = std::clamp(s_side.left + r / RAD, -cap, cap); } if (u != 0 && up_most > 0) { s_up.on = true; s_up.left = std::clamp(s_up.left + u / RAD, -cap, cap); }
    if (std::abs(num(control + C_SIDE)) > 0.05) s_side = {};
    if (std::abs(num(control + C_UP)) > 0.05) s_up = {};      /* the keys and the stick go first */
    const double tight = up_most == 0 && num(control + C_TIGHT) != 0 ? 2 : 1, follows = up_most > 0 ? 1.35 : 2.5, side = num(w + W_SIDE_TURN), updown = num(w + W_UP_TURN);
    if (up_most > 0 && s_up.on) { const double a = num(w + W_UP) * RAD; if ((s_up.left > 0 && a >= up_most - 0.1) || (s_up.left < 0 && a <= 0.1 - up_most)) s_up.left = 0; }
    { const bool a = s_side.on, b = s_up.on; const double us = a ? hold(s_side, num(w + W_SIDE_NOW) * SIDE_RIGHT, side * 30, follows, tight) : 0, uu = b ? hold(s_up, num(w + W_UP_NOW) * UP_UP, updown * 30, follows, 1) : 0;
      const uint32_t was_side = vm_read32(control + C_SIDE), was_up = vm_read32(control + C_UP);
      if (a) put(control + C_SIDE, stick(us, tight) * SIDE_RIGHT); if (b) put(control + C_UP, stick(uu, 1) * UP_UP);
      body(ctx); drain(ctx);
      if (a) vm_write32(control + C_SIDE, was_side); if (b) vm_write32(control + C_UP, was_up); }
    const double part = tm_rate_part(1.0);
    if (s_side.on) s_side.left -= num(w + W_SIDE_NOW) * SIDE_RIGHT * side * part; if (s_up.on) s_up.left -= num(w + W_UP_NOW) * UP_UP * updown * part;
    tell(what, num(w + 0x188) * RAD, num(w + W_UP) * RAD);
}
uint32_t held_by(uint32_t w)      /* what the owner holds the weapon with: his car's controls or his helicopter's */
{
    const uint32_t car = vm_read32(w + W_CAR); if (!mine(car) || num(w + W_TIME_ALL) - 2 < num(w + W_TIME)) return 0;      /* near the end of its range nobody steers it */
    const uint32_t kind = vm_read8(car + V_KIND); return kind == 1 ? vm_read32(w + W_BY_CAR) : kind == 2 ? vm_read32(w + W_BY_HELI) : 0;
}
}      /* namespace aim */

bool tm_aim_on(void) { return aim::on() && GetTickCount64() - aim::s_took < 250; }      /* one of the functions below takes the mouse now; where none runs it stays a stick */
bool tm_aim_steers(void) { return GetTickCount64() - aim::s_steers < 250; }

/* +0x340 to the side, +0x344 up, +0x33C the picture's height, all degrees. Finer with the zoom: as much of the picture for a count as in the car. */
void func_002D4438(ppu_context* ctx)
{
    using namespace aim; const uint32_t s = (uint32_t)ctx->gpr[3]; double r, u;
    if (on() && (uint32_t)ctx->gpr[4] == 0 && take(r, u)) {
        const double k = std::min(1.0, std::tan(num(s + 0x33C) / 2 / RAD) / 0.358352);
        if (r != 0) put(s + 0x340, num(s + 0x340) + r * k * SIGHT_RIGHT); if (u != 0) { const double at = num(s + 0x344); put(s + 0x344, at + soft(u * k * SIGHT_UP, u > 0 ? num(0x00F49610) - at : at - num(0x00F4960C))); }
        tell("sight", num(s + 0x340), num(s + 0x344)); }
    func_002D4438_lifted(ctx);
}
/* +0x340 0..1 = 180 degrees to the side, +0x344 0..1 = 80 up and down: the title's own sum here (0.6981) knows only the mount, 40 degrees; clip 166 of
 * cars/heli lifts the guns on the mount (locators 2103 to 2105) and the camera behind them by as much again, -40 to 40.
 * The title opens the view with the clip in its middle (001D72E8: 0.5) and +0x344 at 0.3, so the first step up or down threw guns and camera 16 degrees
 * down. For the player with keyboard and mouse +0x344 begins where the clip stands; a controller finds the title's own way. At the end of the arc the title turns the helicopter while the stick is held: so long as the mouse's way asks for. */
void func_002E5C58(ppu_context* ctx)
{
    using namespace aim; const uint32_t s = (uint32_t)ctx->gpr[3], heli = vm_read32(s + 0xD8); double r, u; const double dt = seconds();
    if (!on() || !mine(heli) || vm_read8(heli + V_KIND) != 2 || dt <= 0 || !take(r, u)) { func_002E5C58_lifted(ctx); return; }
    const uint32_t anim = vm_read32(heli + 0x5064), clip = anim + 0x55C;      /* the clip that lifts the guns: +4 loaded, +3 set by hand, +0xC its own speed, +0x10 where it stands */
    if (ok(anim) && vm_read32(clip + 4) && (vm_read8(clip + 3) || num(clip + 0xC) == 0)) {
        const double stands = num(clip + 0x10); if (stands >= 0 && stands <= 1 && std::abs(stands - num(s + 0x344)) > 1e-5) put(s + 0x344, stands); }
    static double turn, was; static ULONGLONG at; const ULONGLONG now = GetTickCount64(); const uint32_t node = vm_read32(heli + V_NODE); const double heading = ok(node) ? std::atan2(num(node + 0x20), num(node + 0x24)) * RAD : 0;
    if (now - at > 250) turn = 0; else if (turn != 0) { const double d = std::remainder(heading - was, 360.0); turn = turn * (turn - d) <= 0 ? 0 : turn - d; }
    at = now; was = heading; if (r * turn < 0) turn = 0;
    const uint32_t c = heli + 0x7B34; const double side = 180 * num(0x00F497A0), up = 80 * num(0x00F497A4), yaw = num(s + 0x340) * 180, room = (GUN_RIGHT > 0) == (r > 0) ? 180 - yaw : yaw;
    if (r != 0 && std::abs(r) > room) turn = std::clamp(turn + (r > 0 ? std::abs(r) - room : room - std::abs(r)), -90.0, 90.0);
    const double more = r != 0 ? r : turn != 0 ? (turn > 0 ? 0.01 : -0.01) : 0; const uint32_t was_side = vm_read32(c + 0x38), was_up = vm_read32(c + 0x34);
    if (more != 0 && side > 0) put(c + 0x38, num(c + 0x38) - GUN_RIGHT * more / (side * dt)); const double high = num(s + 0x344) * 80;
    if (u != 0 && up > 0) put(c + 0x34, num(c + 0x34) + GUN_UP * soft(u, u > 0 ? 80 - high : high) / (up * dt));
    func_002E5C58_lifted(ctx); drain(ctx); vm_write32(c + 0x38, was_side); vm_write32(c + 0x34, was_up);
    tell("gunner", num(s + 0x340) * 180, num(s + 0x344) * 80 - 40);
}
/* The stick's values stay in the truck for the others in the match; only the step of this picture is longer. Up and down: the title counts 100.5 degrees
 * (-68 to 32.5), but the clip it sets with them (13 of cars/trailer) lifts guns and camera by 60, -30 to 30: those are what the player sees and hits with. */
void func_001632F0(ppu_context* ctx)
{
    using namespace aim; const uint32_t t = (uint32_t)ctx->gpr[3]; double r, u; const double dt = seconds(), side = 360 * num(0x00F38218), up = 60 * num(0x00F3821C);
    if (!on() || !sits(t + 0xDD80) || dt <= 0 || side <= 0 || up <= 0 || !take(r, u) || (r == 0 && u == 0)) { func_001632F0_lifted(ctx); return; }
    const double high = num(t + 0xE654) * 60;      /* 0 = all the way up */
    { const Lent a(t + 0xDDE4, num(t + 0xDDE4) + SEAT_RIGHT * r / (side * dt)), b(t + 0xDDE8, num(t + 0xDDE8) + SEAT_UP * soft(u, u > 0 ? high : 60 - high) / (up * dt)); func_001632F0_lifted(ctx); drain(ctx); }
    tell("turret 1", num(t + 0xE650) * 360, 30 - num(t + 0xE654) * 60);
}
/* 0..1 both ways: how far the trailer's own animations 20 and 19 (cars/semi, object 1521) are along. Read in the file: 20 turns it once all the way
 * round in even steps, 360 degrees, with a stop where both ends meet; 19 goes 62 degrees up and down (-25 to 37). TM_AIM_ARC: another arc, for a try.
 * 00163880 moves the same turret a second time in the story and in one kind of event, but only in a truck a computer drives (+0xA9D4) and with what its
 * gunner's stick holds, never with the mouse: a player in the seat comes through here in every kind of match. */
void func_001631C0(ppu_context* ctx)
{
    using namespace aim; static const double arc = [] { const char* e = getenv("TM_AIM_ARC"); const double v = e ? atof(e) : 0; return v >= 30 && v <= 360 ? v : 360.0; }();
    const uint32_t t = (uint32_t)ctx->gpr[3]; double r, u; const double dt = seconds(), side = arc * num(0x00F38220), up = 62 * num(0x00F38224);
    if (!on() || !sits(t + 0xEA60) || dt <= 0 || side <= 0 || up <= 0 || !take(r, u) || (r == 0 && u == 0)) { func_001631C0_lifted(ctx); return; }
    const double high = num(t + 0xEDA4) * 62;
    { const Lent a(t + 0xEAC0, num(t + 0xEAC0) + SEAT2_RIGHT * r / (side * dt)), b(t + 0xEAC4, num(t + 0xEAC4) + SEAT2_UP * soft(u, u > 0 ? 62 - high : high) / (up * dt)); func_001631C0_lifted(ctx); drain(ctx); }
    tell("turret 2", num(t + 0xEDA0) * arc, num(t + 0xEDA4) * 62 - 25);
}
/* +0x150: how high the coffin is thrown, radians; two buttons move it. To the side it goes where the car stands, there the mouse turns the view. */
void func_002E3B38(ppu_context* ctx)
{
    using namespace aim; const uint32_t s = (uint32_t)ctx->gpr[3], car = vm_read32(s + 0x13C); double r, u;
    if (on() && mine(car) && vm_read8(car + 0x3D08) && vm_read32(s + 0x190) != 3 && take(r, u) && u != 0) {
        const double low = num(0x016A3C04), high = num(0x016A3C00); if (low < high) put(s + 0x150, std::clamp(num(s + 0x150) + u / RAD, low, high)); tell("coffin", 0, num(s + 0x150) * RAD); }
    func_002E3B38_lifted(ctx);
}

void func_000E14C8(ppu_context* ctx)
{
    using namespace aim; const uint32_t w = (uint32_t)ctx->gpr[3], c = on() ? held_by(w) : 0; if (!c) { func_000E14C8_lifted(ctx); return; }
    s_steers = GetTickCount64(); steer(ctx, func_000E14C8_lifted, c, 75, "missile");
}
void func_002D8AE8(ppu_context* ctx)
{
    using namespace aim; const uint32_t w = (uint32_t)ctx->gpr[3], c = on() ? held_by(w) : 0; if (!c) { func_002D8AE8_lifted(ctx); return; }
    steer(ctx, func_002D8AE8_lifted, c, 75, "rat rocket");
}
void func_0034F7A0(ppu_context* ctx)
{
    using namespace aim; const uint32_t w = (uint32_t)ctx->gpr[3], car = on() ? vm_read32(w + 0xC4C) : 0; if (!mine(car)) { func_0034F7A0_lifted(ctx); return; }
    s_steers = GetTickCount64(); steer(ctx, func_0034F7A0_lifted, vm_read32(car + V_CONTROL), num(0x00F4DAAC), "baby head");
}
void func_002CD840(ppu_context* ctx)
{
    using namespace aim; const uint32_t w = (uint32_t)ctx->gpr[3], car = on() ? vm_read32(w + W_CAR) : 0; if (!mine(car) || vm_read8(car + V_KIND) != 1) { func_002CD840_lifted(ctx); return; }
    steer(ctx, func_002CD840_lifted, vm_read32(w + W_BY_CAR), 0, "gurney");
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What a player's car does, felt in a DualSense's triggers and seen in its light bar (a DualShock 4: the light bar). tm_pad_feel.cpp reads the car once a picture;
// what follows from it is worked out here, without the game (tests/feel).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../../ps3recomp/libs/input/pad_ps.h"
#include "tm_newcars_list.h"

struct ppu_context;
void tm_pad_feel_frame(ppu_context* ctx);      // every picture of a running match, on the game's thread

namespace tmfeel {
// What a trigger is for this player just now: his control layout and his own buttons decide it.
enum Role { NOTHING, GAS, REVERSE, BRAKE, FIRE, SIDEARM, SPECIAL };
constexpr int ENDLESS = 99, NO_SIDE = -1;
// The game's weapon numbers.
constexpr uint32_t W_SPECIAL = 0, W_ALT_SPECIAL = 0x54, W_FIRE = 8, W_HOMING = 9, W_NAPALM = 10, W_POWER = 11, W_RICOCHET = 12, W_REMOTE = 14, W_STALKER = 15, W_SWARMER = 18, W_SNIPER = 19, W_SHOTGUN = 20;

struct Now {
    double t = 0;                              // seconds
    Role left = NOTHING, right = NOTHING;
    bool plays = true;                         // no page is before him
    uint32_t car = 0;                          // 900..927 (916 is the Dragula, 906 Mr. Slam)
    double health = 100;                       // percent
    bool wrecked = false, turbo = false;
    bool gun_shot = false; double gun_gap = 0; // the gun or side arm fired since the last picture; seconds until its next shot
    uint32_t weapon = W_FIRE; int ammo = 0; bool shot = false;      // the chosen weapon; it fired since the last picture
    int side = NO_SIDE;                        // 0 or 1 in a match of teams
};

inline pad_trigger push(int from, int force, int force2 = 0) { return { PAD_TRIG_PUSH, (u8)from, 9, (u8)force, (u8)force2, 0 }; }
inline pad_trigger breaks(int from, int to, int force) { return { PAD_TRIG_BREAK, (u8)from, (u8)to, (u8)force, 0, 0 }; }
inline pad_trigger shakes(int from, int force, double hz) { return { PAD_TRIG_SHAKE, (u8)from, 9, (u8)force, 0, (u8)std::clamp((int)(hz + .5), 4, 60) }; }
constexpr pad_trigger LOOSE = {};

struct Rgb { u8 r, g, b; };
// How a special attack shakes in the hand and what colours it has: two, in turn. The police car has the lights of the police.
struct Own { uint32_t car; double hz; Rgb a, b; };
constexpr Own OWN[] = {
    { 901, 40, { 255, 0, 0 }, { 255, 60, 60 } },        // Crimson Fury: a beam of red light
    { 902, 45, { 255, 70, 0 }, { 255, 160, 0 } },       // Reaper: the chain saw, burning
    { 905, 12, { 255, 90, 0 }, { 255, 20, 0 } },        // Sweet Tooth: fire
    { 912, 30, { 0, 0, 255 }, { 255, 0, 0 } },          // Outlaw: police
    { 917, 14, { 255, 255, 255 }, { 255, 0, 0 } },      // Meat Wagon: ambulance
    { 919, 16, { 130, 0, 255 }, { 40, 0, 120 } } };     // Shadow. The added cars: tm_newcars_list.h
constexpr Own ANY = { 0, 20, { 255, 130, 0 }, { 255, 40, 0 } };
inline Own own(uint32_t car) { for (const Own& o : OWN) if (o.car == car) return o; for (const TmNewCarEntry& e : k_newcar_list) if (e.number == car) return { car, e.pad.hz, { e.pad.a[0], e.pad.a[1], e.pad.a[2] }, { e.pad.b[0], e.pad.b[1], e.pad.b[2] } }; return ANY; }

// One player, over the time.
struct Player {
    double gun_at = -9, gun_gap = 0, shot_at = -9, special_at = -9, flash_at = -9, health = -1; bool heavy = false; uint32_t car = 0;

    pad_trigger trigger(Role r, const Now& n) const
    {
        switch (r) {
        case GAS: return n.turbo ? shakes(3, 2, 35) : push(1, 1, 3);
        case REVERSE: return push(1, 2, 5);
        case BRAKE: return push(1, 3, 6);
        case SIDEARM:      // in the rhythm the gun really has; a slow one has a point to break before each shot
            if (gun_gap > .3) return n.t - gun_at < .1 ? LOOSE : breaks(3, 5, 5);
            return gun_gap > 0 && n.t - gun_at < std::max(1.6 * gun_gap, .12) ? shakes(2, 6, 1 / gun_gap) : push(2, 2);
        case SPECIAL: case FIRE: {
            const bool special = r == SPECIAL || n.weapon == W_SPECIAL || n.weapon == W_ALT_SPECIAL;
            if (special && n.t - special_at < .7) return shakes(0, 7, own(n.car).hz);
            if (n.t - shot_at < .12) return shakes(0, heavy ? 8 : 5, 25);      // the recoil
            if (r == FIRE && n.ammo <= 0) return LOOSE;
            if (special) return breaks(2, 7, 8);
            switch (n.weapon) {
            case W_POWER: case W_SNIPER: return breaks(2, 6, 8);
            case W_SHOTGUN: return breaks(3, 5, 8);
            case W_NAPALM: case W_REMOTE: return breaks(4, 7, 4);              // thrown, dropped
            case W_SWARMER: return breaks(4, 5, 4);
            default: return breaks(3, 5, 6); } }
        default: return LOOSE; }
    }
    Rgb light(const Now& n) const
    {
        const auto turn = [&](double hz) { return std::fmod(n.t * hz, 1.0) < .5; };
        if (n.wrecked) return { 40, 0, 0 };
        if (n.t - flash_at < .12) return { 255, 255, 255 };
        if (n.t - special_at < 1.6) { const Own o = own(n.car); return turn(2.5) ? o.a : o.b; }
        if (n.health < 20) return turn(1.5) ? Rgb{ 255, 0, 0 } : Rgb{ 60, 0, 0 };      // the last fifth, in every kind of match
        if (n.side == 0) return { 0, 50, 255 };
        if (n.side == 1) return { 255, 90, 0 };
        u8 c[3]; pad_ps_health(n.health, c); return { c[0], c[1], c[2] };
    }
    pad_feel step(const Now& n)
    {
        if (n.car != car) { *this = Player{}; car = n.car; }      // another car: another gun
        if (n.gun_shot) { gun_at = n.t; if (n.gun_gap > .02 && n.gun_gap < 5 && std::fabs(n.gun_gap - gun_gap) > .2 * gun_gap) gun_gap = n.gun_gap; }      // a picture more or less is no other rhythm
        if (n.shot) { shot_at = n.t; heavy = n.weapon == W_POWER || n.weapon == W_SHOTGUN || n.weapon == W_SNIPER; if (n.weapon == W_SPECIAL || n.weapon == W_ALT_SPECIAL) special_at = n.t; }
        if (n.wrecked) special_at = shot_at = gun_at = -9;
        // a hit: one flash, never more than two in a second, whatever rains down on him
        if (health >= 0 && n.health < health - 1 && !n.wrecked && n.t - flash_at > .5) flash_at = n.t;
        if (health < 0 || n.health > health || n.t - flash_at < .2 || n.health < health - 1) health = n.health;
        pad_feel f{}; const Rgb c = light(n); f.light = 1; f.r = c.r; f.g = c.g; f.b = c.b;
        if (n.plays && !n.wrecked) { f.lt = trigger(n.left, n); f.rt = trigger(n.right, n); }
        return f;
    }
};
}   // namespace tmfeel

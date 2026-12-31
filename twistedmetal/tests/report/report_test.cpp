// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Matches without the game for src/tm_report_core.cpp: every PC sends what the title's PCs send, over a line that is late, loses packets, holds them back and gives them out in one bundle, twice or in the wrong order.
 * An honest match, played as hard as the rules let one play, must give no line "saw" at all; one cheater of each kind must be found, and nobody else. python -I tests/report/report_test.py */
#define _CRT_SECURE_NO_WARNINGS
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include "tm_report_core.h"
using namespace tm_report;

namespace {
enum Cheat { HONEST, GOD_FRAME /* health full in every picture */, GOD_TITLE /* the title's own switch: no hit counts */, GOD_FREEZE /* a trainer that writes the health back twice a second */, C_SPEED, C_CLOCK, C_AMMO, C_FREEZES, C_RATE, C_TURBO, CHEATS };
const char* const CHEAT[] = { "honest", "god every frame", "god of the title", "god twice a second", "speed", "clock x1.5", "endless rockets", "endless freezes", "no pause between shots", "endless turbo" };
const int EXPECT[] = { -1, GOD, GOD, HEAL, SPEED, SPEED, AMMO, AMMO, RATE, TURBO };
constexpr int TYPES[] = { 8, 9, 10, 11, 12 }; constexpr double WAIT[] = { .5, .5, .25, 1, 1 }, HURTS[] = { 20, 18, 28, 40, 30 };

struct Set { double lag = .05, jitter = .01, loss = 0, hold = 0 /* how often a second the line stands still */, hold_for = 3, twice = 0, wrong = 0; int fps = 60; bool teams = false, bots = false, people_go = false /* they leave, others take their places; clocks are set anew */; double join = 0, missed_hits = .3 /* of what this PC sees the one who is hit knows nothing */, extra = 1 /* his health can be above full */; int ghost = -1 /* he is hit only while no hit counts: 3.5 s of every 20 (Spectre's ride) */, deaf = -1 /* he and most of the others hear nothing of each other */; bool host_goes = false /* after 200 s: Player2 gets his bots, and the tables call them his; nothing of them is as a person can do it */; bool copter = false /* one flies faster than any car, with another one on its magnet */; int people = 17; double seconds = 600;
    /* what the examiner added */ bool station = false /* half of them stand where health comes bit by bit, 10 a second, cars of 90 to 130 */, old_station = false /* and the program does not know of it */; double stall = 0 /* how often a second somebody's PC stands still for 4 s */; bool eye_stall = false /* this PC does, every 40 s, and then has all of it at once */; int misses = -1; double miss = .9 /* of him alone: so many hits of this picture miss in his */; int streak = -1 /* kills one after the other */, split = -1 /* he and the next place are one PC */, parts = -1 /* a car of several parts: its health goes up and down as it likes */; bool pauses = false /* the title says for a while that no match runs */, resets = false /* put back on the road from far away, without dying */;
    /* 12-30: the added cars, and the clock of the session as the title keeps it */ bool ours = false /* everybody drives one of the eleven added cars, with its special, and is thrown farther */, alone = false /* places 5 and 6 (Spectre, Dragula) only drive: the button held, the special whenever it is there, nobody hits them, they pick up nothing */, synced = false /* a guest's clock is set to the host's again and again, 0x0073B438 */; int near_host = -1 /* his line to the host is perfect: he is set every time */, cheater = 3;
    /* 12-30, the last round */ int shift = 0 /* who drives which added car: he of place i drives OURS[(i + shift) % 11] */, rides = -1 /* this one only drives, too, as the two of alone */, gathers = -1 /* so does he, in a match in which cars blow up all the time, and drives to every wreck and over whom it has thrown out */, ram = -1 /* a car with the mega ram: 1.1 s of every 15 nothing burns */,
        robot = -1 /* from the second 100 on the computer drives his car, as a watcher's bot, and shoots as nobody can */, other = -1 /* he drives another car than the table of this PC says, and shoots so, too */;
    /* the taxi, 12-30 */ int lays = -1 /* this one, in no team with anybody, lays down a taxi with health for the one after next again and again, which fills the tank of whoever drives over it */, fed = -1 /* who has them: he only drives, the button held, fires every freeze he has the energy for, and is hit now and then */, lays_from = 24, lays_to = 40 /* seconds between two */, mute = -1 /* from the second 100 on this PC hears nothing of him, and 30 s later his place is empty here; the others hear him */, eye = -1 /* whose PC this is, if not that of place 0 */; };
/* the added cars: miles an hour, times that with turbo, use of turbo (tm_newcars_rows.inc) | how long, how fast (0: 1.15 x his own) and how often his special drives him */
struct Ours { int number; double mph, more, use, push, fast, every; };
constexpr Ours OURS[] = { { 925, 138, 1.3, 1, 0, 0, 0 }, { 927, 165, 1.3, 1.1, 0, 0, 0 }, { 926, 124, 1.3, .8, 0, 0, 0 }, { 906, 112, 1.4, .8, .8, 296, 36 }, { 928, 103, 1.3, .7, 0, 0, 0 }, { 931, 150, 1.3, 1.1, 3.5, 0, 40 }, { 916, 140, 1.3, 1, 3, 285, 32 }, { 929, 104, 1.3, .7, 0, 0, 0 }, { 930, 142, 1.3, 1.1, 0, 0, 0 }, { 932, 126, 1.3, .9, 0, 0, 0 }, { 933, 110, 1.3, .8, 0, 0, 0 } };
struct Taxi { double x, y, at; int by; };
struct Gunner { double x, y, at; bool driver; int goes = -1; };      /* thrown out of a wreck */
struct Mail { double at; std::vector<uint8_t> b; };
struct Car {
    bool bot = false; int side = 0; double whole = 200, health = 200, tank = 1, energy = 1, x = 0, y = 0, vx = 0, vy = 0, top = 180, fast = 220, lasts = 70, dead_until = -1, born = 0, shield = 0, next_shot = 0, next_freeze = 0, thrown = 0, truck = 0, thinks = 0, gx = 0, gy = 0, picks = 0, back = 0; int rounds = 6, streak = 0, kills = 0, deaths = 0, by = 31; bool turbo = false, turbos = false; double died = -100, again = 5, pushed = 0, lay = 10; int gifts = 0, taxis = 0;
};
struct Pc { std::vector<int> cars; std::vector<uint8_t> say; uint32_t no = 0; double next = 0, clock = 0, held = -1, hung = -1, asks = 0; std::vector<int> halves; std::deque<Mail> way; };

void w8(std::vector<uint8_t>& v, unsigned x) { v.push_back((uint8_t)x); }
void w16(std::vector<uint8_t>& v, unsigned x) { w8(v, x >> 8 & 255); w8(v, x & 255); }
void w32(std::vector<uint8_t>& v, uint32_t x) { w16(v, x >> 16); w16(v, x & 65535); }
void wf(std::vector<uint8_t>& v, float f) { uint32_t u; memcpy(&u, &f, 4); w32(v, u); }

struct Match {
    Set s; Cheat cheat; int who, eye /* whose PC this is: the same match (one g) seen by each of them over a line of his own (one gl) */; std::mt19937 g, gl; std::vector<Car> car; std::vector<Pc> pc; std::vector<int> mine_now; std::vector<Gunner> out; std::vector<Taxi> taxi; std::deque<std::pair<float, float>> trail[MOST]; Core core; World w; double now = 0; long packets = 0; double spent = 0, worst = 0;
    double r() { return std::uniform_real_distribution<double>(0, 1)(g); }
    double l() { return std::uniform_real_distribution<double>(0, 1)(gl); }
    bool is(int i, Cheat c) const { return i == who && cheat == c; }
    Match(const Set& set, Cheat c, unsigned seed, int from = 0) : s(set), cheat(c), who(c ? set.cheater : -1), eye(set.eye >= 0 ? set.eye : from), g(seed), gl(seed * 64 + 7 + (unsigned)from)
    {
        const int n = s.people + 1 /* me: eye */; car.resize((size_t)n); pc.resize((size_t)n); w.me = eye; w.client = eye; w.host = 1; w.teams = s.teams; w.runs = true;
        for (int i = 0; i < 5; i++) w.interval[TYPES[i]] = (float)WAIT[i]; w.interval[0x1B] = 1;
        for (int i = 0; i < 256; i++) w.size[i] = 4; w.size[1] = 8; w.size[0x11] = 8; w.size[0x16] = 0x20; w.size[0x28] = 8; w.size[0x53] = 8; w.size[0x31] = 0x1C;
        for (int i = 0; i < 64; i++) w.item[i] = i < 40 ? WEAPON : i < 52 ? HEALTH : FUEL;
        for (int i = 0; i < n; i++) {
            Car& a = car[i]; a.whole = a.health = 120 + 160 * r(); a.side = i & 1; a.top = (90 + 70 * r()) * 1.4667; a.fast = a.top * (1.15 + .15 * r()); if (a.fast > 305) a.fast = 305; a.lasts = 32 + 100 * r(); a.x = 3000 * r(); a.y = 3000 * r() - 6000; a.bot = s.bots && i >= n - 6;
            const int owner = a.bot ? 1 : i; pc[owner].cars.push_back(i); pc[i].clock = 1000 + 100000 * r(); pc[i].no = (uint32_t)(16384 * r()); Place& p = w.at[i]; p.flies = s.copter && i == 4; p.line = s.loss < .1; p.client = a.bot ? -1 : i; p.kind = a.bot ? BOT : PERSON; p.side = (uint8_t)a.side; p.car = (uint16_t)(900 + i % 8 + (i == 3 ? 32 : 0));      /* the message has five bits of it */ p.whole = (float)a.whole; p.top = (float)a.top; p.fast = (float)a.fast; p.tank = (float)a.lasts; snprintf(p.name, sizeof p.name, "Player%d", i);
            if (s.station && !(i & 1)) { a.whole = a.health = 90 + 40 * r(); p.whole = (float)a.whole; } if (i == s.parts) { p.car = 911; p.whole = 0; } if (i == s.lays) p.car = 908;
            if (s.ours) { const Ours& o = ours(i); p.car = (uint16_t)o.number; a.top = o.mph * 1.46667; a.fast = a.top * o.more; a.lasts = 35 / o.use; p.top = (float)a.top; p.fast = (float)a.fast; p.tank = (float)a.lasts; } }
        w.heals = s.station && !s.old_station; if (s.split >= 0) { pc[s.split].cars.push_back(s.split + 1); pc[s.split + 1].cars.clear(); w.at[s.split + 1].client = s.split; }
    }
    const Ours& ours(int i) const { return OURS[(i + s.shift) % 11]; }
    bool rider(int i) const { return (s.alone && (i == 5 || i == 6)) || i == s.rides || i == s.gathers || i == s.ram || i == s.fed; }
    bool wild(int i) const { return i == s.other || (i == s.robot && now > 100); }
    int owner(int i) const { return car[i].bot ? 1 : s.split >= 0 && i == s.split + 1 ? s.split : std::find(mine_now.begin(), mine_now.end(), i) != mine_now.end() ? 2 : i; }
    void kill(int v, int by)
    {
        Car& a = car[v]; a.health = 0; a.dead_until = now + 4; a.died = now; a.by = by; a.deaths++; a.streak = 0; auto& q = pc[owner(v)].say; w8(q, 2); w8(q, 9); w16(q, (unsigned)(v << 11 | by << 6)); Car& k = car[by]; k.kills++; if (k.health > 0 && ++k.streak >= 2) { k.tank = k.energy = 1; k.rounds = std::min(20, k.rounds * 2); }
        for (int k = 0; k < 2; k++) out.push_back({ a.x + 60 * (r() - .5), a.y + 60 * (r() - .5), now, k == 0 });
        w.at[v].deaths = (uint16_t)a.deaths; w.at[by].kills = (uint16_t)k.kills;
    }
    void hurt(int v, int by, double d, int type)      /* on the victim's own PC, and what the watcher's picture shows of it */
    {
        Car& a = car[v]; if (rider(v)) return; const bool mate = s.teams && car[by].side == a.side, sure = a.health > 0 && a.shield <= now && now - a.born > 3 && !mate;
        if (v != eye && owner(v) != eye && a.health > 0 && a.shield <= now && (l() > .2 || is(v, GOD_TITLE))) core.hit(v, by, (float)d, now);
        if (v == s.ghost) return;
        if (v == s.deaf && by > 1 && !car[by].bot) return; if (v == s.misses && r() < s.miss) return; if (by == s.streak) d *= 5; if (s.gathers >= 0) d *= 5; if (v == s.streak) d *= .1; if (r() < s.missed_hits || !sure || is(v, GOD_TITLE)) return;
        const double real = std::min(d, a.health); a.health -= d; if (owner(by) != owner(v) && !car[by].bot) { auto& q = pc[owner(v)].say; w8(q, 0x28); w8(q, (unsigned)type); w16(q, (unsigned)(v << 11 | by)); wf(q, (float)real); }
        if (a.health <= 0) { if (is(v, GOD_FRAME) || is(v, GOD_FREEZE)) a.health = is(v, GOD_FRAME) ? a.whole : 1; else kill(v, by); }
    }
    void shoot(int i, int type, int at)
    {
        auto& q = pc[owner(i)].say; w8(q, 0x16); w8(q, at < 16 ? (unsigned)at : 0x10u); for (int k = 0; k < 11; k++) w16(q, 0); w32(q, (uint32_t)type << 12 | (uint32_t)i << 27); w32(q, 0); if (r() < .6) hurt(at, i, type == 27 ? 6 : HURTS[std::find(TYPES, TYPES + 5, type) - TYPES], type);
    }
    void take(int i, int kind)      /* 0 weapon 1 health 2 fuel */
    {
        Car& a = car[i]; const int nr = kind == 0 ? (int)(40 * r()) : kind == 1 ? 40 + (int)(12 * r()) : 52 + (int)(12 * r()); const auto say = [&](int o, int flags) { auto& q = pc[o].say; w8(q, 0x11); w8(q, (unsigned)nr); w16(q, 0); w16(q, 0); w16(q, (unsigned)(i << 11 | flags)); };
        if (owner(i) == 1) say(1, 8); else { say(owner(i), 1); say(1, 2); }
        if (kind == 0) a.rounds = std::min(20, a.rounds + 1 + (int)(3 * r())); else if (kind == 1) a.health = std::max(a.health, std::min(a.whole, a.health + .4 * a.whole)); else a.tank = 1;
    }
    void run_over()      /* 0x00378B58: whoever is the first to run over the driver has 20 health, over the gunner a thing of this map as it comes. No message tells of it. The nearest one drives there, and who gathers them from everywhere */
    {
        for (size_t k = out.size(); k-- > 0;) {
            Gunner& p = out[k]; if (now - p.at > 150) { out.erase(out.begin() + (long long)k); continue; }
            int by = -1; double least = 900; for (int i = 0; i < (int)car.size(); i++) { Car& a = car[i]; if (a.health <= 0 || (rider(i) && i != s.gathers)) continue; const double d = std::hypot(a.x - p.x, a.y - p.y) * (i == s.gathers ? .2 : 1); if (d < least) least = d, by = i; }
            if (by < 0) continue; Car& a = car[by]; a.gx = p.x; a.gy = p.y; if (p.goes != by) p.goes = by, a.thinks = std::max(a.thinks, now + 3); if (std::hypot(a.x - p.x, a.y - p.y) > 40) continue;
            if (p.driver) a.health = std::max(a.health, std::min(a.whole, a.health + 20)); else { const double v = 64 * r(); if (v < 40) a.rounds = std::min(20, a.rounds + 1 + (int)(3 * r())); else if (v < 52) a.health = std::max(a.health, std::min(a.whole, a.health + (r() < .7 ? 40 : 100))); else a.tank = 1, a.gifts++; }
            out.erase(out.begin() + (long long)k); }
    }
    void lay(int i)      /* a taxi, in front of the one who is to have it. On his own PC (and the host's, for a bot) no packet tells of it: the core hears of it from the picture */
    {
        const int o = owner(i); const Car& f = car[s.fed]; taxi.push_back({ f.x + 300 * (r() - .5), f.y + 300 * (r() - .5), now, i }); if (o == eye) { core.laid(i, 0x39, now); return; }
        auto& q = pc[o].say; w8(q, 0x16); w8(q, 0x10u); for (int k = 0; k < 11; k++) w16(q, 0); w32(q, 0x39u << 12 | (uint32_t)i << 27); w32(q, 0); core.laid(i, 0x39, now);      /* it lies in this PC's picture, too: must not count twice, and does no harm */
    }
    void drive_over(double dt)      /* 0x001E12B0: whoever is the first, but not who has laid it. No message tells of it */
    {
        for (size_t k = taxi.size(); k-- > 0;) {
            const Taxi t = taxi[k]; if (now - t.at > 60) { taxi.erase(taxi.begin() + (long long)k); continue; } if (Car& f = car[s.fed]; f.health > 0 && t.by != s.fed) f.gx = t.x, f.gy = t.y, f.thinks = std::max(f.thinks, now + 1);
            for (int i = 0; i < (int)car.size(); i++) if (Car& a = car[i]; i != t.by && a.health > 0 && std::hypot(a.x - t.x, a.y - t.y) < 40) { a.health = std::max(a.health, std::min(a.whole, a.health + 100)); a.tank = a.energy = 1; a.taxis++; taxi.erase(taxi.begin() + (long long)k); break; } }
        if (Car& f = car[s.fed]; f.health > .3 * f.whole) f.health -= f.whole * dt / 60;
    }
    void play(int i, double dt)
    {
        Car& a = car[i]; if (a.health <= 0) { if (now < a.dead_until) return; a.health = a.whole * s.extra; a.tank = a.energy = 1; a.rounds = 6; a.streak = 0; a.born = now; a.x = 3000 * r(); a.y = 3000 * r() - 6000; a.vx = a.vy = 0; }
        if (is(i, GOD_FRAME)) a.health = a.whole; if (is(i, GOD_FREEZE) && now >= a.back) { a.back = now + .5; a.health = a.whole; } if (is(i, C_AMMO)) a.rounds = 20; if (is(i, C_FREEZES)) a.energy = 1; if (is(i, C_TURBO)) a.tank = 1;
        if (now >= a.thinks) { a.thinks = now + 1 + 4 * r(); a.gx = 3500 * r(); a.gy = 3500 * r() - 6250; a.turbos = r() < .7 || is(i, C_TURBO); if (r() < .1) a.shield = now + 1.5; if (r() < .05 && now > a.thrown + 3) a.thrown = now + .5 + (s.ours ? 2.5 : 1) * r();      /* 3 s at 421 ft/s, where the title clips, are 1260 ft: farther than anything throws a car (our own specials throw with 60 to 170 ft/s); three seconds before the next one. Two of these one second apart did reach the limit here (12-30); nothing in the game throws like that */
            if (rider(i)) a.turbos = true, a.shield = 0; }
        double sp = a.top * .95; a.turbo = a.turbos && a.tank >= 1 / 108. /* the title takes the button away below that, and what is sent is that button */; if (a.turbo) { sp = a.fast * .98; if (i != s.ram || std::fmod(now, 15) > 1.1) a.tank = std::max(0., a.tank - dt / a.lasts); } if (is(i, C_SPEED)) sp = 415 /* as TM_CHEAT_TEST=speed; the title clips at 421 */; if (s.copter && (i == 4 || i == 6)) sp = 450; const bool th = now < a.thrown && !is(i, C_SPEED); if (th) sp = s.ours ? 421 : 400;
        bool pushed = false; if (s.ours && !is(i, C_SPEED)) { const Ours& o = ours(i); if (o.push > 0 && now >= a.again) a.again = now + o.every, a.pushed = now + o.push; if (pushed = now < a.pushed; pushed && !th) sp = o.fast > 0 ? std::max(sp, o.fast) : sp * 1.15; }
       
        const double dx = a.gx - a.x, dy = a.gy - a.y, l = std::hypot(dx, dy); if (l > 30) { const double k = th ? 1 : std::min(1.0, (pushed ? 8 : 3) * dt); a.vx += k * (dx / l * sp - a.vx); a.vy += k * (dy / l * sp - a.vy); } else if (is(i, C_SPEED)) { a.gx = 3500 * r(); a.gy = 3500 * r() - 6250; } a.x += a.vx * dt; a.y += a.vy * dt;
        a.energy = std::min(1.0, a.energy + dt / 45); if (s.station && !(i & 1)) a.health = std::max(a.health, std::min(a.whole, a.health + 10 * dt)); if (i == s.parts) a.health = a.whole * (.55 + .45 * std::sin(now * 3)); if (s.resets && r() < dt / 5) a.x = 3000 * r(), a.y = 3000 * r() - 6000;
        if (i == s.lays && now >= a.lay) a.lay = now + s.lays_from + (s.lays_to - s.lays_from) * r(), lay(i);
        if (i == s.fed && a.energy >= .33 && now >= a.next_freeze) { a.next_freeze = now + 1; a.energy -= .33; shoot(i, 27, (i + 1) % (int)car.size()); }      /* .65 of the energy times the .5 of the cheapest car */
        if (rider(i)) return; if (wild(i)) a.rounds = 20;
        if (now >= a.picks) { a.picks = now + (1.5 + 3 * r()) * (is(i, C_AMMO) ? 3 : 1) /* who has all he wants drives to nothing */; const double k = r(); take(i, a.health < .6 * a.whole && k < .5 ? 1 : k < .85 || is(i, C_TURBO) ? 0 : 2); }
        if (a.health < .5 * a.whole && now >= a.truck && r() < dt) { a.truck = now + 30; a.health = a.whole; }
        if (s.teams && r() < dt * .04) { a.health = std::min(a.whole * s.extra, a.health + (r() < .5 ? .3 : 1) * a.whole); a.tank = a.energy = 1; }
        const int n = (int)car.size(); int at = is(i, GOD_FRAME) ? 1 : (int)(n * r()); if (who > 0 && cheat <= GOD_FREEZE && i != who && r() < .25) at = who; if (s.ghost > 0) { if (now - 20 * (int)(now / 20) < 3.5) at = s.ghost; else if (at == s.ghost) return; } if (at == i || car[at].health <= 0) return; if (i == s.deaf && at > 1 && !car[at].bot) return;
        if (wild(i)) { if (r() < 15 * dt) shoot(i, r() < .7 ? 8 : 27, at); }
        else if (is(i, C_RATE)) { if (a.rounds >= 14) a.back = now + 3; if (a.rounds > 0 && now < a.back && r() < 12 * dt) { shoot(i, 8, at); a.rounds--; } }      /* he saves some up first */
        else if (a.rounds > 0 && now >= a.next_shot) { const int k = (int)(5 * r()); a.next_shot = now + WAIT[k] + (is(i, C_AMMO) ? 0 : r() < .5 ? 0 : 2 * r()); a.rounds--; shoot(i, TYPES[k], at); }
        if (a.energy >= .65 && now >= a.next_freeze) { a.next_freeze = now + 1; a.energy -= .65; shoot(i, 27, at); }
    }
    void send(int c)
    {
        Pc& p = pc[c]; std::vector<uint8_t> b; p.no = p.no + 1 & 0x3FFF; w32(b, 0x01000000u | p.no); w32(b, (uint32_t)p.clock);
        const auto cars = [&] { for (int i : p.cars) {
            const Car& a = car[i]; if (now - a.died < 1 && a.died > 0) { w8(b, 0x53); w8(b, (unsigned)i << 3); w16(b, (unsigned)a.by << 11); w32(b, 0); }
            const int n = 4; const size_t at = b.size(); b.resize(at + ((n * 5 + 0x25) & ~3), 0); uint8_t* q = &b[at]; const auto put = [&](int o, int v) { q[o] = (uint8_t)(v >> 8); q[o + 1] = (uint8_t)v; }; q[0] = 4; q[1] = (uint8_t)(i << 3 | n); put(2, (a.bot || (i == s.robot && now > 100) ? 0x8000 : 0) | i << 5 | (((w.at[i].car - 900) ^ (i == s.other ? 1 : 0)) & 31));
            const auto v = [&](double x, double k) { return (int)std::clamp(x * k, -32768.0, 32767.0); }; put(4, v(a.vx, 32)); put(6, v(a.vy, 32)); put(0xA, v(a.x, 4)); put(0xC, v(a.y + 6000, 4)); const int h = a.health <= 0 ? 0 : (int)std::clamp(a.health / a.whole * 1023, 1.0, 1023.0); put(0x1C, h << 6 | 31 << 1 | (a.shield > now)); for (int k = 0; k < n; k++) q[0x22 + 5 * k + 4] = a.turbo; } };
        if (l() < .5) cars(), b.insert(b.end(), p.say.begin(), p.say.end()); else b.insert(b.end(), p.say.begin(), p.say.end()), cars(); w8(b, 0x31); b.resize(b.size() + 0x1B, 0); w32(b, 0); p.say.clear();
        if (l() < s.loss) return; double at = now + s.lag + s.jitter * l(); if (p.held < now && l() < s.hold * .064) p.held = now + s.hold_for * l(); if (p.held > at) at = p.held; if (l() < s.wrong) at += .15;
        const auto in = [&](Mail m) { auto i = p.way.end(); while (i != p.way.begin() && (i - 1)->at > m.at) --i; p.way.insert(i, std::move(m)); }; if (l() < s.twice) in({ at + .02, b }); in({ at, b });
    }
    void set_clock(int c)      /* he asks the host for the time every 3 s of his own clock and takes it, plus half the way there and back, when the way was one of the shortest so far (0x0073B438: of the last 100 the twentieth part, at least the second) */
    {
        Pc& p = pc[c]; const int host = w.host; if (c == host || p.asks > 0) return; p.asks = 3; const double own = is(c, C_CLOCK) ? 1.5 : 1, his = is(host, C_CLOCK) ? 1.5 : 1, a = c == s.near_host ? .0005 : s.lag + s.jitter * l(), b = c == s.near_host ? .0005 : s.lag + s.jitter * l() + std::max(p.hung - now, 0.0);
        if (c != s.near_host && l() < s.loss) return; const int half = (int)((a + b) * 1000 * own) / 2; p.halves.push_back(half); if (p.halves.size() > 100) p.halves.erase(p.halves.begin()); std::vector<int> v = p.halves; std::sort(v.begin(), v.end()); if (half <= v[std::min(v.size() - 1, std::max<size_t>(v.size() / 20, 1))]) p.clock = pc[host].clock - b * 1000 * his + half;
    }
    void run()
    {
        using C = std::chrono::steady_clock; const double dt = 1.0 / s.fps; double look = 0; bool begun = false; const int n = (int)car.size();
        for (; now < s.seconds; now += dt) {
            if (!begun && now >= s.join) { begun = true; core.begin(now); core.world(w, now); look = now + .2; }
            if (s.host_goes && now > 200 && w.at[1].kind == PERSON) { w.at[1].kind = NOBODY; w.at[1].client = -1; w.host = 2; pc[1].cars.clear(); for (int i = 0; i < n; i++) if (car[i].bot) { car[i].bot = false; mine_now.push_back(i); pc[2].cars.push_back(i); w.at[i].kind = PERSON; w.at[i].client = 2; memcpy(w.at[i].name, w.at[2].name, sizeof w.at[i].name); } }
            for (int i : mine_now) { car[i].rounds = 20; car[i].energy = car[i].tank = 1; car[i].health = car[i].whole; }
            for (int i = 0; i < n; i++) if (!(s.host_goes && i == 1 && now > 200) && pc[owner(i)].hung < now) play(i, dt);
            run_over(); if (s.fed >= 0) drive_over(dt); if (s.mute >= 0 && now > 130 && w.at[s.mute].kind != NOBODY) { w.at[s.mute].kind = NOBODY; w.at[s.mute].client = -1; w.at[s.mute].name[0] = 0; } if (s.stall > 0) for (int c = 0; c < n; c++) if (c != eye && pc[c].hung < now && l() < s.stall * dt) pc[c].hung = now + 4;
            if (s.people_go && r() < dt / 10) { const int c = 2 + (int)((n - 2) * r()); if (!car[c].bot && c != who) { if (r() < .5) pc[c].clock += 60000 * (r() - .5) + 40000; else { char nm[24]; snprintf(nm, sizeof nm, "Other%d", (int)(1000 * r())); snprintf(w.at[c].name, sizeof w.at[c].name, "%s", nm); pc[c].no = (uint32_t)(16384 * r()); pc[c].clock = 1e6 * r(); w.at[c].car = (uint16_t)(900 + c % 8); w.at[c].kills = 0; car[c].kills = 0; car[c].health = 0; car[c].dead_until = now + 1; } } }
            if (s.synced) for (int c = 0; c < n; c++) { pc[c].asks -= dt * (is(c, C_CLOCK) ? 1.5 : 1); set_clock(c); }
            for (int c = 0; c < n; c++) { Pc& p = pc[c]; p.clock += 1000 * dt * (is(c, C_CLOCK) ? 1.5 : 1); if (c != eye && !p.cars.empty() && now >= p.next && p.hung < now) { p.next = now + (s.fps > 90 || s.fps < 60 ? 4.0 / s.fps : .064) / (is(c, C_CLOCK) ? 1.5 : 1); send(c); } }
            pc[eye].say.clear(); if (s.eye_stall && std::fmod(now, 40) > 36) continue; if (s.pauses) { const bool was = w.runs; w.runs = std::fmod(now, 90) < 70; if (was && !w.runs && begun) core.world(w, now); } const auto t = C::now(); if (begun && now >= look) { look = now + .2; for (int i = 0; i < n; i++) { auto& q = trail[i]; q.push_back({ (float)car[i].x, (float)car[i].y }); if (q.size() > (i == eye ? 1u : 1u + (size_t)(s.lag / .2 + .5))) q.pop_front(); w.at[i].there = true; w.at[i].x = q.front().first; w.at[i].y = q.front().second; }      /* this PC's picture is as old as its line */ if (s.ghost > 0) w.at[s.ghost].safe = now - 20 * (int)(now / 20) < 3.7; core.world(w, now); }
            for (int c = 0; c < n; c++) if (c != eye) for (Pc& p = pc[c]; !p.way.empty() && p.way.front().at <= now; p.way.pop_front()) { if (begun && !(c == s.mute && now > 100)) core.packet(c, p.way.front().b.data(), (uint32_t)p.way.front().b.size(), now); packets++; }
            if (begun) core.frame(now, s.synced ? (uint32_t)pc[eye].clock : (uint32_t)(now * 1000 * (is(eye, C_CLOCK) ? 1.5 : 1))); const double e = std::chrono::duration<double, std::milli>(C::now() - t).count(); spent += e; worst = std::max(worst, e); }
    }
    std::string text(const char* id = "0123456789abcdef") const { return core.text(id, s.teams ? 3 : 0, 5, s.seconds - s.join, s.join, "over", ("Player" + std::to_string(eye)).c_str()); }
};
bool only(const std::string& t, int who, int word)      /* the lines "saw" speak of this place and this word alone */
{
    static const char* const W[] = { "god", "heal", "speed", "ammo", "rate", "turbo" }; int good = 0, bad = 0; for (size_t i = t.find("\nsaw "); i != std::string::npos; i = t.find("\nsaw ", i + 1)) { int p = -1; char k[16] = {}; sscanf(t.c_str() + i, "\nsaw %d %15s", &p, k); if (p != who) bad++; else if (!strcmp(k, W[word])) good++; }
    return good && !bad;
}
}
int main(int argc, char** argv)
{
    if (argc > 2 && !strcmp(argv[1], "text")) { Match m(Set(), (decltype(HONEST))atoi(argv[2]), 7); m.run(); fputs(m.text().c_str(), stdout); return 0; }      /* the text of one match, as the server gets it; 0 honest, 1.. a cheater */
    if (argc > 7 && !strcmp(argv[1], "all")) {      /* all <cheat> <seed> <good|bad line> <seconds> <number of the match> <folder>: what each PC of the match writes, <folder>/<n>.txt (both_halves.py) */
        Set a; if (!strcmp(argv[4], "bad")) { a.lag = .3; a.jitter = .08; a.loss = .05; a.twice = .02; a.wrong = .03; } a.seconds = atof(argv[5]); if (atoi(argv[2]) == C_TURBO) a.rides = 3;      /* who kills or is near to wrecks may have had a full tank each time: found is who only drives */
        for (int e = 0; e <= a.people; e++) { Match m(a, (Cheat)atoi(argv[2]), (unsigned)atoi(argv[3]), e); m.run(); FILE* o = fopen((std::string(argv[7]) + "/" + std::to_string(e) + ".txt").c_str(), "wb"); if (!o) return 2; const std::string t = m.text(argv[6]); fwrite(t.data(), 1, t.size(), o); fclose(o); printf("%d", m.core.found()); } printf("\n"); return 0; }
    {      /* whatever comes: nothing breaks */
        std::mt19937 g(1); Core c; World w; w.runs = true; w.client = w.me = 0; for (int i = 0; i < 256; i++) w.size[i] = (uint16_t)(g() % 5 * 4); w.size[1] = 8; w.size[2] = 4; w.size[0x11] = w.size[0x28] = w.size[0x53] = 8; w.size[0x16] = 0x20; for (int i = 1; i < 32; i++) { w.at[i].client = i % 7; w.at[i].kind = (Kind)(g() % 4); w.at[i].whole = (float)(g() % 3 * 100); w.at[i].car = 900; w.at[i].top = 1; w.at[i].tank = 1; }
        c.begin(0); c.world(w, 0); const uint8_t codes[] = { 2, 4, 0x11, 0x16, 0x28, 0x53, 0x3D, 0x5F, 0x31 }; for (int k = 0; k < 300000; k++) { std::vector<uint8_t> b(12 + g() % 300); for (auto& x : b) x = (uint8_t)g(); b[0] = 1; b[8] = codes[g() % 9]; if (g() % 2) { b[2] = (uint8_t)(k >> 10); b[3] = (uint8_t)k; } c.packet((int)(g() % 34) - 1, b.data(), (uint32_t)b.size(), k * .01); if (!(g() % 50)) c.hit((int)(g() % 34) - 1, (int)(g() % 34) - 1, (float)(g() % 100), k * .01); if (!(g() % 900)) { w.at[g() % 32].kind = (Kind)(g() % 4); c.world(w, k * .01); } c.frame(k * .01, g()); }
        printf("ok    300000 packets of nonsense, a text of %zu bytes\n", c.text("0", 0, 0, 1, 0, "left", "x").size()); }
    const int many = argc > 1 ? atoi(argv[1]) : 6; int wrong = 0; std::vector<std::pair<const char*, Set>> sets; Set a; sets.push_back({ "a good line", a });
    a.lag = .3; a.jitter = .08; a.loss = .05; a.twice = .02; a.wrong = .03; sets.push_back({ "300 ms, 5 % lost, some twice, some in the wrong order", a }); a.hold = .05; a.hold_for = 5; sets.push_back({ "the same, and the line stands still up to 5 s", a });
    { Set b = a; b.loss = .2; b.lag = .8; b.hold = .1; b.missed_hits = .6; sets.push_back({ "a very bad line: 800 ms, 20 % lost", b }); } { Set b = a; b.teams = true; b.bots = true; sets.push_back({ "teams, six bots of the host", b }); } { Set b = a; b.fps = 120; b.join = 200; sets.push_back({ "120 pictures a second, this PC comes late", b }); } { Set b; b.people = 1; b.missed_hits = .5; sets.push_back({ "two people", b }); } { Set b = a; b.people_go = true; b.bots = true; sets.push_back({ "people leave and come, clocks are set", b }); } { Set b = a; b.deaf = 5; b.loss = .02; sets.push_back({ "one whom only the host and this PC hear", b }); } { Set b = a; b.ghost = 5; sets.push_back({ "one who is hit only while he is a ghost", b }); } { Set b = a; b.bots = b.host_goes = true; sets.push_back({ "the host goes, his bots become somebody's", b }); } { Set b = a; b.bots = b.host_goes = true; b.join = 300; b.lag = .05; b.loss = 0; sets.push_back({ "the same, and this PC comes after it", b }); } { Set b = a; b.copter = true; sets.push_back({ "a helicopter with somebody on its magnet", b }); } { Set b = a; b.extra = 2; sets.push_back({ "more health than full", b }); } { Set b = a; b.seconds = 1800; b.people = 9; sets.push_back({ "half an hour", b }); }
    { Set b = a; b.hold = 0; b.lag = .6; b.jitter = .15; b.stall = .02; b.eye_stall = true; sets.push_back({ "600 ms, 5 % lost, PCs that stand still for 4 s, this one, too", b }); } { Set b; b.station = true; b.fps = 30; sets.push_back({ "a place that heals bit by bit, 30 pictures", b }); }
    { Set b = a; b.misses = 5; b.lag = .6; sets.push_back({ "nine of ten hits on one miss in his own picture", b }); } { Set b = a; b.streak = 5; b.hold = 0; sets.push_back({ "one who kills and kills", b }); } { Set b = a; b.split = 6; b.teams = true; sets.push_back({ "two people at one PC", b }); } { Set b = a; b.parts = 5; sets.push_back({ "a car of several parts", b }); } { Set b = a; b.pauses = true; b.people_go = true; sets.push_back({ "the match stands still for 20 s again and again", b }); } { Set b = a; b.resets = true; sets.push_back({ "put back on the road from far away", b }); }
    const size_t before = sets.size(); { Set b; b.ours = true; sets.push_back({ "the added cars, a good line", b }); } { Set b = a; b.jitter = .04; b.hold = 0; b.ours = b.resets = true; b.stall = .02; b.synced = true; sets.push_back({ "the added cars, 300 ms, 5 % lost, PCs that stand still for 4 s, put back on the road, clocks set by the host", b }); }
    { Set b; b.ours = b.alone = true; b.people = 9; b.seconds = 1800; sets.push_back({ "half an hour of Spectre and Dragula with the button held, no kill, no pickup", b }); } { Set b = a; b.synced = true; b.jitter = .04; b.stall = .02; b.eye_stall = true; b.people_go = true; sets.push_back({ "clocks set by the host, the line and the PCs stand still, people come and go", b }); } { Set b = a; b.synced = true; b.people = 1; b.stall = .03; sets.push_back({ "the same with two people", b }); }
    { Set b; b.ours = b.alone = true; b.gathers = 7; b.ram = 8; b.people = 13; b.seconds = 1800; sets.push_back({ "half an hour, one runs over whom every wreck throws out, one has the mega ram, the button held, no kill, no pickup that is told", b }); } { Set b = a; b.gathers = 7; b.ram = 8; b.seconds = 1200; b.lag = .6; b.stall = .02; b.eye_stall = true; sets.push_back({ "the same, the title's cars, 600 ms, 5 % lost, PCs that stand still for 4 s, this one, too", b }); }
    { Set b; b.robot = 6; b.other = 7; sets.push_back({ "somebody's bot that shoots without end, and one who drives another car than the table says", b }); }
    const auto fed = [&](Set b, const char* name, int lays, int mute = -1, int eye = -1) { b.lays = lays; b.fed = 7; b.mute = mute; b.eye = eye; sets.push_back({ name, b }); };
    { Set b; b.people = 9; b.seconds = 1800; fed(b, "half an hour, no teams: a friend lays taxis for one who holds the button", 5); b.people = 7; fed(b, "the same, it is this PC's own player who lays them", 0); b.bots = true; b.people = 13; fed(b, "a bot of this PC, the host's, lays them", 9, -1, 1); fed(b, "a bot of the host lays them", 9); b.bots = false; b.people = 9; fed(b, "who lays them is not heard here any more, the others hear him", 5, 5); }
    { Set b = a; b.people = 9; b.seconds = 1800; b.hold = 0; fed(b, "300 ms, 5 % lost: a friend lays taxis", 5); b.loss = .3; b.lag = .8; fed(b, "800 ms, 30 % lost: a friend lays taxis", 5); b.loss = .05; b.join = 600; fed(b, "this PC comes late: a friend lays taxis", 5); b = a; b.ours = true; b.people = 9; b.seconds = 1800; b.lays_from = 20; b.lays_to = 24; fed(b, "the added cars, a taxi every 20 to 24 s", 5); b = a; b.people = 17; b.stall = .02; b.seconds = 1200; fed(b, "among seventeen others, PCs that stand still", 5); b.teams = true; b.people = 9; fed(b, "two teams, the friend is in the other one", 6); }
    double spent = 0, seconds = 0, worst = 0;
    int kind = 0; for (const auto& [name, set] : sets) { const int k = kind++; if (argc > 3 && (k < atoi(argv[3]) || (argc > 4 && k > atoi(argv[4])))) continue;
        float nearest[9] = {}; int bad = 0; for (int i = 0; i < many; i++) { Match m(set, HONEST, (argc > 2 ? 100000u * (unsigned)atoi(argv[2]) : 1000u) + (unsigned)i); m.run(); spent += m.spent; seconds += set.seconds * set.fps; worst = std::max(worst, m.worst); { const std::string t = m.core.nearest(); size_t j = 0; while ((j = t.find("near ", j)) != std::string::npos) { int o = 0; float v[9]; if (sscanf(t.c_str() + j, "near %*d hits %f blocked %f heal %f speed %f clock %f rounds %f freeze %f rate %f turbo %f%n", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, &o) == 9) for (int q = 0; q < 9; q++) nearest[q] = std::max(nearest[q], v[q]); j++; } } if (set.gathers >= 0) { int dead = 0; for (const Car& x : m.car) dead += x.deaths; printf("      %d wrecks; %d full tanks nobody heard of for the one who gathers\n", dead, m.car[(size_t)set.gathers].gifts); } if (set.fed >= 0 && i == 0) printf("      %d taxis driven over by the one they are for\n", m.car[(size_t)set.fed].taxis); if (set.host_goes) { const std::string t = m.text(); int k = 0; for (size_t j = t.find(" name Player2\n"); j != std::string::npos; j = t.find(" name Player2\n", j + 1)) k++; if (k != (set.join > 200 ? 0 : 1)) { bad++; printf("   %d rows of the one who has the bots\n", k); } } if (m.core.found()) { bad++; if (bad == 1) { std::string n = m.core.news(); printf("   %s\n", n.c_str()); } } }
        printf("%s honest, %s: %d of %d matches with somebody shown\n", bad ? "WRONG" : "ok   ", name, bad, many); printf("      the nearest anybody came (1 = there; rate and clock have to be there again and again): hits %.2f blocked %.2f heal %.2f speed %.2f clock %.2f rounds %.2f freeze %.2f rate %.2f turbo %.2f\n", nearest[0], nearest[1], nearest[2], nearest[3], nearest[4], nearest[5], nearest[6], nearest[7], nearest[8]); wrong += bad > 0; fflush(stdout); }
    for (size_t k = 0; k < sets.size() && argc < 3; k++) for (int c = 1; c < CHEATS; c++) {
        if (sets[k].second.people < 4 || (c == C_CLOCK && sets[k].second.synced)) continue; int hit = 0, clean = 0; std::string t, first; for (int i = 0; i < many; i++) { Match m(sets[k].second, (Cheat)c, 5000u + (unsigned)i); m.run(); t = m.text(); const bool o = only(t, 3, EXPECT[c]); hit += o; bool others = false; for (size_t j = t.find("\nsaw "); j != std::string::npos; j = t.find("\nsaw ", j + 1)) others |= atoi(t.c_str() + j + 5) != 3; clean += !others; if (first.empty()) if (const size_t j = t.find("\nsaw 3"); j != std::string::npos) first = t.substr(j + 1, t.find('\n', j + 1) - j - 1); }
        const bool may = (k < 3 || (k == before && (c == C_SPEED || c == C_CLOCK))) && !(c == GOD_TITLE && k == 2) /* every standstill of the line begins anew: about half of them */ && c != C_TURBO /* every kill fills the tank, and near to a wreck he may have had one: in a match as wild as these few are found. Below he has to be, in every car */; const bool good = clean == many && (!may || hit == many); wrong += !good; printf("%s %s, %s: found in %d of %d, nobody else shown in %d   %s\n", good ? "ok   " : "WRONG", CHEAT[c], sets[k].first, hit, many, clean, first.c_str()); fflush(stdout); }
    if (argc < 3 || !strcmp(argv[2], "cars")) for (int o = 0; o < 11; o++) for (int c = 1; c < CHEATS; c++) {      /* every added car, every cheat. Turbo: he drives about for twenty minutes among seven others, lives, kills nobody and takes nothing */
        Set b; b.ours = true; b.shift = (o + 8) % 11; if (c == C_TURBO) b.rides = 3, b.people = 8, b.seconds = 1200; int hit = 0, clean = 0; std::string first; for (int i = 0; i < many; i++) { Match m(b, (Cheat)c, 9000u + 100u * (unsigned)o + (unsigned)i); if (m.w.at[3].car != OURS[o].number) return 3; m.run(); const std::string t = m.text(); hit += only(t, 3, EXPECT[c]); bool others = false; for (size_t j = t.find("\nsaw "); j != std::string::npos; j = t.find("\nsaw ", j + 1)) others |= atoi(t.c_str() + j + 5) != 3; clean += !others; if (first.empty()) if (const size_t j = t.find("\nsaw 3"); j != std::string::npos) first = t.substr(j + 1, t.find('\n', j + 1) - j - 1); }
        const bool good = clean == many && (hit == many || (c <= GOD_FREEZE /* found when enough has met him */ && 2 * hit >= many) || (c == C_TURBO /* the more wrecks he comes by, the later */ && 4 * hit >= 3 * many)); wrong += !good; printf("%s %d, %s: found in %d of %d, nobody else shown in %d   %s\n", good ? "ok   " : "WRONG", OURS[o].number, CHEAT[c], hit, many, clean, first.c_str()); fflush(stdout); }
    if (argc < 3) for (int host = 0; host < 2; host++) for (int k = 0; k < 4; k++) {      /* a game that runs too fast while the title sets the guests' clocks by the host's: whoever he is, nobody else may be shown, also not whose clock follows his */
        Set b; b.synced = true; b.people = k < 2 ? 17 : 2; if (k & 1) b.lag = .15, b.jitter = .04, b.loss = .03; b.cheater = host ? 1 : 2; if (host) b.near_host = k < 2 ? 5 : 2; int hit = 0, clean = 0; for (int i = 0; i < 4 * many; i++) { Match m(b, C_CLOCK, 7000u + (unsigned)i); m.run(); const std::string t = m.text(); hit += only(t, b.cheater, SPEED); bool others = false; for (size_t j = t.find("\nsaw "); j != std::string::npos; j = t.find("\nsaw ", j + 1)) others |= atoi(t.c_str() + j + 5) != b.cheater; clean += !others; }
        const bool good = clean == 4 * many; wrong += !good; printf("%s clock x1.5 of %s, %d others, %s, clocks set by the host: found in %d of %d, nobody else shown in %d\n", good ? "ok   " : "WRONG", host ? "the host" : "a guest", b.people, k & 1 ? "150 ms +-40, 3 % lost" : "a good line", hit, 4 * many, clean); fflush(stdout); }
    printf("cost: %.4f ms a frame with 17 others (the most %.3f)\n", spent / seconds, worst); { Match m(sets[4].second, GOD_TITLE, 7); m.run(); printf("---- a text\n%s----\n", m.text().c_str()); }
    printf(wrong ? "%d WRONG\n" : "all right\n", wrong); return wrong != 0;
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The title's tuning numbers (docs/tus/TUS_PLAN.md): the last ones Sony's servers sent, the disc's, a mod's; and online the same ones for everybody. BCUS98106 1.06.
 *
 * The title registers 1,292 numbers at its start through three functions, reg(registry, name, &number, default): int 0x0011350C, float 0x00113584, uint8 0x00113608.
 * They only file where the number is: whoever writes to &number has changed it. Sony's servers did that when a player signed in, until 2019; without them, and always offline, the disc's count.
 *
 * WHICH SETS. OFFICIAL below: what is known of the last numbers sent (Jaffe's list of 2012-04-25 with its corrections of the 26th, players' notes of 2019; every source is in
 * our notes). Of the 21 researched ones 13 are experience points: the title gives those only in Sony's ranked games (0x002BA110 asks bit 1 of the room's 0x016519ED, and no
 * page of our online play sets it), so they would do nothing and are not here. CALYPSO below goes over them since 1.1.11: "the official ones" in this file are both lists together.
 *
 * WHO CHOOSES (TM_BALANCE, the row BALANCE in PC SETTINGS and in the launcher). Not set: as it was on the console, offline the disc's, online the official ones. official, shipped: these
 * everywhere, online in the rooms this player opens. Online the HOST's choice counts for the whole room. It travels in the match's own settings, 0x016519D4 to 0x01651A3B, which the title
 * sends to everybody who comes in and after each change (record 0x0B, 0x0025C99C to 0x002754C8), before any match can start; three bytes at their end are nobody's:
 *     0x01651A39  0xB1 the disc's, 0xB2 the official ones; all else: nothing said (no room, or not here yet)      0x01651A3A  u16: a sum over the host's numbers
 * A new host has them from the old one and goes on saying it. The numbers are in this program, which is the same for all who play together (the server sees to that): no file counts online.
 */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_balance.h"
#include "tm_newcars.h"
const std::vector<std::string>& tm_mods_balance(void);      /* tm_mods.cpp: the mods' balance.csv, the first wins */

namespace {
constexpr uint32_t CLIENT = 0x0156CF24u /* the table in tm_online.cpp */, STATE = 0x016084C0u /* 2: the room */, LEVEL = 0x00F3EB44u /* 0: no match is loaded on this PC */, SAYS = 0x01651A39u, SUM = 0x01651A3Au, AGAIN = 0x01653B7Cu /* 1: the host sends the room's settings again */;
constexpr struct { const char* name; double v; } OFFICIAL[] = {      /* the disc's: */
    { "classic - SpecialRegenTime", 30 } /* 40: Roadkill's special, seconds */, { "crimson - FreezeBreakMashTime", 400 } /* 700: Crimson Fury out of the ice */,
    { "AXEL_CRUSH_DAMAGE", 50 }, { "AXEL_CRUSH_MP_DAMAGE", 60 } /* 40, 40: weapon type 0x43, which the program never fires (Axel's and Warthog's crush are 0x53, SUPER_CRUSH, 50 to 100): no effect; _MP_ would count with others (0x001DD73C), at one PC too. Only Crazy 8 borrows the type's name (tm_newcars_special.cpp), with points of his own */,
    { "GRIM_RPG_MP_DAMAGE", 60 }, { "GRIM_RPG_MP_DAMAGE1", 120 } /* 45, 80: Reaper's RPG, far and near */,
    { "DARKSIDE_INITIAL_HEALTH_ONLINE", 275 }, { "MUSCLECAR_INITIAL_HEALTH_ONLINE", 200 } /* 280, 180: online only (0x001CCABC); the second is Death Warrant */ };
/* Calypso's own balance of 2027-01-01, by the owner's order, over the list above: what it was online until 1.1.10 stands behind each. Our own cars' numbers are in tm_newcars_rows.inc and tm_newcars_*. Death Warrant, Crimson Fury and
 * Roadkill must not get a health of exactly 200: that is the leader's in Hunted, and the cars that borrow from them would be taken for him (tm_newcars.cpp). */
constexpr struct { const char* name; double v; } CALYPSO[] = {
    { "SEMI_INITIAL_HEALTH_ONLINE", 560 } /* Juggernaut 700 */,
    { "DARKSIDE_INITIAL_HEALTH_ONLINE", 255 } /* Darkside 275 */,
    { "darkside - SpecialRegenTime", 34 } /* Darkside 32 */,
    { "ALT_HEARSE_COFFIN_MP_DAMAGE1", 100 } /* Shadow 120 */,
    { "ALT_HEARSE_COFFIN_MP_DHDAMAGE1", 110 } /* Shadow 130 */,
    { "TANKCAR_INITIAL_HEALTH_ONLINE", 280 } /* Warthog 300 */,
    { "towtruck - SpecialRegenTime", 35 } /* Junkyard Dog 32 */,
    { "GRIM_INITIAL_HEALTH_ONLINE", 110 } /* Reaper 90 */,
    { "CLASSIC_INITIAL_HEALTH_ONLINE", 190 } /* Roadkill 160 */,
    { "MUSCLECAR_INITIAL_HEALTH_ONLINE", 215 } /* Death Warrant 200 */,
    { "muscle - SpecialRegenTime", 18 } /* Death Warrant 20 */,
    { "HELIA_INITIAL_HEALTH_ONLINE", 130 } /* Talon 120 */,
    { "CRIMSON_INITIAL_HEALTH_ONLINE", 125 } /* Crimson Fury 110 */,
    { "esport - SpecialRegenTime", 38 } /* Kamikaze 40 */,
    { "SPECTRE_MISSILE_MP_DAMAGE", 45 } /* Sweet Tooth 40 */,
    { "MAGNET_PROJECTILE_MP_DAMAGE", 13 } /* Road Boat 11.2 */,
    { "axel - SpecialRegenTime", 36 } /* Axel 40 */ };
struct Var { uint32_t at; int type /* 0 int, 1 float, 2 uint8 */; uint32_t own, official, file; bool has_official, has_file; };

std::mutex s_lock; std::vector<Var> s_vars;      /* the numbers some set changes */
std::unordered_map<std::string, std::string> s_file; std::set<std::string> s_used; std::string s_names;      /* the mods' files; TM_MODS_DIR: every number, for whoever makes a mod */
int s_regs, s_row = -1 /* the player's choice */, s_room /* our room's, 0: in none, or not said yet */, s_wish /* the host has chosen another one */; bool s_online, s_late /* the row has changed, waits for the end of the match */;

int choice(const char* s) { return !s ? 0 : !strcmp(s, "official") ? TM_BALANCE_OFFICIAL : !strcmp(s, "shipped") ? TM_BALANCE_SHIPPED : 0; }
const char* word(int set) { return set == TM_BALANCE_OFFICIAL ? "Calypso's" : "as shipped"; }
void csv_fields(const std::string& line, std::vector<std::string>& out)
{
    out.clear(); std::string f; bool q = false;
    for (size_t i = 0; i < line.size(); i++) {
        const char c = line[i];
        if (q) { if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { f += '"'; i++; } else q = false; } else f += c; }
        else if (c == '"') q = true;
        else if (c == ',') { out.push_back(f); f.clear(); }
        else if (c != '\r' && c != '\n') f += c; }
    out.push_back(f);
}
void read_file(const char* path)      /* name,value[,...]; quotes allowed; names exactly as the title has them, some begin with a space */
{
    FILE* fp = *path ? fopen(path, "rb") : NULL; if (!fp) { fprintf(stderr, "[balance] the file '%s' cannot be read\n", path); return; }
    char buf[1024]; std::vector<std::string> fl; int bad = 0, n = 0;
    while (fgets(buf, sizeof buf, fp)) {
        if (buf[0] == '#') continue;
        csv_fields(buf, fl); if (fl.size() < 2 || fl[0].empty() || fl[0] == "name") continue;
        if (fl[1].empty()) { bad++; continue; } s_file[fl[0]] = fl[1]; n++; }
    fclose(fp); fprintf(stderr, "[balance] %d numbers from %s%s\n", n, path, bad ? " (rows without a value skipped)" : "");
}
void begin()
{
    if (s_row >= 0) return;
    s_row = choice(getenv("TM_BALANCE"));
    for (size_t i = tm_mods_balance().size(); i--;) read_file(tm_mods_balance()[i].c_str());      /* a later file's value counts */
}
uint32_t bits(int type, double v) { if (type == 1) { const float f = (float)v; uint32_t u; memcpy(&u, &f, 4); return u; } return type ? (uint32_t)(uint8_t)llround(v) : (uint32_t)(int32_t)llround(v); }
uint32_t want(const Var& a)
{
    if (s_online) return a.has_official && s_room != TM_BALANCE_SHIPPED ? a.official : a.own;
    return a.has_file ? a.file : a.has_official && s_row == TM_BALANCE_OFFICIAL ? a.official : a.own;
}
uint32_t have(const Var& a) { return a.type == 2 ? vm_read8(a.at) : vm_read32(a.at); }
int put() { int n = 0; for (const Var& a : s_vars) { const uint32_t v = want(a); if (have(a) == v) continue; if (a.type == 2) vm_write8(a.at, (uint8_t)v); else vm_write32(a.at, v); n++; } return n; }
uint16_t sum() { uint32_t h = 2166136261u; for (const Var& a : s_vars) if (a.has_official) { const uint32_t v = have(a); for (int i = 0; i < 4; i++) h = (h ^ (v >> 8 * i & 255u)) * 16777619u; } return (uint16_t)(h ^ h >> 16); }
int said() { const uint8_t b = vm_read8(SAYS); return b == 0xB1u ? TM_BALANCE_SHIPPED : b == 0xB2u ? TM_BALANCE_OFFICIAL : 0; }
void say(int set) { const uint8_t b = (uint8_t)(0xB0u + set); const uint16_t k = sum(); if (vm_read8(SAYS) == b && vm_read16(SUM) == k) return; vm_write8(SAYS, b); vm_write16(SUM, k); vm_write8(AGAIN, 1); }
/* Darkside, Dark Tooth and Minion turn better (the owner's orders of 2027-01-01 and 01-02): everywhere, offline and online, whichever numbers the row BALANCE stands on, and with a computer driver too. So it is no part of the two sets above and not in
 * their sum. Turning is no registered number: the title copies word 7 of a car's row (0x00F3AE08 + 0x40 x row) into the car when it is made (vehicle +0x59F0 +0x100C), and its driving (0x00089A78) turns by that x (1 - .4 x share of the top
 * speed). Here the car's own copy is more up to half of its top speed or a little more (105, 108 and 110 mph) and goes back to the row's own towards it and with turbo, so that they stay calm there. Each frame, on every PC for every such car: all agree. */
float get_f(uint32_t a) { const uint32_t u = vm_read32(a); float f; memcpy(&f, &u, 4); return f; }
void set_f(uint32_t a, float f) { uint32_t u; memcpy(&u, &f, 4); vm_write32(a, u); }
constexpr struct { uint32_t number; float more /* so much more; it turns them about a fifth faster, they slide less far */, full /* up to this share of the top speed */, calm /* nothing more from this one on */; } TURNS[] = {
    { 900u, .12f, .5f, .85f } /* Darkside. Measured in the game, 180 degrees from 30 mph 4.8 s, now 3.8; from 60 mph 5.0, now 4.2; from 90 mph 6.7, now 6.5 */,
    { 929u, .24f, .6f, .9f } /* Dark Tooth, heavier and with more pull: he is at 70 mph before he has turned round. From 30 mph 5.8 s, now 4.6; from 60 mph 6.2, now 5.1; from 90 mph 6.6, now 6.6 */,
    { 928u, .24f, .6f, .9f } /* Minion. From 30 mph 5.5 s, now 4.4; from 60 mph 6.0, now 4.8; from 90 mph 6.5, now 6.3 */ };
void trucks_turn()
{
    constexpr uint32_t HANDLING = 0x00F3AE08u, CAR = 0x59F0u, TURN = CAR + 0x100Cu, TOP = CAR + 0xFF0u /* mph */, BODY = CAR + 0x58u, V_TYPE = 0x68u, V_ROW = 0x6Cu;
    for (uint32_t i = 0, n = std::min<uint32_t>(vm_read32(0x012BB17Cu), 19u); i < n; i++) {
        const uint32_t v = vm_read32(TM_AT_ACTIVE + 4 * i); if (!v) continue; const TmNewCar* const added = tm_newcar_of(v); const uint32_t number = added ? added->type : vm_read32(v + V_TYPE);      /* an added car has its lender's number at V_TYPE */
        for (const auto& t : TURNS) if (t.number == number) {
            const uint32_t b = vm_read32(v + BODY); const float row = get_f(HANDLING + 0x40u * vm_read32(v + V_ROW) + 7 * 4), top = get_f(v + TOP); if (!b || !(top > 1) || !(row > 0)) break;
            const float x = get_f(b + 0x1B0u), y = get_f(b + 0x1B4u), share = std::sqrt(x * x + y * y) * .6818182f / top, k = std::clamp((share - t.full) / (t.calm - t.full), 0.f, 1.f), want = std::isfinite(share) ? row * (1 + t.more * (1 - k * k * (3 - 2 * k))) : row;
            if (std::isfinite(want) && get_f(v + TURN) != want) set_f(v + TURN, want);
            break; } }
}
void put_and_say(const char* why) { const int n = put(); fprintf(stderr, "[balance] %s: %s, %d numbers changed\n", why, s_online ? word(s_room) : s_row == TM_BALANCE_OFFICIAL ? word(s_row) : s_file.empty() ? "as shipped" : "as shipped, with the mods' numbers", n); fflush(stderr); }

/* A number is filed (before that it gets its value). */
void filed(ppu_context* ctx, int type)
{
    char nm[256]; uint32_t k = 0; for (const uint32_t p = (uint32_t)ctx->gpr[4]; p && k < 255; k++) if (!(nm[k] = (char)vm_read8(p + k))) break; nm[k] = 0;
    const uint32_t at = (uint32_t)ctx->gpr[5]; std::lock_guard<std::mutex> g(s_lock); begin(); s_regs++;
    static const char* const mods = getenv("TM_MODS_DIR");
    if (mods && *mods) { char v[64]; if (type == 1) snprintf(v, sizeof v, "%.9g", ctx->fpr[1]); else snprintf(v, sizeof v, "%d", type ? (int)(uint8_t)ctx->gpr[6] : (int)(int32_t)ctx->gpr[6]);
        const bool q = strpbrk(nm, ",\"") != NULL; s_names += (q ? "\"" : "") + std::string(nm) + (q ? "\"," : ",") + v + (type == 1 ? ",number\r\n" : type ? ",0 to 255\r\n" : ",whole number\r\n"); }
    if (!at) return;
    Var a = { at, type, type == 1 ? bits(1, ctx->fpr[1]) : type ? (uint32_t)(uint8_t)ctx->gpr[6] : (uint32_t)ctx->gpr[6], 0, 0, false, false };
    for (const auto& o : OFFICIAL) if (!strcmp(o.name, nm)) a.official = bits(type, o.v), a.has_official = true;
    for (const auto& o : CALYPSO) if (!strcmp(o.name, nm)) a.official = bits(type, o.v), a.has_official = true;
    if (const auto f = s_file.find(nm); f != s_file.end()) a.file = bits(type, strtod(f->second.c_str(), NULL)), a.has_file = true, s_used.insert(nm);
    if (!a.has_official && !a.has_file) return;
    s_vars.push_back(a); if (const uint32_t v = want(a); v != a.own) { if (type == 2) vm_write8(at, (uint8_t)v); else vm_write32(at, v); }
}
}   // namespace

void func_0011350C_lifted(ppu_context* ctx); void func_0011350C(ppu_context* ctx) { filed(ctx, 0); func_0011350C_lifted(ctx); }      /* int */
void func_00113584_lifted(ppu_context* ctx); void func_00113584(ppu_context* ctx) { filed(ctx, 1); func_00113584_lifted(ctx); }      /* float */
void func_00113608_lifted(ppu_context* ctx); void func_00113608(ppu_context* ctx) { filed(ctx, 2); func_00113608_lifted(ctx); }      /* uint8 */

/* A number of our own cars (tm_newcars.cpp), which the title does not file: listed for whoever makes a mod and changed by a mod like the title's. */
float tm_balance_own(const char* name, float own, bool whole)
{
    std::lock_guard<std::mutex> g(s_lock); begin();
    static std::set<std::string> listed; static const char* const mods = getenv("TM_MODS_DIR");
    if (mods && *mods && listed.insert(name).second) { char v[64]; snprintf(v, sizeof v, ",%.9g,%s\r\n", own, whole ? "whole number" : "number"); s_names += std::string(name) + v; }
    const auto it = s_file.find(name); if (it == s_file.end()) return own;
    s_used.insert(it->first); const double v = strtod(it->second.c_str(), NULL); return s_online ? own : (float)(whole ? (double)llround(v) : v);
}

/* Once a frame. host: this player is the host of the room he is in. */
void tm_balance_frame(uint32_t type, bool host)
{
    std::lock_guard<std::mutex> g(s_lock); if (s_vars.empty()) return;
    const int32_t at = type == 1u ? (int32_t)vm_read32(CLIENT) : 0; const uint32_t level = vm_read32(LEVEL); static uint32_t was_level; static bool wrong;
    if (at <= 0) {
        s_wish = 0; if (vm_read8(SAYS)) vm_write8(SAYS, 0), vm_write16(SUM, 0);      /* what the last room said is not the next one's */
        if ((s_online || s_late) && !level) { const bool back = s_online; s_online = s_late = false; s_room = 0; put_and_say(back ? "offline again" : "chosen"); } }
    else {
        const int s = said(), was = s_room; const bool first = !s_online; if (first) s_online = true, s_room = 0;
        if (host && at >= 3) { if (!s_room) s_room = s ? s : s_row == TM_BALANCE_SHIPPED ? TM_BALANCE_SHIPPED : TM_BALANCE_OFFICIAL; if (s_wish && vm_read32(STATE) == 2u) s_room = s_wish; s_wish = 0; }
        else if (s) s_room = s;
        if (s_room != (first ? 0 : was)) put_and_say(host ? "the host's choice for the room, mine" : "the host's choice for the room"); else if (first) put();      /* (not said yet: the official ones, and no mod's) */
        if (host && at >= 3) say(s_room); }
    if (level && !was_level && s_online) {      /* a match is loaded here: once more, and are they the host's? */
        const int n = put(); const uint16_t mine = sum(), his = vm_read16(SUM); wrong = said() != s_room || mine != his;
        fprintf(stderr, "[balance] match online: %s, sum %04X, the host's %04X%s%s\n", word(s_room), mine, his, wrong ? ": NOT THE SAME" : ", the same", n ? " (written again)" : ""); fflush(stderr); }
    was_level = level;
}
int tm_balance_room(void) { std::lock_guard<std::mutex> g(s_lock); return s_wish ? s_wish : s_room; }
void tm_balance_host(int set) { std::lock_guard<std::mutex> g(s_lock); if (set == TM_BALANCE_SHIPPED || set == TM_BALANCE_OFFICIAL) s_wish = set; }
void tm_balance_row(const char* v) { std::lock_guard<std::mutex> g(s_lock); begin(); const int c = choice(v); if (c != s_row) { s_row = c; s_late = true; } }

/* tm_prompts.cpp, the whole ui.gfx: the two lines in the head of GAME ROOM that say which numbers are played (func_0043D908 in tm_bots.cpp). The title has them, for its page for the
 * internet, off the screen here: they go between its signs and the type of match, and look like SCORING and its line. */
void tm_balance_movie(std::vector<uint8_t>& o)
{
    static const uint8_t was[10] = { 0xEC,3,0xC5,0xA1,0x74,0xE3,0x56,0x42,0xDB,0x43 }, now[10] = { 0xE4,3,0xC5,0xCC,0xCC,0xE6,0x66,0x43,0x22,3 }, rest[] = { 0x69,0,0x40,0x10,0,0 };      /* sprite 1004 at x -936.8 -> 996 at -710.4, scale 0.9 */
    static const struct { uint8_t y0[2], y1[2]; const char* name; } lines[] = { { { 0x87,0xA4 }, { 0x92,0x74 }, "skillFilter" }, { { 0x90,0x14 }, { 0x99,0xF4 }, "xpRankFilter" } };
    for (const auto& l : lines) {
        std::vector<uint8_t> t(was, was + 10); t.insert(t.end(), l.y0, l.y0 + 2); t.insert(t.end(), rest, rest + 6); t.insert(t.end(), l.name, l.name + strlen(l.name) + 1);
        const auto at = std::search(o.begin(), o.end(), t.begin(), t.end()); if (at == o.end()) { fprintf(stderr, "[balance] ui.gfx: no line %s\n", l.name); continue; }
        std::copy(now, now + 10, at); at[10] = l.y1[0]; at[11] = l.y1[1]; }
}

/* From the frame hook, once a match runs: the list for whoever makes a mod, and what happened. */
void tm_balance_match(void)
{
    trucks_turn();
    static bool done; if (done) return; std::lock_guard<std::mutex> g(s_lock); done = true;
    if (!s_names.empty()) { const std::string to = std::string(getenv("TM_MODS_DIR")) + "/balance_names.csv";      /* once */
        if (FILE* f = fopen(to.c_str(), "rb")) fclose(f);
        else if ((f = fopen(to.c_str(), "wb"))) { fputs("name,built-in value,kind\r\n", f); fwrite(s_names.data(), 1, s_names.size(), f); fclose(f); }
        s_names.clear(); }
    put(); std::string missing; int n = 0; for (const auto& kv : s_file) if (!s_used.count(kv.first) && n++ < 12) missing += (missing.empty() ? "" : "; ") + kv.first;
    int other = 0; for (const Var& a : s_vars) other += have(a) != a.own;
    fprintf(stderr, "[balance] %d numbers registered, %d are not the disc's now%s%s", s_regs, other, n ? ", not known here: " : "\n", missing.c_str()); if (n) fprintf(stderr, "%s (%d)\n", n > 12 ? " ..." : "", n);
}

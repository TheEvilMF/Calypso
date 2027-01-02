// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Bots in online matches: computer drivers. BCUS98106 1.06.
 *
 * The game's network play has them and no menu ever offered them: the match's settings hold the number of the last place a computer driver
 * takes while no player has it (the host's console drives them, a player who joins gets one's place, a new host takes them over). They also
 * hold how hard they are, a number nothing read. Here the host sets both where he sets up the match: two more rows under GAME ROOM >
 * SETTINGS, BOTS and BOT DIFFICULTY, and a third, BALANCE (tm_balance.cpp). The settings page (UiGameRoom) has 47 rows, 0 to 46, and its Flash pane has clips for 50.
 * At the end of the file: people who come and go while bots drive, and the sides of the bots.
 */
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_balance.h"
#include "tm_bots_director.h"
#include "tm_bots_eyes.h"
#include "tm_watch.h"
#include "tm_cage.h"
#include "tm_cage_page.h"
#include "tm_lock.h"
#include "tm_sky_rows.h"
#include "tm_who_sits.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t MODE = 0x016519D5u /* 6 nuke (no bots there), 7 the story */, AIS = 0x016519EDu /* upper half: the last place of a bot, 0 none */,
    SKILL = 0x01651A12u /* top two bits */, MOST = 0x016519DBu /* people a match has room for, and one more */, STATE = 0x016084C0u /* 2: the room, 9: a match runs */, LEVEL = 0x00F3EB44u /* 0: no match is loaded on this PC */, TYPE = 0x0156CF08u /* 1 LAN, 2 internet */, CLIENT = 0x0156CF24u /* 0: in no room, 3 the game room, 6 the match: the table in tm_online.cpp */, HOST = 0x0156CF38u /* his number */, ME = 0x01695300u, OWNER = TM_AT_OWNER /* a place's player: number of his PC, negative: nobody or the computer */,
    OWN_SKILL = 0x011F71D8u /* the player's own difficulty: 0 normal, 1 hard, 2 twisted */;
constexpr uint32_t PLAYERS = 0x01695380u, P_SIZE = 0x200u, P_NAME = 0x0Cu, P_WIDE = 0x20u, P_SIDE = 0x50u /* 0, 1; 2 none */, P_CAR = 0x104u, P_TYPE = 0x124u /* the car he wants */, P_LOADED = 0x138u /* the car he has */, P_STATE = 0x170u /* 12: in the match */, P_FLAGS = 0x17Bu /* 0x80: put his car on the map */,
    CAR = TM_AT_CARS_SEATS, C_SIZE = 0x9550u, C_WHO = 0x8E94u /* 1 a person drives, 2 the computer, 4 out of the match; 0x10 on this PC, 0x20 on another */, DATA = 0x0156F380u, D_SIZE = 0x1E0u, D_FLAGS = 0x1D0u /* what comes from another PC about a place; 0x60: how far it is on the map */;
constexpr int MAX_BOTS = (int)TM_ROOM - 2, SKILLS = 3;

int s_want, s_skill;      /* how many bots and how hard, in the room this player is the host of */
/* The title has two of them, and they can be two PCs: the HOST (002543E8, asked by number: the room, its settings, who comes in, everybody's side) and the SESSION MASTER (func_0025773C: drives the bots and counts for them). When the host leaves, the
 * next session master is the lowest number, the next host is the library's choice: with three people of whom two came in at the same moment these were two. A side that the session master gave went to nobody then (0x0B: only the
 * host's are taken): the bot on the old host's place was on no side, and nobody came into that match any more. */
bool s_host, s_master;    /* what this player is in the room he is in */
uint32_t s_waits;         /* a bit for each place a bot took over while another PC was the host, until its car is on the map */

bool in_room() { const uint32_t t = vm_read32(TYPE); return (t == 1u || t == 2u) && (int32_t)vm_read32(CLIENT) > 0; }
bool person_at(uint32_t i) { return (int8_t)vm_read8(OWNER + i) >= 0; }
bool is_driver(uint32_t i) { return person_at(i) && !tm_watches(i); }      /* a person who drives. One who only watches keeps his place, but is on no side, has no lives and wins nothing */
uint32_t driver(uint32_t i) { return vm_read32(CAR + i * C_SIZE + C_WHO); }
uint32_t drivers() { const uint32_t n = vm_read8(MOST) - 1u; return n > 16u && n <= TM_ROOM ? n : 15u; }      /* the places people and bots can have: 15 as ever (all of them in a room of 17 or 18, while there were some) */
int places() { const int n = vm_read8(MOST) - 1; return n < 1 ? 1 : n > (int)drivers() ? (int)drivers() : n; }      /* the players' in this room; the truck's comes behind them */
/* The last place of a bot has four bits: 15 there and a byte of ours, which goes out with the room's rules (0x0B), for 16 and 17. */
int last_bot() { const int n = vm_read8(AIS) >> 4, w = TM_E18_DOORS && n == 15 ? vm_read8(TM_AT_LAST_BOT) : 0; return w > 15 && w < (int)TM_DRIVERS ? w : n; }
void set_last_bot(int n) { vm_write8(AIS, (uint8_t)((vm_read8(AIS) & 15) | (n > 15 ? 15 : n) << 4)); if (TM_E18_DOORS) vm_write8(TM_AT_LAST_BOT, (uint8_t)n); }
/* A place driven by the computer: in the match with a car nobody sits in. The last place is the truck with the health. */
bool is_bot(uint32_t player) { const uint32_t car = vm_read32(player + P_CAR); return player < PLAYERS + drivers() * P_SIZE && car && vm_read32(player + P_STATE) == 12u && !(vm_read32(car + 0x8E94u) & 1u /* a person */); }
/* The game's number for "this many bots": the players have their places, the bots take the first others. */
int last_place(int bots)
{
    if (bots <= 0) return 0;
    int people = 0; for (int i = 0; i < places(); i++) people += person_at((uint32_t)i); if (people > 16) return 0;      /* a bot counts the people he could hunt; the 17th lies on one of his own clocks (518D90, +7D2C) */
    for (int i = 0; i < places(); i++) if (!person_at((uint32_t)i) && --bots == 0) return i ? i : 1;
    return places() - 1;
}
int bots_now() { const int last = last_bot(); int n = 0; if (last) for (int i = 0; i <= last && i < places(); i++) n += !person_at((uint32_t)i); return n; }
bool host_here() { const uint32_t h = vm_read32(HOST); for (uint32_t i = 0; i < TM_DRIVERS; i++) if (person_at(i) && vm_read8(OWNER + i) == h) return true; return false; }
int skill_now() { const int s = vm_read8(SKILL) >> 6; return s < SKILLS ? s : SKILLS - 1; }
void set_skill() { const uint8_t v = vm_read8(SKILL); if (v >> 6 != s_skill) vm_write8(SKILL, (uint8_t)((v & 0x3F) | s_skill << 6)); }      /* a change of the type of match puts it back to 0 */
void set_places() { set_skill(); if (vm_read32(STATE) != 2u) return; tm_cage_page_host(); const int n = vm_read8(MODE) == 6u ? 0 /* there the same bits are places for launchers */ : last_place(s_want); if (last_bot() != n) { set_last_bot(n); if (n > 14) vm_write8(0x01653B7Cu, 1); /* the host tells the room again */ fprintf(stderr, "[bots] %d in this room (places up to %d), difficulty %d\n", s_want, n, skill_now()); fflush(stderr); } }

/* the game's; the added ones: tm_newcars_list.h */
const struct { uint32_t type; const char *file, *name; } CARS[] = { { 901, "crimson", "Crimson Fury" }, { 902, "bullet", "Reaper" }, { 904, "tankcar", "Warthog" }, { 905, "sweet", "Sweet Tooth" }, { 908, "towtruck", "Junkyard Dog" },
    { 910, "muscle", "Death Warrant" }, { 912, "suv", "Outlaw" }, { 913, "roadboat", "Road Boat" }, { 914, "classic", "Roadkill" }, { 915, "esport", "Kamikaze" }, { 917, "ambu", "Meat Wagon" }, { 918, "commvan", "Vermin" }, { 919, "hearse", "Shadow" } };
const char* car_name(uint32_t type) { for (const auto& c : CARS) if (c.type == type) return c.name; if (const TmNewCar* c = tm_newcar(type)) { static thread_local char n[17]; uint32_t i = 0; for (; i < 16u && c->name[i]; i++) n[i] = (char)c->name[i]; n[i] = 0; return n; } return type == 921u ? "Axel" : nullptr; }      /* he drives only where the title itself fills a place */
/* A bot that took a leaver's place gets onto the map as one does whose time after its death is over, with the car it really has (the title goes on asking for the leaver's). */
void put_on_map(uint32_t i) { const uint32_t p = PLAYERS + i * P_SIZE; vm_write32(p + P_TYPE, vm_read32(p + P_LOADED)); vm_write8(p + P_FLAGS, vm_read8(p + P_FLAGS) | 0x80u);
    fprintf(stderr, "[bots] a bot takes place %u, car %u\n", i, vm_read32(p + P_TYPE)); fflush(stderr); }
/* The host does that. When it is the host who leaves, the title clears his place first and names the new host after: then the new host does it here. */
void waiting_bots(bool host)
{
    if (!s_waits) return;
    if (!vm_read32(LEVEL)) { s_waits = 0; return; }
    for (uint32_t i = 0; i < TM_DRIVERS; i++) if (s_waits >> i & 1u) {
        const uint32_t d = driver(i); const bool there = (vm_read8(DATA + i * D_SIZE + D_FLAGS) & 0x60u) == 0x40u;      /* the old host was here long enough to do it */
        if (there || !(d & 2u)) s_waits &= ~(1u << i);
        else if (host && (d & 0x12u) == 0x12u) { s_waits &= ~(1u << i); put_on_map(i); } }
}

/* A player who gets a bot's place is marked as not on the map yet (new_driver, below). Where another PC drives the bots its last records about the bot's car came after that and said "it is there": the player's own car never got onto the map
 * on the host's PC, until he died for the first time (12-30, three PCs: 260 s at 0, 0, 0). So the mark is taken away as long as he loads; his own first record sets it. */
void not_there_yet()      /* once a frame */
{
    for (uint32_t i = 0; i < TM_DRIVERS; i++) {
        const uint32_t a = DATA + i * D_SIZE + D_FLAGS; if (!person_at(i) || (driver(i) & 0x21u) != 0x21u /* a person on another PC */ || vm_read32(PLAYERS + i * P_SIZE + P_STATE) >= 12u || !(vm_read8(a) & 0x60u)) continue;
        vm_write8(a, vm_read8(a) & ~0x60u); static int said; if (said < 16) { said++; fprintf(stderr, "[bots] place %u: the bot's car was told again, the player's is not there yet\n", i); fflush(stderr); } }
}

/* ---- the sides ----
 * The title gives a side to people only (0x2A92C4; in the story to bots, too): its bots were on none. So TEAM LAST MAN STANDING was over after ten seconds, a team of bots had nobody who is
 * hunted, and their wrecks were nobody's points. Here the host puts each on the smaller side. What the people have chosen stays; everybody has all the sides from the host's message 0x0B. */
constexpr uint32_t SIDES_NEW = 0x01653B7Cu /* 1: the host tells the room again */, HUNTED = 0x01609100u /* a place for each side */, SET_SIDE = 0x002B8CA0u;
bool with_sides() { static const bool off = getenv("TM_NET_BOT_SIDES") && !atoi(getenv("TM_NET_BOT_SIDES")); const uint8_t m = vm_read8(MODE); return !off && m >= 3u && m <= 5u && (vm_read8(AIS) >> 4) && in_room(); }
bool bot_at(uint32_t i) { return !person_at(i) && driver(i) & 2u && vm_read32(PLAYERS + i * P_SIZE + P_STATE) == 12u; }      /* (a free place has driver 0x22 and state 0) */
uint32_t side_of(uint32_t i) { return vm_read32(PLAYERS + i * P_SIZE + P_SIDE); }
void count_sides(int n[2], int people[2], uint32_t but = TM_DRIVERS)      /* who is out of the match counts, too: he had his place on that side */
{
    n[0] = n[1] = people[0] = people[1] = 0;
    for (uint32_t i = 0; i < (uint32_t)places(); i++) { const uint32_t s = side_of(i); const bool p = is_driver(i); if (i != but && s < 2u && (p || bot_at(i))) n[s]++, people[s] += p; }
}
/* The title tells the sides once, when it gives one. That is not enough in a match that runs:
 * - Who comes in waits ten seconds for his own side ("Synchronizing Game", 0x0045A0FC) and is out again without it. The host gives him one only when his place has none (0x002A92C4); the place of a bot, or of somebody who was
 *   there when the host changed, still has one: nothing was told, and nobody ever got into such a match.
 * - A bot who takes the place of somebody who has just left has his record made anew on the other PCs, some of them after they have heard his side: he was on none there to the end.
 * So the host tells them again, 0.5, 2.5 and 5.5 s after a change. */
std::chrono::steady_clock::time_point s_again; int s_agains;
void tell_sides_again() { s_agains = 3; s_again = std::chrono::steady_clock::now() + std::chrono::milliseconds(500); }
void sides_again()      /* the host, once a frame, in every kind of match with sides (3 to 8) */
{
    static uint32_t people; uint32_t now = 0; for (uint32_t i = 0; i < drivers(); i++) if (person_at(i)) now |= 1u << i;
    const uint8_t m = vm_read8(MODE); const bool runs = m >= 3u && m <= 8u && in_room() && vm_read32(STATE) > 2u; if (runs && (now & ~people)) tell_sides_again(); people = now;
    if (!runs) s_agains = 0; else if (s_agains && std::chrono::steady_clock::now() >= s_again) { s_agains--; s_again += std::chrono::milliseconds(s_agains == 2 ? 2000 : 3000); vm_write8(SIDES_NEW, 1); }
}
void give_side(ppu_context* ctx, uint32_t i, const char* why)
{
    int n[2], people[2]; count_sides(n, people, i); const uint32_t s = n[0] != n[1] ? n[1] < n[0] : people[1] > people[0];      /* as many on both: with the people */
    { Frame f(ctx); f.call(SET_SIDE, PLAYERS + i * P_SIZE, s); } n[s]++; vm_write8(SIDES_NEW, 1); tell_sides_again();
    fprintf(stderr, "[bots] place %u %s side %u: %d against %d\n", i, why, s + 1, n[0], n[1]); fflush(stderr);
}
void sides(ppu_context* ctx)      /* the host, once a frame */
{
    sides_again(); static int uneven; if (vm_read8(MODE) == 7u) return;
    if (vm_read32(STATE) == 2u) { uneven = 0; for (uint32_t i = 0; i < drivers(); i++) if (!person_at(i) && side_of(i) < 2u) vm_write32(PLAYERS + i * P_SIZE + P_SIDE, 2); return; }      /* in the room a place without a person has none: who comes next is put where the title wants him */
    if (!with_sides() || !vm_read32(LEVEL)) { uneven = 0; return; }
    for (uint32_t i = 0; i < (uint32_t)places(); i++) if (bot_at(i) && side_of(i) > 1u) give_side(ctx, i, "is on");
    if (vm_read8(MODE) == 4u) return;      /* there a side gets smaller because it loses */
    int n[2], people[2]; count_sides(n, people); const uint32_t more = n[1] > n[0]; if (n[more] - n[!more] < 2) { uneven = 0; return; }
    if (++uneven < 60) return;      /* somebody may be on his way in or out */
    uneven = 0; for (uint32_t i = (uint32_t)places(); i--;) if (bot_at(i) && side_of(i) == more && i != vm_read8(HUNTED) && i != vm_read8(HUNTED + 1u)) { give_side(ctx, i, "goes to"); return; }
}
/* ---- the points, for who comes into a running match ----
 * Everybody's points are counted from the rows of those he has blown up, and a newcomer has these only from message 0x0D. Each player sends his own every 11 s; for the bots the host sends one each 10 s, but only of the
 * places below the NUMBER of the last one, so that one never, and each time it starts his own 11 s again: with bots his own row never goes out. A newcomer's list stayed too low until the end of the match.
 * Here the host sends one more each second, his own and the bots' in turn: all are through in 15 s at most. They are totals, one that comes twice changes nothing. */
void tell_rows(ppu_context* ctx, uint32_t me)      /* the host, once a frame, before the title sends */
{
    constexpr uint32_t AT = DATA + 0x63544u, START = DATA + 0x64060u /* of the packet that is being filled; room for 0x558 */, OWN_TIMER = TM_AT_OWN_TIMER, SEND_ROW = 0x002619C8u;
    static std::chrono::steady_clock::time_point next; static uint32_t place; static int said;
    if (vm_read32(STATE) != 9u || !vm_read32(LEVEL) || vm_read8(MODE) == 7u || !(vm_read8(AIS) >> 4)) return;
    const auto now = std::chrono::steady_clock::now(); if (now < next || vm_read32(AT) - vm_read32(START) > 0x280u /* much to say already: the next frame */) return;
    for (uint32_t k = 1; k <= drivers(); k++) {
        const uint32_t i = (place + k) % drivers(), p = PLAYERS + i * P_SIZE; if (vm_read32(p + P_STATE) != 12u || (p != me && !bot_at(i)) || tm_watches(i)) continue;
        place = i; next = now + std::chrono::seconds(1); const uint32_t timer = vm_read32(OWN_TIMER);
        { Frame f(ctx); f.call(SEND_ROW, DATA, i); } vm_write32(OWN_TIMER, timer);
        if (said < 16) { said++; fprintf(stderr, "[bots] the host tells the row of place %u\n", i); fflush(stderr); }
        return; }
}
}   // namespace

static void (*s_who_sits)(ppu_context*);
static void who_sits(ppu_context* ctx) { tm_who_sits(ctx, s_who_sits); }
/* Once a frame. A room starts without bots; its host's choice is written while no match is on, because the places change as players come
 * and go. Whoever takes a room over keeps the bots it has. TM_NET_BOTS, TM_NET_BOT_SKILL: what an own room starts with (tests). */
void tm_bots_frame(ppu_context* ctx, uint32_t type)
{
    if (!s_who_sits && (s_who_sits = (void (*)(ppu_context*))ppu_lookup_function(0x00276824u))) ppu_register_function(0x00276824u, who_sits);
    if (type != 1u && type != 2u) return;
    static bool room_was; static int beat; const uint32_t me = vm_read32(ME);
    if ((int32_t)vm_read32(CLIENT) <= 0) s_host = s_master = room_was = false, beat = 0, s_waits = 0;
    else if (me && beat++ % 16 == 0) {
        const auto ask = [&](uint32_t at) { Frame f(ctx); if (at) f.call(at); else { func_0025773C(ctx); drain(ctx); } return (ctx->gpr[3] & 0xFFu) != 0; };      /* the title's own questions. game.dat holds exactly the functions that are named in our code: 002543E8 is not one of them, 0025773C is and must stay one, or its id changes */
        const bool host = ask(0x002543E8u), master = ask(0); if (host != s_host || master != s_master) { fprintf(stderr, "[bots] this player is %s\n", host ? master ? "the host and drives the bots" : "the host, another PC drives the bots" : master ? "not the host but drives the bots" : "a guest"); fflush(stderr); }
        if (host && !s_host) {
            bool alone = !room_was; for (uint32_t i = 0; i < TM_DRIVERS; i++) if (PLAYERS + i * P_SIZE != me && vm_read32(PLAYERS + i * P_SIZE + P_STATE)) alone = false;
            if (alone) { const char *b = getenv("TM_NET_BOTS"), *d = getenv("TM_NET_BOT_SKILL"); s_want = b ? atoi(b) : 0; if (s_want < 0 || s_want > MAX_BOTS) s_want = 0; s_skill = d ? atoi(d) % SKILLS : std::min<int>(vm_read8(OWN_SKILL), SKILLS - 1); /* as hard as the bots he plays against alone (GAME SETUP), until he chooses another */ }
            else if (!room_was) { s_want = bots_now(); s_skill = skill_now(); }
            fprintf(stderr, "[bots] host of a room, %s: %d\n", alone ? "a new one" : "taken over", s_want); fflush(stderr); }
        if (!host && host_here() && (!room_was || (vm_read8(MODE) != 6u && (!s_want /* the room's settings may come after the place */ || vm_read32(STATE) == 2u)))) { s_want = bots_now(); s_skill = skill_now(); }      /* the next host may be this PC: the choice is known while the old one is here */
        s_host = host; s_master = master; room_was = room_was || host || host_here();      /* (while he makes a room he is not its host yet) */
        waiting_bots(master);
        if (host) set_places();
    }
    if (s_host) sides(ctx);
    if (vm_read8(AIS) >> 4) not_there_yet();
    if (s_master && me) tell_rows(ctx, me);
    if (!(vm_read8(AIS) >> 4)) return;
    if (me && vm_read8(MODE) == 6u && (int32_t)vm_read32(CLIENT) > 0) { vm_write8(AIS, vm_read8(AIS) & 15); return; }      /* whatever the host says: see func_001DAD9C */
    for (uint32_t i = 0; i < TM_DRIVERS; i++) {      /* a bot is called like its car (the title: like the car's file, or like the player whose place it took) */
        const uint32_t p = PLAYERS + i * P_SIZE; const char* n = is_bot(p) ? car_name(vm_read32(p + P_TYPE)) : nullptr; if (!n) continue;
        char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(p + P_NAME + k); s[16] = 0; if (!strcmp(s, n)) continue;
        const uint32_t l = (uint32_t)strlen(n); for (uint32_t k = 0; k < 16; k++) vm_write8(p + P_NAME + k, k < l ? (uint8_t)n[k] : 0);
        for (uint32_t k = 0; k < 20; k++) vm_write16(p + P_WIDE + 2 * k, k < l ? (uint16_t)(uint8_t)n[k] : 0); }
}
/* Which car a bot gets (the game's own draw takes Shadow every third time and leaves five cars out): all of them in turn, in a new order each time. */
void tm_bot_car(ppu_context* ctx)
{
    constexpr int N = (int)(sizeof CARS / sizeof *CARS); static uint32_t bag[N + TM_NEWCARS_MOST]; static int left; static uint32_t x = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() | 1u;
    { const uint32_t i = ((uint32_t)ctx->gpr[28] - PLAYERS) / P_SIZE; if (s_host && i < drivers() && with_sides() && side_of(i) > 1u) give_side(ctx, i, "starts on"); }      /* before his car gets its place on the map */
    if (!left) { for (const auto& c : CARS) bag[left++] = c.type; for (uint32_t i = 0; i < tm_newcars_n; i++) if (tm_newcar_may(tm_newcar_type(i))) bag[left++] = tm_newcar_type(i); }      /* the new ones where their files are */
    x ^= x << 13; x ^= x >> 17; x ^= x << 5; const int k = (int)(x % (uint32_t)left); const uint32_t t = bag[k]; bag[k] = bag[--left];
    ctx->gpr[3] = ctx->gpr[30] = t; fprintf(stderr, "[bots] a bot in car %u\n", t); fflush(stderr);
}
/* The in-game menu's score page, the list on the screen (it had bots in DEATHMATCH only) and the lives of a side in TEAM LAST MAN STANDING ask "is a person driving?" of
 * each place and leave the bots out, which the ranking has: for a bot the question goes to the player at this PC instead. */
void tm_score_bot(ppu_context* ctx) { const uint32_t me = vm_read32(ME); if (me && is_bot((uint32_t)ctx->gpr[3])) ctx->gpr[3] = me; }
/* the same for two more places: every place needs a hook of its own (post_lift.py) */
void tm_score_bot_list(ppu_context* ctx) { tm_score_bot(ctx); }      /* 28FAE4: the list on the screen */
void tm_score_bot_lives(ppu_context* ctx) { tm_score_bot(ctx); }     /* 298628: a side's lives in TEAM LAST MAN STANDING */

/* A computer driver starts: how good it is (0.2, 0.5 or 0.7, which decides its aim, its choice of weapons, how it follows and flees) comes from
 * the player's own difficulty. In an online match it is the room's. */
/* In ELECTRIC CAGE a computer driver has a way of its own, along the points of the area: the title lets it only while the match is for that (0Eh where otherwise KILL LIMIT and so on stand, as in the story's cage). Online the match is
 * for an ordinary limit, so 0Eh stands there just while a driver starts or thinks. */
struct InCage { static constexpr uint32_t GOAL = 0x016519D6u; uint8_t was = 0; const bool on; explicit InCage(bool may = true) : on(may && tm_cage_on() && in_room() && !vm_read8(MODE) && tm_cage_zone(nullptr, nullptr) >= 0) { if (on) { was = vm_read8(GOAL); vm_write8(GOAL, 0x0E); } } ~InCage() { if (on) vm_write8(GOAL, was); } InCage(const InCage&) = delete; };
void func_004F2ED8_lifted(ppu_context* ctx);
void func_004F2ED8(ppu_context* ctx)
{
    if (!in_room() || vm_read8(MODE) == 7u) { func_004F2ED8_lifted(ctx); return; }
    const uint32_t ai = (uint32_t)ctx->gpr[3]; const uint8_t own = vm_read8(OWN_SKILL); vm_write8(OWN_SKILL, (uint8_t)skill_now());
    { const InCage c; func_004F2ED8_lifted(ctx); drain(ctx); } vm_write8(OWN_SKILL, own);
    const uint32_t u = vm_read32(ai + 0x7E04u); float f; memcpy(&f, &u, 4); static int said; if (said++ < 40) { fprintf(stderr, "[bots] driver %08X: difficulty %d, skill %.2f\n", ai, skill_now(), f); fflush(stderr); }
}

/* ---- the rows ---- */
namespace {
constexpr int ROWS = 6, LOCK = 5 /* LOCK VEHICLE & SIDEARM (tm_lock.h) */, SKY = 3 /* the first of TIME OF DAY and WEATHER (tm_sky_rows.h) */, ROW[ROWS] = { 47, 48, 49, 50, 51, 52 }, COUNT[ROWS] = { MAX_BOTS + 1, SKILLS, 2 /* BALANCE: Calypso's numbers, the disc's (tm_balance.cpp) */, TM_SKY_VALUES[0], TM_SKY_VALUES[1], 2 };
int rows() { return tm_sky_rows_room() ? ROWS : SKY; }      /* a film of a mod has no line for more */
constexpr uint32_t TEXTS = 0x00EEF000u;      /* unused, see tm_pc_options.cpp */
struct { uint32_t page, box[ROWS]; int shown[ROWS], top; bool laid; } s_ui;      /* UiGameRoom, the choosers, what their lines say; the first row in the window, and whether the rows lie as place_rows laid them */

uint32_t put8(uint32_t at, const char* s) { uint32_t i = 0; for (; s[i]; i++) vm_write8(at + i, (uint8_t)s[i]); vm_write8(at + i, 0); return at; }
uint32_t put16(uint32_t at, const char* s) { uint32_t i = 0; for (; s[i]; i++) vm_write16(at + 2 * i, (uint16_t)(uint8_t)s[i]); vm_write16(at + 2 * i, 0); return at; }
uint32_t pane() { return put8(TEXTS, "_pane_unrankedSettings"); }
uint32_t trans(Frame& f, uint32_t id) { return f.call(0x0035AE68u, put8(TEXTS + 0x20u, "trans"), id); }      /* the game's text in the player's language */
uint32_t label(Frame& f, int r)
{
    if (r == LOCK) return tm_lock_word(TM_LOCK_LABEL);
    if (r >= SKY) return tm_sky_label(r - SKY);
    if (r == 2) return put16(TEXTS + 0x60u, "BALANCE");
    const uint32_t bots = trans(f, 144); if (!r) return bots;
    return vm_read16(bots) == 'B' && vm_read16(bots + 2) == 'O' && vm_read16(bots + 4) == 'T' && vm_read16(bots + 6) == 'S' && !vm_read16(bots + 8) ? put16(TEXTS + 0x40u, "BOT DIFFICULTY") : trans(f, 19);
}
uint32_t set_text(int set) { return set == TM_BALANCE_SHIPPED ? put16(TEXTS + 0x90u, "AS SHIPPED") : put16(TEXTS + 0x70u, "CALYPSO"); }
uint32_t value(Frame& f, int r, int i) { return r == LOCK ? tm_lock_word(i ? TM_LOCK_ON : TM_LOCK_OFF) : r >= SKY ? tm_sky_value(r - SKY, i) : r == 2 ? set_text(i ? TM_BALANCE_SHIPPED : TM_BALANCE_OFFICIAL) : !r && i > 14 ? put16(TEXTS + 0xD0u + 8u * (uint32_t)(i - 15), i == 15 ? "15" : i == 16 ? "16" : "17") : trans(f, r ? 26u + (uint32_t)i /* NORMAL, HARD, TWISTED */ : i ? 2900u + (uint32_t)i : 146u /* OFF */); }
int chosen(int r) { return s_ui.box[r] ? (int8_t)vm_read8(s_ui.box[r] + 0x30u) : 0; }
bool on_page(uint32_t page) { return page && page == s_ui.page && s_ui.box[0] && s_ui.box[1] && s_ui.box[2]; }

/* One row as the page makes its own (func_0042D60C, ENVIRONMENTAL PENALTY). */
void make_row(Frame& f, uint32_t page, uint32_t mgr, int r)
{
    const auto text = [&](uint32_t x, uint32_t s) { return f.call(0x005F7F54u, mgr, x & 0xFFFFu, vm_read16(page + 0xA96u), s); };
    const uint32_t list = vm_read32(page + 0x23Cu), row = f.call(0x005E6348u, mgr, 4); vm_write8(row + 0x84u, vm_read8(page + 0xAB0u));
    f.call(0x005E696Cu, row, text(vm_read16(page + 0xA94u) - 10u, label(f, r)));
    f.call(0x005CE164u, f.call(0x005D8C24u, row, 0), 16, 1);
    const uint32_t box = f.call(0x005F12A0u, mgr, (uint32_t)COUNT[r]); s_ui.box[r] = box; s_ui.shown[r] = 0;
    for (int i = 0; i < COUNT[r]; i++) f.call(0x005F1874u, box, text(vm_read16(page + 0xA94u) + 40u, value(f, r, i)));
    f.call(0x005E696Cu, row, box + 4u);
    for (uint32_t i = 0; i < 2; i++) f.call(0x005E696Cu, row, text(vm_read16(page + 0xA98u + 2 * i), f.call(0x0035AE68u, put8(TEXTS + 0x28u, "notrans"), 3 + i)));      /* the arrows */
    f.call(0x005E41F8u, page, (uint32_t)ROW[r], label(f, r), value(f, r, 0), pane());
    f.call(0x005F1874u, list, row);
    const uint32_t item = f.call(0x005D8C24u, list + 4u, (uint32_t)ROW[r]);
    f.call(0x005CE504u, item, 4, 1); f.call(0x005CE164u, item, 4, 0); vm_write16(item + 8u, 220); vm_write16(item + 10u, 32);
}
void show_rows(Frame& f, uint32_t page)      /* the bots': not for nuke */
{
    const uint32_t list = vm_read32(page + 0x23Cu); const bool nuke = (int8_t)vm_read8(vm_read32(page + 0x488u) + 0x30u) == 6;
    for (int r = 0; r < 2; r++) f.call(0x005CE164u, f.call(0x005D8C24u, list + 4u, (uint32_t)ROW[r]), 4, nuke ? 1 : 0);
}
/* Where the rows stand. The title's own function for it (0x0044F338, called by name in the game file, once a frame) knows the rows 0 to 49: those behind it were never seen, and with the cursor on one of them the list jumped to its
 * top. So, behind the page's turn and in the same way, all of them once more as soon as the window comes to ours; before that ours are put away. */
void place_rows(ppu_context* ctx, uint32_t page)
{
    constexpr uint32_t TOP = 0x017C7510u, END = 0x017C7514u, WINDOW = 0x00F52888u; constexpr int TITLE = 50;
    if (!on_page(page) || rows() <= SKY || !vm_read32(page + 0x58u) || vm_read32(page + 0x164u) != 1u || vm_read32(page + 0xE4u) != 2u) return;
    Frame f(ctx); const uint32_t list = vm_read32(page + 0x23Cu), pane_at = page + 0x128u; const int n = std::min<int>(vm_read8(list + 0x20u), 64), room = std::max(1, (int)vm_read32(WINDOW)), at = (int8_t)vm_read8(list + 0x30u);
    int in[64], count = 0, sel = 0, first = 64; for (int i = 0; i < n; i++) { if (f.call(0x005CE198u, f.call(0x005D8C24u, list + 4u, (uint32_t)i), 4) & 0xFFu) continue; if (i == at) sel = count; if (i >= TITLE) first = std::min(first, count); in[count++] = i; }
    int top = at < TITLE ? (int)vm_read32(TOP) : s_ui.top; if (sel < top) top = sel; else if (sel >= top + room) top = sel - room + 1; top = std::clamp(top, 0, std::max(0, count - room)); s_ui.top = top;
    const bool all = top + room >= first; if (!all && !s_ui.laid) return; s_ui.laid = all;
    const auto clip = [&](const char* name, bool there) { f.call(0x005E2FACu, page, pane_at, put8(f.local(0), name), there); };
    if (all) { clip("arrow_up", top > 0); clip("arrow_down", top + room < count); vm_write32(TOP, (uint32_t)top); vm_write32(END, (uint32_t)(top + room - 1)); }
    for (int i = all ? 0 : first; i < count; i++) {
        const bool there = i >= top && i < top + room; char name[16]; snprintf(name, sizeof name, "line%d", in[i]);
        if (there) { const uint32_t w = put8(f.local(0), name); f.c->gpr[3] = page; f.c->gpr[4] = w; f.c->gpr[7] = pane_at; f.c->fpr[1] = 180.0; f.c->fpr[2] = 175.0 + 37.0 * (i - top); f.run(0x005E51A8u); }
        clip(name, there);      /* one that is scrolled away lies where it was: the mouse would find it there */
        f.call(0x005E463Cu, page, (uint32_t)in[i], there, pane_at); }
}
void (*s_turn)(ppu_context*);
void turn(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; s_turn(ctx); drain(ctx); place_rows(ctx, page); }      /* the page's own, once a frame, called through its class */
}   // namespace

void func_00433E50_lifted(ppu_context* ctx);      /* the page is built */
void func_00433E50(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], mgr = (uint32_t)ctx->gpr[4]; func_00433E50_lifted(ctx); drain(ctx);
    Frame f(ctx); s_ui.page = page; for (uint32_t& b : s_ui.box) b = 0; for (int r = 0; r < rows(); r++) make_row(f, page, mgr, r);
    s_ui.top = 0; s_ui.laid = true; if (!s_turn && (s_turn = (void (*)(ppu_context*))ppu_lookup_function(0x00458A48u))) ppu_register_function(0x00458A48u, turn);
    tm_cage_page_built(page); fprintf(stderr, "[bots] the match's settings have the bots' rows\n"); fflush(stderr);
}
void func_004478FC_lifted(ppu_context* ctx);      /* which rows the type of match has */
void func_004478FC(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; func_004478FC_lifted(ctx); drain(ctx); if (on_page(page)) { Frame f(ctx); show_rows(f, page); } }
void func_0043B900_lifted(ppu_context* ctx);      /* the rows take the room's settings */
void func_0043B900(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], from = (uint32_t)ctx->lr; func_0043B900_lifted(ctx); drain(ctx); tm_cage_page_filled(ctx, page, from);
    if (on_page(page)) { Frame f(ctx); f.call(0x005F1DB8u, s_ui.box[0], (uint32_t)s_want); f.call(0x005F1DB8u, s_ui.box[1], (uint32_t)s_skill); f.call(0x005F1DB8u, s_ui.box[2], tm_balance_room() == TM_BALANCE_SHIPPED); for (int r = SKY; r < rows(); r++) f.call(0x005F1DB8u, s_ui.box[r], r == LOCK ? (uint32_t)tm_lock_room() : (uint32_t)tm_sky_place(r - SKY, tm_sky_room())); }
}
void func_0044D0A4_lifted(ppu_context* ctx);      /* the room takes the rows' settings and sends them to the others */
void func_0044D0A4(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; tm_cage_page_before(ctx, page); const bool cage = tm_cage_page_chosen(page); tm_cage_page_as_dm(page);
    if (on_page(page)) { s_want = chosen(0); s_skill = chosen(1); tm_balance_host(chosen(2) ? TM_BALANCE_SHIPPED : TM_BALANCE_OFFICIAL); if (rows() > SKY) { tm_sky_host(tm_sky_chosen(chosen(SKY), chosen(SKY + 1))); tm_lock_host(chosen(LOCK) == 1); } fprintf(stderr, "[bots] the host chose %d, difficulty %d\n", s_want, s_skill); fflush(stderr); }
    func_0044D0A4_lifted(ctx); drain(ctx); tm_cage_page_taken(ctx, page, cage);
    if (on_page(page)) set_places();
}
void func_0044F87C_lifted(ppu_context* ctx);      /* once a frame: the lines of changed rows */
void func_0044F87C(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; tm_cage_page_back(ctx, page);
    if (on_page(page) && vm_read32(page + 0x58u)) for (int r = 0; r < rows(); r++) { const int i = chosen(r); if (i == s_ui.shown[r] || i < 0 || i >= COUNT[r]) continue;
        Frame f(ctx); f.call(0x005E4494u, page, (uint32_t)ROW[r], label(f, r), value(f, r, i), pane()); s_ui.shown[r] = i; }
    func_0044F87C_lifted(ctx);
}
void func_004488EC_lifted(ppu_context* ctx);      /* once a frame: what the row under the cursor is about */
void func_004488EC(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], list = vm_read32(page + 0x23Cu); tm_cage_page_before(ctx, page); const int at = list ? (int8_t)vm_read8(list + 0x30u) : -1; const bool changed = (int8_t)vm_read8(0x00F52BD7u) != at || vm_read8(page + 0x1EC7u);
    const bool cage = !at && tm_cage_page_chosen(page) && (changed || (int8_t)vm_read8(0x00F52BD8u) != 7 /* the type, */ || vm_read8(0x00F52BD9u) != vm_read8(vm_read32(page + 0x490u) + 0x30u) /* what it is for: with one of them changed the title says it anew */);
    func_004488EC_lifted(ctx); drain(ctx); tm_cage_page_as_dm(page);
    if (cage) { Frame f(ctx); const uint32_t s = tm_cage_word(TM_CAGE_HINT); f.call(0x005FB6D0u, vm_read32(vm_read32(page + 0x22Cu) + 0x10u), s); f.call(0x005DEBC8u, page, pane(), put8(TEXTS + 0x30u, "hint_long"), s, 0); }
    if (!on_page(page) || !changed || at < ROW[0] || at > ROW[rows() - 1]) return;
    Frame f(ctx); const uint32_t s = at == ROW[LOCK] ? tm_lock_word(TM_LOCK_HINT) : at >= ROW[SKY] ? tm_sky_hint(at - ROW[SKY]) : put16(TEXTS + 0x100u, at == ROW[2] ? "Balance: Damage, health and recharge of some cars, for everybody in this room." : at == ROW[0] ? "Bots: Computer drivers in the match. One makes room when a player joins." : "Bot Difficulty: How well the bots aim, fight and get away.");
    f.call(0x005FB6D0u, vm_read32(vm_read32(page + 0x22Cu) + 0x10u), s); f.call(0x005DEBC8u, page, pane(), put8(TEXTS + 0x30u, "hint_long"), s, 0);
}

/* Which numbers the room plays with, for everybody in it: two lines in the head of the page, right of its signs. The title has them for its page for the internet (skillFilter,
 * xpRankFilter) and empties them here in every frame. */
void func_0043D908_lifted(ppu_context* ctx); void tm_room_name(ppu_context* ctx, uint32_t page);      /* tm_online.cpp */ void tm_door_head(ppu_context* ctx, uint32_t page);      /* tm_door.cpp */
/* The room's TIME OF DAY and WEATHER behind the name of its map, for everybody in it. The title writes that name only when it is another one, so ours goes over it in every picture, and as made it is told to write its own again. */
static void sky_head(ppu_context* ctx, uint32_t page)
{
    constexpr uint32_t NAME = 0x1B9Au /* 24 letters */, SEEN = 0x1F20u; static bool ours; const uint8_t b = vm_read32(TYPE) == 1u ? tm_sky_room() : 0; if (!b) { if (ours) vm_write32(page + SEEN, 0xFFFFFFFFu); ours = false; return; }
    ours = true; Frame f(ctx); const uint32_t at = f.local(0x20); if (!vm_read16(page + NAME)) return;
    tm_sky_behind(at, page + NAME, b, TM_SKY_HEAD); f.call(0x005DEBC8u, page, 0x00CCCF00u /* "_gameRoom" */, put8(f.local(0), "levelTxt"), at, 0);
}
void func_0043D908(ppu_context* ctx)      /* once a frame: the head of the page */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; func_0043D908_lifted(ctx); drain(ctx); tm_room_name(ctx, page); tm_watch_page(ctx, page); tm_door_head(ctx, page); tm_cage_page_back(ctx, page); tm_cage_page_head(page); sky_head(ctx, page); tm_lock_head(ctx, page); const int set = vm_read32(TYPE) == 1u ? tm_balance_room() : 0; if (!set) return;
    Frame f(ctx); f.call(0x005DEBC8u, page, 0x00CCCF00u /* "_gameRoom" */, 0x00CCD5D0u, put16(TEXTS + 0x60u, "BALANCE"), 0); f.call(0x005DEBC8u, page, 0x00CCCF00u, 0x00CCD618u, set == TM_BALANCE_SHIPPED ? put16(TEXTS + 0xC0u, "SHIPPED") : put16(TEXTS + 0xA8u, "CALYPSO"), 0);
}

/* ---- People who come and go while bots drive. ---- */
void func_002AB1D4_lifted(ppu_context* ctx);
void func_002AB1D4(ppu_context* ctx)      /* on every PC: a player has left his place (r4). While bots are wanted the title gives his car to the computer, but only below the last bot's place, also where no match is loaded, and it never puts the car on the map. */
{
    const uint32_t i = (uint32_t)ctx->gpr[4]; const uint8_t was = vm_read8(AIS); const int last = last_bot(); if (i >= TM_DRIVERS || !last || !in_room()) { func_002AB1D4_lifted(ctx); return; }
    const bool match = vm_read32(LEVEL) != 0;
    if (!match) vm_write8(AIS, was & 15);      /* nobody drives on this PC yet: a free place */
    else if ((int)i == last && last < (int)drivers() && vm_read8(MODE) != 6u) set_last_bot(last + 1);
    func_002AB1D4_lifted(ctx); drain(ctx); if (last > 15 || !match) set_last_bot(last); vm_write8(AIS, was);
    if (!match || !(driver(i) & 2u)) return;
    if (driver(i) & 0x10u) put_on_map(i); else s_waits |= 1u << i;      /* the host drives it, the others have it from him */
}
/* A player gets a bot's place. What was known about the bot's car says "it is on the map", so on the other PCs the player's never got there. */
static void new_driver(uint32_t i) { const uint32_t a = DATA + i * D_SIZE + D_FLAGS; vm_write8(a, vm_read8(a) & ~0x60u); }
void func_002AFB24_lifted(ppu_context* ctx);
void func_002AFB24(ppu_context* ctx)      /* the host says who has which place (r5) */
{
    const uint32_t i = (uint32_t)ctx->gpr[5]; const bool bot = i < TM_DRIVERS && (driver(i) & 2u); func_002AFB24_lifted(ctx); drain(ctx);
    if (bot) new_driver(i);
}
void func_002ACCEC_lifted(ppu_context* ctx);
void func_002ACCEC(ppu_context* ctx)      /* somebody has connected; the host gives him a place. What is here stays the last thing that is done */
{
    uint32_t bots = 0; for (uint32_t i = 0; i < TM_DRIVERS; i++) if (driver(i) & 2u) bots |= 1u << i;
    func_002ACCEC_lifted(ctx); drain(ctx);
    for (uint32_t i = 0; i < TM_DRIVERS; i++) if (bots >> i & 1u && !(driver(i) & 2u)) new_driver(i);
}
/* LAST MAN STANDING with bots that can lose, too. The title puts only its people out when their last life is over (0x002C7184); a computer driver came back for ever. Here he goes as they do: after as many deaths, after the same wait, with the same word to the others.
 * The PC that drives him, the host, puts him out; the others have it from the records about his car, as they have it for people. Where a team shares its lives nobody goes, people as little as bots: there it ends with the time. */
static bool own_lives() { const uint8_t mode = vm_read8(MODE); return (vm_read8(AIS) >> 4) && in_room() && (mode == 1u || (mode == 4u && !(vm_read8(0x016519ECu) & 4u /* shared */))); }
void func_002C3968_lifted(ppu_context* ctx);
void func_002C3968(ppu_context* ctx)      /* a driver who is dead (r4: his place) waits for his next car */
{
    constexpr uint32_t SCORES = 0x015FB624u, LIVES = 0x016519DAu /* how often one comes back */, WAIT = 0x00F3EB58u /* seconds */, P_DEAD = 0x68u /* he has been for so many */, RANK = 0x015FE7B9u /* how many were still in it when he went; 0: he is */, R_SIZE = 0x3BCu;
    const uint32_t i = (uint32_t)ctx->gpr[4] & 0xFFu, p = PLAYERS + i * P_SIZE; func_002C3968_lifted(ctx); if (i >= drivers() || !own_lives() || !is_bot(p)) return;
    drain(ctx); Frame f(ctx); const uint32_t s = f.call(0x00298020u, SCORES, i), c = CAR + i * C_SIZE;
    const bool back = (int32_t)vm_read32(p + P_DEAD) >= (int32_t)vm_read32(WAIT) /* floats, not below 0: their bits have the same order */ || vm_read8(p + P_FLAGS) & 0x80u /* a bot whose wreck is gone already does not wait */;
    if (!s || vm_read16(s + 0x12u) <= vm_read8(LIVES) || !back) return;
    f.call(0x000D446Cu, c);      /* he is out */
    if (f.call(0x0025773Cu) /* this PC is the host */) {
        uint8_t left = 0; for (uint32_t k = 0; k < TM_DRIVERS; k++) left += k != i && vm_read32(PLAYERS + k * P_SIZE + P_STATE) == 12u && !vm_read8(RANK + k * R_SIZE) && !tm_watches(k);
        vm_write8(RANK + i * R_SIZE, left); f.call(0x002619C8u, DATA, i); }      /* tells the others */
    f.call(0x000D44FCu, c);      /* his car goes */
}
/* ---- Who wins a match of lives when the last person is out and bots still drive ----
 * It is over then (0x2C44DC). The title has a winner only when one has more lives left than all others: with people it is over when one is left, so that is a tie only when the time runs out. The bots that are left often have as many
 * (with RESPAWN COUNT 0 always one), and the title said "Tie Game!". Here the best of them is the winner: more lives, more kills, the first place. Who is out stands behind them in the order he went, the last one first (the title: in no order).
 * It holds for LAST MAN STANDING, and in teams for the side that has more cars left, then for the one with the best car. A tie when the time runs out stays one, and without bots everything is the title's. */
constexpr uint32_t TABLE_OF_SCORES = 0x015FB624u, T_SIZE = 0x54u, T_POINTS = 0x0Cu /* here: lives left, 0: out */, T_KILLS = 0x10u,  T_SIDE_LIST = 0x948u, T_LIST = 0x9C8u /* places, the best first, -1: no more */;
static struct { bool on; uint32_t people, there; uint8_t side[TM_DRIVERS]; } s_lives;      /* the match as it was in its last picture: at its end the title forgets who is out, in the room everybody's side */
static void look_who_drives()      /* once a frame on every PC, before the title asks whether it is over */
{
    const uint32_t state = vm_read32(STATE); if (state > 2u && state < 9u) s_lives.on = false; if (state != 9u) return;
    s_lives.on = own_lives(); s_lives.people = s_lives.there = 0; if (!s_lives.on) return;
    for (uint32_t i = 0; i < drivers(); i++) { const uint32_t d = driver(i), s = vm_read32(PLAYERS + i * P_SIZE + P_STATE); if (!(d & 3u) || (s != 12u && s != 13u) || tm_watches(i)) continue; s_lives.there |= 1u << i; if (d & 1u) s_lives.people |= 1u << i; s_lives.side[i] = (uint8_t)side_of(i); }
}
static int32_t lives_of(uint32_t i) { return (int32_t)vm_read32(TABLE_OF_SCORES + i * T_SIZE + T_POINTS); }
static bool lives_match() { return s_lives.on && in_room(); }
static bool bots_alone()      /* no person has a life left, and a bot has */
{
    if (!lives_match()) return false;
    bool bot = false; for (uint32_t i = 0; i < drivers(); i++) if (s_lives.there >> i & 1u && lives_of(i) > 0) { if (s_lives.people >> i & 1u) return false; bot = true; }
    return bot;
}
static bool better(uint32_t a, uint32_t b, bool alone)
{
    const int32_t x = lives_of(a), y = lives_of(b); if (x != y) return x > y;
    if (x <= 0) { constexpr uint32_t WENT = 0x015FE7B9u /* how many were still in it when he went */, R_SIZE = 0x3BCu; return vm_read8(WENT + a * R_SIZE) < vm_read8(WENT + b * R_SIZE); }
    if (!alone) return false;      /* as the title has them */
    const uint32_t k = vm_read16(TABLE_OF_SCORES + a * T_SIZE + T_KILLS), l = vm_read16(TABLE_OF_SCORES + b * T_SIZE + T_KILLS); return k != l ? k > l : a < b;
}
static void put_in_order(uint32_t list, uint32_t most)
{
    uint32_t at[TM_DRIVERS], n = 0; for (; n < most; n++) { at[n] = vm_read32(list + 4 * n); if (at[n] >= TM_DRIVERS) break; }
    const bool alone = bots_alone(); std::stable_sort(at, at + n, [&](uint32_t a, uint32_t b) { return better(a, b, alone); });
    for (uint32_t i = 0; i < n; i++) if (vm_read32(list + 4 * i) != at[i]) vm_write32(list + 4 * i, at[i]);
}
void func_00296530_lifted(ppu_context* ctx);
void func_00296530(ppu_context* ctx) { func_00296530_lifted(ctx); if (!lives_match()) return; drain(ctx); put_in_order(TABLE_OF_SCORES + T_LIST, TM_DRIVERS); }      /* everybody in the order of his points */
void func_00297DB8_lifted(ppu_context* ctx);
bool tm_eighteen_teams(ppu_context* ctx);      /* tm_eighteen_pages.cpp: more than 16 rows */
void func_00297DB8(ppu_context* ctx) { if (!tm_eighteen_teams(ctx)) func_00297DB8_lifted(ctx); if (!lives_match()) return; drain(ctx); for (uint32_t s = 0; s < 2; s++) put_in_order(TABLE_OF_SCORES + T_SIDE_LIST + s * 0x40u, 16); }      /* the same for each side */
void func_00298094_lifted(ppu_context* ctx);
void func_00298094(ppu_context* ctx)      /* the points of the sides: a side's lives */
{
    func_00298094_lifted(ctx); if (!lives_match()) return;
    drain(ctx); const uint32_t a = TM_AT_SIDES, b = a + T_SIZE; const int32_t n = (int32_t)vm_read32(a); if (vm_read8(MODE) != 4u || n != (int32_t)vm_read32(b) || n <= 0 || !bots_alone()) return;
    int cars[2] = {}; uint32_t best = TM_DRIVERS; for (uint32_t i = 0; i < drivers(); i++) if (s_lives.there >> i & 1u && s_lives.side[i] < 2u && lives_of(i) > 0) { cars[s_lives.side[i]]++; if (best >= TM_DRIVERS || better(i, best, true)) best = i; }
    if (best >= TM_DRIVERS) return;
    const uint32_t s = cars[0] != cars[1] ? cars[1] > cars[0] : s_lives.side[best]; vm_write32(a + s * T_SIZE, (uint32_t)n + 1u); vm_write32(TM_AT_SIDES_BEST, (uint32_t)n + 1u);      /* (no page shows the number) */
    static int said; if (said++ < 8) { fprintf(stderr, "[bots] no person is left and both sides have %d lives: side %u wins with %d cars against %d\n", n, s + 1, cars[s], cars[!s]); fflush(stderr); }
}
void func_00298B74_lifted(ppu_context* ctx);
void func_00298B74(ppu_context* ctx)      /* who has won, -1: a tie. For the words at the end and the page RESULTS */
{
    func_00298B74_lifted(ctx); if (!lives_match()) return;
    drain(ctx); int32_t w = (int32_t)ctx->gpr[3]; const bool alone = bots_alone(); if (w < 0 && alone) w = (int32_t)vm_read32(TABLE_OF_SCORES + T_LIST);
    if (w >= 0 && w < (int32_t)drivers() && vm_read32(STATE) == 2u && !person_at((uint32_t)w)) for (uint32_t k = 0; k < 5; k++) vm_write32(PLAYERS + w * P_SIZE + P_NAME + 4 * k, vm_read32(TM_AT_NAMES + w * 0x14u + 4 * k));      /* in the room his place is free: the name he had in the match */
    static int32_t said = -2; if (vm_read32(STATE) != 2u && w != said) { said = w; fprintf(stderr, "[bots] the winner is place %d%s: %d lives, %d kills\n", w, alone ? ", no person is left" : "", w < 0 ? 0 : lives_of((uint32_t)w), w < 0 ? 0 : vm_read16(TABLE_OF_SCORES + w * T_SIZE + T_KILLS)); fflush(stderr); }
    ctx->gpr[3] = (uint64_t)(int64_t)w;
}
void func_00299250_lifted(ppu_context* ctx);
void func_00299250(ppu_context* ctx)      /* the place somebody (r4) ends on, from 0, for the voice: everybody who is out had the same */
{
    const uint32_t i = (uint32_t)ctx->gpr[4]; func_00299250_lifted(ctx); if (!lives_match()) return;
    drain(ctx); if ((int32_t)ctx->gpr[3] < 0) return; for (uint32_t k = 0; k < TM_DRIVERS; k++) if (vm_read32(TABLE_OF_SCORES + T_LIST + 4 * k) == i) { ctx->gpr[3] = k; return; }
}
void func_002C93E4_lifted(ppu_context* ctx);
void func_002C93E4(ppu_context* ctx)      /* how many people of a side (r4) are left: the bots of that side are as good. For the end of a match, "no mercy" and the words about team mates */
{
    const uint32_t side = (uint32_t)ctx->gpr[4]; func_002C93E4_lifted(ctx); if (!with_sides()) return;
    drain(ctx); uint32_t n = 0; for (uint32_t i = 0; i < drivers(); i++) { const uint32_t s = vm_read32(PLAYERS + i * P_SIZE + P_STATE), d = driver(i); n += (d & 7u) == 2u && (s == 12u || s == 13u) && side_of(i) == side;
        n -= tm_watches(i) && (d & 5u) == 1u && s >= 8u && s <= 12u && side_of(i) == side; }      /* the title has counted him: a person who is not out yet */
    ctx->gpr[3] = (uint32_t)ctx->gpr[3] + n;
}
/* Whom a computer driver hunts. The title's choice (0x513EF0, 0x5147F4) are the people, all of them, whatever their side: his own mates had him behind them. In teams he takes the nearest of the others instead, a person or a bot, and stays with him. */
static uint32_t car_at(uint32_t i) { const uint32_t v = i < TM_DRIVERS ? vm_read32(0x012BB0F0u + 4 * i) : 0; return v && vm_read32(v + 0x8Cu) == 4u && vm_read32(v + 0x4CE0u) >> 30 & 1u && vm_read32(v + 8u) ? v : 0; }      /* as the title asks: it is there and whole */
static float at(uint32_t car, uint32_t k) { const uint32_t w = vm_read32(vm_read32(car + 8u) + 0x40u + 4 * k); float f; memcpy(&f, &w, 4); return f; }
void func_005129C0_lifted(ppu_context* ctx);
void tm_e18_test_fire(ppu_context* ctx, uint32_t ai);
void func_005129C0(ppu_context* ctx)      /* a computer driver thinks, once a frame */
{
    constexpr uint32_t PREY = 0x7EA4u /* a place; 255 nobody */, V_PLACE = 0x4F54u; static uint8_t foe[TM_DRIVERS];
    const uint32_t ai = (uint32_t)ctx->gpr[3]; tm_bots_direct(ctx, ai);      /* who attacks, who gathers: before it is asked whom he hunts */
    const uint32_t car = with_sides() ? vm_read32(ai) : 0, me = car ? vm_read8(car + V_PLACE) : 255u;
    if (me < drivers() && side_of(me) < 2u && vm_read32(car + 8u)) {
        const uint32_t side = side_of(me), t = vm_read8(ai + PREY); const auto good = [&](uint32_t i) { return i < drivers() && i != me && side_of(i) == (side ^ 1u) && !(driver(i) & 4u) && car_at(i); };
        if (t < drivers() && side_of(t) == side) {
            uint32_t f = foe[me]; if (!good(f)) { f = 255; float best = 0; for (uint32_t i = 0; i < drivers(); i++) if (good(i)) {
                float d = 0; for (uint32_t k = 0; k < 3; k++) { const float x = at(car_at(i), k) - at(vm_read32(ai), k); d += x * x; } if (f == 255u || d < best) f = i, best = d; }
                foe[me] = (uint8_t)f; static int said; if (said++ < 40) { fprintf(stderr, "[bots] place %u, side %u: not after his mate %u but after %d\n", me, side + 1, t, f == 255u ? -1 : (int)f); fflush(stderr); } }
            vm_write8(ai + PREY, (uint8_t)f); } }
    /* In ELECTRIC CAGE the title's way of its own (the 0Eh) is only for one who is outside and drives in; inside they fight as everywhere. */
    { const InCage c(tm_bots_drives_in(ai)); if (c.on) tm_watch_bots_cage(ctx, ai); else tm_watch_bots(ctx, ai); tm_bots_eyes_before(ctx, ai); tm_bots_head_before(ctx, ai); func_005129C0_lifted(ctx); drain(ctx); tm_bots_head_after(ctx, ai); tm_bots_eyes_after(ai); }
    tm_bots_thought(ai);
    tm_e18_test_fire(ctx, ai);
}
void func_002C40F0_lifted(ppu_context* ctx);
void func_002C40F0(ppu_context* ctx)      /* is the match over? Once a frame on every PC, the host decides */
{
    look_who_drives(); static bool rivals; const uint8_t was = vm_read8(AIS); int cars = 0;
    for (uint32_t i = 0; i < drivers() /* not the truck with health behind them: with it one was never alone */; i++) { const uint32_t s = vm_read32(PLAYERS + i * P_SIZE + P_STATE), d = driver(i); cars += (d & 3u) && !(d & 4u /* he has lost his last car */) && (s == 12u || s == 13u); }
    if (vm_read32(STATE) != 9u) rivals = false; else if (cars > 1) rivals = true;
    const bool over = (was >> 4) && in_room() && vm_read8(MODE) == 1u && rivals && cars < 2; if (over) vm_write8(AIS, was & 15);
    const int stands = tm_watch_alone(); const uint32_t who = CAR + (uint32_t)std::max(stands, 0) * C_SIZE + 0x8E94u; if (stands >= 0) vm_write32(who, vm_read32(who) & ~4u);      /* somebody watches bots alone: "no more players" would end it after ten seconds */
    func_002C40F0_lifted(ctx); if (!over && stands < 0) return;
    drain(ctx); if (over) vm_write8(AIS, was); if (stands >= 0) vm_write32(who, vm_read32(who) | 4u);
}
/* A vehicle for a place above the last (memory of somebody else) is refused in func_001DAD9C, tm_newcars.cpp. */

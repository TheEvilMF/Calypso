// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The special attacks of Crazy 8, Yellow Jacket, Twister, Dragula and Mr. Slam (cars 925, 926, 927, 916 and 906: tm_newcars.h). BCUS98106 1.06.
 *
 *   Crazy 8        Static Field: arcs to the nearest car all round, every press of the button a surge.   Alternate: Surge, a charge to let go at the right moment.
 *   Yellow Jacket  Stingers: eight stakes stand out, fly in a star, or go off by themselves in a ram.    Alternate: Molotov Cocktail; to the rear three in a row.
 *   Twister        Tornado Spin: up on her nose, whirls round everybody near and throws them.            Alternate: Tornado Cyclone ahead of her; to the rear a dust devil.
 *   Dragula        Soul Dragger: a skull that drags a car to it by a whip of lightning and blows up.     Alternate: Hell Turbine, a hard push with a jet of fire behind.   (tm_newcars_dragula.inc)
 *   Minion         Four Horsemen: four shots, each a horseman of fire. Alternate: Mark of the Beast, a pentagram in the road under the enemy, and hell opens.   (tm_newcars_minion.inc, tm_newcars_minion_special.inc)
 *   Mr. Slam       Grand Slam: grabs a car with his bucket, beats it on the road three times, throws it. Alternate: Road Breaker, a crack that tears ahead and throws cars up.   (tm_newcars_slam.inc)
 *
 * One class for all five: the program's plain special (0x193AC0) with eight slots of its own. What a car does is its state (launcher+0x140). The car's owner changes it
 * and sends it with the program's message 0x5B (state and victim, 4 bytes; three more of them for the place of a skull); every PC draws it and works out its own cars: damage goes through the victim's own routine,
 * which takes health only where the victim is driven, and only cars simulated here are moved. Shots use the program's message 0x16.
 * A message can get lost: the owner repeats his state twice a second, and a copy of his car never changes a state by itself, it only goes quiet and waits for his word.
 *
 * Who a car is comes from tm_newcar_of(), never from the question whether his files are here: a PC without them has to work out the same hits.
 * What the car's file may have for its special (all optional): switch number 197 with two children, 0 nothing, 1 = the special is ready or running (stakes out, arms with
 * their bulbs, jets); class 4018 = one stake, class 4020 = the bottle, front along +y, both BEHIND the car's own class in the root group.
 *
 * TM_NEWCAR_LOG=1 writes a line for every state, hit and throw, so that two PCs can be compared.
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <utility>
#include <vector>
#include "tm_eighteen.h"
#include "tm_newcars.h"
#include "tm_newcars_beat.h"
#include "tm_newcars_fans.h"
#include "tm_newcars_hatch.h"
#include "rsx_live_draw.h"
#include "tm_test_env.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void func_001BF3E8_lifted(ppu_context*); void func_001C6C40_lifted(ppu_context*); void func_0026D2D4_lifted(ppu_context*);

namespace {
/* ---- the numbers to play with: feet, seconds, points of health, feet per second. Recharge: tm_newcars_rows.inc ---- */
/* Crazy 8, Static Field: 42 points when the button is held, 75 at most with the fastest taps. */
constexpr float LINK_REACH = 125, LINK_BREAK = 170, LINK_BLIND = .5f /* so long something may stand between them */, LINK_TIME = 2.5f, LINK_TICK = .25f, LINK_DMG = 2, SURGE_DMG = 2.2f,
                SURGE_FAST = .09f /* between two taps */, SURGE_SLOW = .25f /* held */;
/* Crazy 8, Surge: a mere tap must be weak, or nobody would charge. */
constexpr float SURGE_REACH = 150, SURGE_CONE = .707f, TOO_SHORT = .5f, MAX_FROM = 1, MAX_TO = 1.5f, TOO_LONG = 2, BURST_TIME = 2, BURST_DMG[3] = { 60, 80, 40 } /* normal, MAX, weak */;
/* Yellow Jacket: a stake each eighth of the circle, the front three home in; the ram adds to the program's own damage. */
constexpr float STAR_REACH = 300, STAR_CONE = .64f, STAKE_DMG = 17, STAKE_TURN = 4.8f /* how hard they steer */, STAKE_SPEED = 440, STAKE_LIFE = .6f, STAKE_SIZE = .6f /* of the borrowed missile */, RAM_DMG = 25, RAM_TURBO = 35, RAM_PUSH = 45, RAM_LIFT = 16, REFIT = 1,
                BOTTLE_DMG = 20, BOTTLE_FALL = 80, HOLD_MAX = .8f, THROW_NEAR = 60, THROW_FAR = 160, BURN_TIME = 6, POOL_TIME = 6, POOL_SIZE = 9;
/* Twister: up on the ring for one round, then off, however fast she is (until 1.1.3 she only knocked them aside above 40 mph, two feet up: since the caught cars pass her by nothing slows her down any more, and nobody was lifted). Above 50 mph (40 until 1.1.10) the throw costs FAST_DMG only. */
constexpr float RISE = .25f, SPIN_TIME = 5.5f, SETTLE = .3f, SPIN_REACH = 28, SPIN_RING = 11.5f, SPIN_HIGH = 14, ROUND = .6f, SPIN_DMG = 60, TAP_DMG = 3.75f, FAST_DMG = 20, FAST = 73.3f,
                CYC_TIME = 6, CYC_AHEAD = 20, CYC_REACH = 15, CYC_RING = 8, CYC_HIGH = 9, CYC_DMG = 15, CYC_THROW = 20, DEVIL_TIME = 5, DEVIL_BEHIND = 14, DEVIL_REACH = 10, DEVIL_DMG = 30;
constexpr int TAPS = 8 /* that count */, CYC_MOST = 3 /* victims */;
/* Dragula, the skull: how far it flies (from a standing car; a car ahead changes it, SKULL_LEAD seconds of the own speed come on top), how high it hangs, alone and with a car under it, and how far its whip reaches. 60 points when everything hits, 20 more by the fire when he does not put it out. */
constexpr float SKULL_AHEAD = 80, SKULL_LEAST = 60, SKULL_MOST = 100, SKULL_SHORT = 36 /* when it has somebody it stops so far from him, if it can: a way to drag him */, SKULL_LEAD = 1, SKULL_AIM = .86f, SKULL_FLY = 1.25f, SKULL_LIFE = 5.5f /* when nobody is caught */, SKULL_HIGH = 8, SKULL_OVER = 16, SKULL_ROOM = 5 /* under a ceiling (with a car under it its horns end 8.7 ft over its middle, its chin 6.3 below) */, SKULL_WALL = 9 /* before a wall */,
                WHIP = 42, WHIP_TURNS = 2.2f /* a second */, WHIP_FLIES = 5 /* while the skull flies: it must not miss whom it passes */, WHIP_FROM = .15f, DRAG_MOST = 28, DRAG_GRIP = 200 /* feet a second in a second: a fast car is not stopped at once */, DRAG_TIME = 4.2f /* from the touch to the explosion, whatever happens */, DRAG_STUCK = 1.1f /* so long something may hold him */, DRAG_LOST = 140, LET_BE = 3 /* so long no other skull takes him afterwards: several of them would hand him on for ever */,
                HANG_UP = 3, HANG_TURN = 5.5f, TOUCH_DMG = 6, HELD_DMG = 2 /* every quarter of a second */, HELD_FROM = 1.2f, SKULL_DMG = 25, SKULL_BY = 20 /* others near it */, SKULL_REACH = 24, SKULL_OUT = 90, SKULL_UP = 60 /* a second in the air, 14 ft high */;
/* Dragula, the turbine. */
constexpr float HOWL = .35f, PUSH_TIME = 3, PUSH_HARD = 110, PUSH_KICK = 12, PUSH_TOP = 285 /* his own turbo makes 267 */, PUSH_DMG = 25 /* on top of the program's ram, and he burns */, JET_LONG = 32, JET_DMG = 2 /* every fifth of a second */, JET_MOST = 20;

enum { CRAZY8, YELLOW, TWISTER, DRAGULA, SLAM, MINION, DARKTOOTH, PIZZA, SPECTRE, THUMPER, WIDOW, KINDS_ };      /* = TmNewCarSpecial: the kind, not the car */
static_assert((int)CRAZY8 == TM_SPECIAL_CRAZY8 && (int)MINION == TM_SPECIAL_MINION && (int)DARKTOOTH == TM_SPECIAL_DARKTOOTH && (int)WIDOW == TM_SPECIAL_WIDOW && (int)KINDS_ == TM_SPECIALS);
enum { IDLE = 0, ARMED = 1 /* in the hand and ready: the others see it */, SAYS_CAR = 2 /* no state: which car a computer driver has, say_cars() */, PAUSE = 3,
       LINK_A = 0x14, LINK_B = 0x15, CHARGE = 0x16, BURST = 0x17, BURST_MAX = 0x18, BURST_WEAK = 0x19,      /* Crazy 8; A <-> B = one surge */
       READY = 0x14, FIRED = 0x15, HOLD = 0x16, RAMMED = 0x17,                                               /* Yellow Jacket */
       SPIN_A = 0x14, SPIN_B = 0x15, DOWN = 0x16, CYCLONE = 0x17, THROW = 0x18, DEVIL = 0x19,               /* Twister; A <-> B = one tap */
       SKULL = 0x17, DRAG = 0x18, BURSTS = 0x19, TURBINE = 0x1A, PLACE_X = 0x1D, PLACE_Y, PLACE_Z,           /* Dragula; the last three are no states: the message carries where the skull hangs, where Mr. Slam's crack begins */
       S_LUNGE = 0x14, S_HOLD = 0x15, S_MISS = 0x16, S_FIST = 0x17, S_ROAD = 0x18, S_DROP = 0x19,          /* Mr. Slam; HOLD again = the next blow; its word: held_word(); ROAD: the way, 4096 to the full turn; DROP: nobody is in the bucket any more, it goes home */
       M_RIDE = 0x17, M_MARK = 0x18, M_STAR = 0x19 };                                                        /* Minion: the horsemen at this enemy; the shell of the mark goes up; the mark is here: its word is the way one point of the star shows, 4096 to the full turn */

/* ---- the program ---- */
constexpr uint32_t NET = 0x156F380u, CLIENT = 0x156CF24u, ROOM = 0x1608280u, WEAPONS = 0x12C4250u, SHOTS = 0x12CB590u, SHOT = 0xCF0u, RECORDS = 0x14D0D90u, RECORD = 0x210u, CARS = TM_AT_ACTIVE, NCARS = 0x12BB17Cu,
    PLAYERS = 0x1695380u, PLAYER = 0x200u, BY_PLAYER = 0x12BB0F0u, MODE = 0x16519D5u, NOW = 0x17DFD70u, DT = 0x17DFD88u, SLOWED = 0x17DFD94u /* 1, less in slow motion */, PLAIN = 0xCFDC40u, TOC = 0xF31AC0u, HUD = 0xF3F0A8u,
    CAMERAS = 0xFBCE40u /* one for each player here */, FRAME = 0x194B524u /* the number of the frame that is being worked out */, SUN_WAY = 0x196BF80u /* the way the sunlight goes */, SOUNDS = 0x19489CCu /* 26 places for the shots' explosions: nothing of the program's own follows a car there */;
constexpr int N_SHOTS = 640;
/* Weapon types that the program knows but never fires (SEDAN_MISSILE, SEMI_SUPER_GRENADE, AXEL_CRUSH, BOSS1_TURRET_ROUND; Axel's and Warthog's crush are 0x53, SUPER_CRUSH: looked for in every maker of a shot and of a hit,
 * 12-23): ours, so that every PC knows what hit whom. The table has no room for a 127th (126, and behind it other tables; 0x1ED828 refuses 0x7E and up). Only their name, look, push and sounds are ours in the program's
 * tables. Never their points: these three words have names in the title's own list of numbers, BALANCE and a mod's balance.csv write there (Crazy 8's field hit with 80 instead of 2 because of it). */
constexpr uint32_t T_STAKE = 0x21, T_BOTTLE = 0x2C, T_ARC = 0x43, T_WIND = 0x55;
constexpr uint32_t V_HEALTH = 0x28, V_TYPE = 0x68, V_KIND = 0x94, V_LIST = 0x168, V_SPECIAL = 0x2D40, V_REGAIN = 0x3BBC, V_CAR = 0x41F0, V_PAD = 0x4CDC, V_LIFE = 0x4CE0, V_SHIELD = 0x4D4C /* seconds left */, V_BODY = 0x5A48;
/* Sounds: a record, or a pair of them, the second for everybody but the player who fires. All end by themselves but the LOOPs (hum). Chosen by measuring: audio.md 13, a tool of ours. */
constexpr uint32_t shot_sounds(uint32_t type, uint32_t part = 4) { return 0x1941844u + 0xE0u * type + part; }      /* the table of the shots: +4 start, +0x2C hit, +0x54 explosion */
constexpr uint32_t LOOP_BUZZ = 0x192810Cu /* shockwave_charge_lp: 164 Hz, 25 pulses a second, as the old Crazy 8 */, LOOP_CRACKLE = 0x1928120u /* weapon-freeze-active-lp */, ZAP = 0x1928814u /* weapon-shield-impact, 0.5 s */, DISCHARGE = shot_sounds(0x1B) /* weapon-freeze-launch */,
    FIZZLE = 0x1927D70u /* v-turbo_no_juice */, NOBODY = 0x19288DCu /* weapon-sniper-lock_lost: without a place */, CLANK = 0x19286E8u /* rpg_projectile_attach */, SALVO = shot_sounds(0x25) /* GREN-LNCH */, BANG = 0x1928C10u /* MINE-EXPLO-NEAR */, CRUNCH = 0x192838Cu /* mag_ram_lrg */,
    IGNITE = 0x1928530u /* weapon-napalm-launch */, JET = 0x1928CD8u /* swt_jet_pack_startup */, SHOCK = shot_sounds(0x47) /* SHOCKWAVE-LNCH, 2.5 s */, TOSS = 0x19283C8u /* MAG-TOSS */;

/* ---- our own memory: TM_NC_SPECIAL ---- */
constexpr uint32_t VT = TM_NC_SPECIAL, OPD = VT + 0x100, BOLT = VT + 0x180, BOLT_THICK = VT + 0x200, BOLT_RED = VT + 0x268, BOLT_WHIP = VT + 0x2D0, TEXT = VT + 0x340 /* room for 15 */,
    HAND = 0x7F24D000u /* four lasting particles for each car; since there are 18 cars this, PLACE and DRAGGED lie behind the blocks of the five (tm_newcars_widow_fold.inc ends at 7F24C51F) */, PLACE = HAND + 0x200u /* a matrix for each car: the foot of Twister's storm, Dragula's skull */, NOISES = VT + 0xC00 /* up to VT + 0x1200: the storm's sounds */,
    POINT = VT + 0x1200 /* a block of damage: one point */, OWN = VT + 0x1280 /* up to VT + 0x16A0: the whole records of stake and bottle, with our points */, DRAGGED = PLACE + 0x800u /* a point for each car, ..7F24DBFF: whom its skull drags (his noise follows it) */;
constexpr uint32_t own_record(uint32_t type) { return OWN + (type == T_BOTTLE) * RECORD; }
constexpr uint32_t FN = 0xF100u;      /* our slots as functions of the program: addresses that nobody has */
/* What a storm sounds like: sounds of the program's weapons and cars by their names (audio.md 13; how loud they are: our notes). First six that go on until they are ended,
 * one over the other: a roar, wind, a gust, the rumble below it all, a fire that a train roars like, metal that scrapes over the road (group 21, the deepest of the bank, goes to the subwoofer's channel alone and is not heard on two speakers). Then single ones: it breaks out of the ground, a blow that is felt more than heard, lightning, pieces that meet in the air, that land; and it runs down. */
enum { ROAR, WIND, GUST, DEEP, TRAIN, SCRAPE, LOOPS, ERUPTS = LOOPS, BLOW, STRIKES, CLASHES, LANDS, DIES, NOISES_ };
constexpr struct { const char* name; bool pair /* "name_r" for everybody else */; uint32_t bank; } NOISE[NOISES_] = { { "v_super_turbo_sweetener_lp", false, 5 }, { "rpg_thrust_lp", false, 5 }, { "v-super-turbo", true, 2 }, { "weapon-napalm-thrust-lp", false, 5 }, { "fire_train", false, 5 }, { "tank_car_crush_grind_lp", true, 5 },
    { "tank_car_slam_launch_hit_ground", true, 5 }, { "swt_shockwave_launch", true, 5 }, { "shockwave_impact", false, 5 }, { "mag_ram_sml", true, 5 }, { "v_impact_car_m", false, 2 }, { "tank_car_power_down", true, 5 } };
constexpr uint32_t storm_sound(int i) { return NOISES + 0x80u * (uint32_t)i; }      /* two records of 0x14 bytes, their names at +0x28 and +0x50 */
enum { NO_TARGET, LOST, MAX, STATIC_FIELD, SURGE, STINGERS, MOLOTOV, TORNADO, TWISTING, DUST_DEVIL, SOUL_DRAGGER, HELL_TURBINE, GRAND_SLAM, ROAD_BREAKER };      /* texts, 0x40 bytes each */
constexpr const char* WORDS[] = { "NO TARGET", "CONNECTION LOST", "MAX ATTACK", "Static Field", "Surge", "Stingers", "Molotov Cocktail", "Tornado Spin", "Tornado Cyclone", "Dust Devil", "Soul Dragger", "Hell Turbine", "Grand Slam", "Road Breaker" };
constexpr uint32_t word(int i) { return TEXT + 0x40u * (uint32_t)i; }

/* Particles of our own, each a copy of a type that comes near (specials.md 18) with other numbers. Times in 1/30 s, feet, feet per 1/30 s.
 * They are NOT rows of the program's three tables: until 1.1.12 they were, rows that "nothing uses" as far as the calls in its code say. But many of its effects take the number out of data: 81 and 82 are the flame and the smoke of
 * Crimson Fury's flame thrower (29 + 58: no flame there means no ray, no damage), 74 to 79 exhaust fires, 71, 72, 7B what is left of a house. Once an added car was in a match, those were gone until the program was closed.
 * The program takes any number below B9, with its sign, and only ever multiplies it: numbers from LOOK_OURS on lie in the same three tables, but far behind and before them, in memory that nobody has (the numbers below).
 * Nobody may ever write a row below B9 again. */
constexpr uint32_t LOOK_OURS = 0x81680000u, LOOK_ROWS = 32;
constexpr uint32_t look_def(uint32_t id) { return 0xF6C1F8u + 0x50u * id; }        /* ours: 7176C1F8 .. */
constexpr uint32_t look_curve(uint32_t id) { return 0xF6FC20u + 0x120u * id; }     /* ours: 95F6FC20 .. */
constexpr uint32_t look_em(uint32_t id) { return 0xF7CD78u + 0x58u * id; }         /* ours: 7CB7CD78 .. */
static_assert(look_def(LOOK_OURS) == 0x7176C1F8u && look_curve(LOOK_OURS) == 0x95F6FC20u && look_em(LOOK_OURS) == 0x7CB7CD78u);
constexpr uint32_t SPARKS = LOOK_OURS, CRACKLE = LOOK_OURS + 1, BALL = LOOK_OURS + 2, DARK = LOOK_OURS + 3, DUST = LOOK_OURS + 4, EMBER = LOOK_OURS + 5, FOUNTAIN = LOOK_OURS + 6, CLODS = LOOK_OURS + 7, COMET = LOOK_OURS + 8, PALE = LOOK_OURS + 9;      /* 10, 11: Dark Tooth; 12 to 15: Spectre; 16 to 18: White Widow */
struct Look { uint32_t id, from; int lasts /* 0 = until it is ended */; float life[2], rate, angle[2], speed[2], follows /* share of its carrier's speed */, start[2], size[2], drag, grow, lift /* over the life; KEEP = as in the type it comes from */; uint32_t glow /* 0..255 at its birth */, colour[8]; };
constexpr float KEEP = -1;
constexpr Look LOOKS[] = {      /* from 8E: streaks, as long as they are fast, the size is their thickness; the others puffs */
    { SPARKS,  0x8E, 2, {  6, 13 }, 16,   {   0, 360 }, {  .5f, 1.3f }, .25f, { 1, 3 },    { .12f, .2f },  -1, -1, -1,  255, { 0xFFF0FFFF, 0xE0B0FFFF, 0xB070FFFF, 0x9050FFE0, 0x8040FFC0, 0x7030FFA0, 0x6020FF70, 0x5018FF30 } },
    { CRACKLE, 0x8E, 0, {  4,  7 },  4,   {   0, 360 }, {  .3f,  .8f }, 1,    { 2, 4 },    { .1f, .14f },  -1, -1, -1,  255, { 0xFFF0FFFF, 0xD0A0FFFF, 0xA060FFFF, 0x8048FFE0, 0x7038FFC0, 0x6028FFA0, 0x5018FF70, 0x4010FF30 } },
    { FOUNTAIN, 0x8E, 0, { 8, 15 },  8,   {   0, 150 }, { 1, 2.2f },     .5f, { 1, 3 },    { .12f, .2f },  -1, -1, -1,  255, { 0xFFF4FFFF, 0xF0C8FFFF, 0xC880FFFF, 0xA058FFF0, 0x8840FFD8, 0x7030FFB0, 0x5820FF78, 0x4010FF30 } },
    { BALL,    0x0D, 0, {  4,  6 },  .5f, {   0,   0 }, { 0, 0 },        1,   { 0, .3f },  { 1.3f, 2.1f }, -1, .1f, -1, 255, { 0xFFF6E0FF, 0xFFE8C8FF, 0xFFD4C8FF, 0xF0B4E8FF, 0xD090FFFF, 0xB070FFC0, 0x9050FF80, 0x7030FF20 } },      /* the light a Surge gathers in */
    { EMBER,   0x8A, 0, {  7, 11 },  .5f, {   0, 360 }, { 0, .05f },     1,   { 0, .8f },  { 4.5f, 6.5f }, 0, 0, 0,     160, { 0xFF402000, 0xFF3818B0, 0xFF3014B0, 0xFF2810A0, 0xF0200C88, 0xE0180860, 0xD0100430, 0xC0080000 } },      /* the red glow of its victim */
    { DARK,    0x42, 0, { 20, 20 }, 1000, {   0,   0 }, { 0, 0 },         0,   { 0, 0 },    { .5f, 1 },      0, 0, 0,   0,   { 0x1C161100, 0x1C1611FF, 0x1E1813E0, 0x201A15B8, 0x241D178C, 0x28211A5C, 0x2C251D2C, 0x30292000 } },      /* Twister's bands of dust; these three are set by funnel(), the age picks the colour */
    { PALE,    0x42, 0, { 20, 20 }, 1000, {   0,   0 }, { 0, 0 },         0,   { 0, 0 },    { .4f, 1 },      0, 0, 0,   0,   { 0x58493900, 0x584939F0, 0x5A4B3BCC, 0x5C4D3DA0, 0x5E4F3F74, 0x6051414A, 0x62534324, 0x64554500 } },
    { DUST,    0x51, 0, { 20, 20 }, 1000, {   0,   0 }, { 0, 0 },         0,   { 0, 0 },    { 1, 2 },        0, 0, 0,   0,   { 0x30271E00, 0x30271EF0, 0x332A21CC, 0x362D24A0, 0x3A312874, 0x3E352C4A, 0x42393024, 0x463D3400 } },
    { CLODS,   0x52, 0, { 14, 26 },  2.5f, {  25,  62 }, { 1, 1.9f },     .6f, { 1, 3 },    { .16f, .5f },   .01f, 0, -.045f, 0, { 0x2A2119FF, 0x2A2119FF, 0x2A2119FF, 0x2A2119FF, 0x2A2119FF, 0x2A2119FF, 0x2A2119FF, 0x2A211900 } },      /* what it tears out of the ground; it falls back */
    { COMET,   0x8A, 0, {  3, 5.5f }, 16, {   0,   6 }, {  .3f,  .5f }, 0,    { 0, 1.5f }, { .7f, 1.05f }, -1, .2f, -1,   255, { 0xFFE090FF, 0xFFB040FF, 0xFF8020E8, 0xF06010C8, 0xC04008A0, 0x90280478, 0x60180250, 0x30080020 } } };

/* ---- small helpers ---- */
struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(V3 a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 a) { return a * (1 / (len(a) + .001f)); } V3 flat(V3 v) { v.z = 0; return v; }
float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
uint32_t rd(uint32_t a) { return vm_read32(a); }
void wr(uint32_t a, uint32_t v) { vm_write32(a, v); }
uint32_t bits(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
float rf(uint32_t a) { return tm_float(a); }
void wf(uint32_t a, float f) { tm_float(a, f); }
V3 rv(uint32_t a) { return { rf(a), rf(a + 4), rf(a + 8) }; }
void wv(uint32_t a, V3 v, float w = 0) { wf(a, v.x); wf(a + 4, v.y); wf(a + 8, v.z); wf(a + 12, w); }
void upright(uint32_t m, V3 at) { wv(m, { 1, 0, 0 }); wv(m + 16, { 0, 1, 0 }); wv(m + 32, { 0, 0, 1 }); wv(m + 48, at, 1); }
uint64_t hi(V3 v) { return (uint64_t)bits(v.x) << 32 | bits(v.y); }
uint64_t lo(V3 v, float w = 1) { return (uint64_t)bits(v.z) << 32 | bits(w); }
double now() { const uint64_t v = vm_read64(NOW); double d; memcpy(&d, &v, 8); return d; }
float dt() { return rf(DT) * rf(SLOWED); }
float chance() { static uint32_t x = 0x2545F491u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (float)(x >> 8) / 16777216.f; }      /* 0..1: only for looks and the bots' patience, never for a hit */

/* A call with whole registers r3.., floats f1.., and words on the stack from [sp+0x70]. */
struct Game : Frame {
    using Frame::Frame;
    uint32_t go(uint32_t fn, std::initializer_list<uint64_t> r = {}, std::initializer_list<double> f = {}, std::initializer_list<uint64_t> st = {})
    {
        int i = 3; for (uint64_t v : r) c->gpr[i++] = v;
        i = 1; for (double v : f) c->fpr[i++] = v;
        i = 0; for (uint64_t v : st) vm_write64(sp + 0x70u + 8u * (uint32_t)i++, v);
        return run(fn);
    }
    uint32_t virt(uint32_t obj, uint32_t slot, std::initializer_list<uint64_t> r = {}, std::initializer_list<double> f = {})      /* r: r4.. */
    { int i = 4; for (uint64_t v : r) c->gpr[i++] = v; return go(rd(rd(rd(obj) + slot)), { obj }, f); }
    double f1() const { return c->fpr[1]; }
};

struct Catch { uint32_t veh; float t, rest; bool done; };      /* somebody in the storm: how long already; after the throw he is left alone for `rest` */
constexpr int BANDS = 6 /* of an emitter */, BAND = 16 /* its points */;
struct Storm { float on, age, high[2][BANDS], round[2][BANDS], floor, to, look, side[4], lit[2]; int next; V3 lean, was, hill; };      /* Twister: how much of it stands, how old; where its bands are; the ground under it, where that goes to, and when to look for it again, the ground beside it, the sunlight that reaches it (look_about) */
constexpr int SLOTS_ = (int)TM_DRIVERS; static_assert(HAND + 0x10u * TM_DRIVERS <= PLACE && PLACE + 0x40u * TM_DRIVERS <= DRAGGED && DRAGGED + 0x10u * TM_DRIVERS <= HAND + 0xC00u, "the guest's memory for each car is too small");
struct Special {
    uint32_t veh, l; int car, st; uint32_t target; bool over;      /* the car, its launcher; the state and its victim (handle); a copy whose time is up */
    float t, tick, wait, blind, look, again; int taps;             /* seconds in the state, of the next damage, until the next use, without a free line, until the next ray, until the state is sent again */
    bool down, rear, spent, hand; float gap, seek, recharge; uint32_t mark;  /* the button; to the rear; a round was taken; the special is the chosen weapon; since the last surge; the marker's target (handle) and its next search */
    float think, hold; int plan;                                   /* a computer driver: patience, how long he still holds the button, which way of firing */
    struct { int next, taps, keen; float run, idle, look, slow, sees, act, pulse; uint32_t prey; } man;      /* he, too (bot_press): what he wants to do next, how often he will tap, has he seen his chance; how long he still drives at his prey himself, until he may again, until he looks again, stands still, lost sight, until he acts, of the taps; whom he is after (handle) */
    uint32_t bolt[9], light[2], loop; bool humming, full, back; float spark, zap;      /* a Surge: at its best; gathers behind the car */
    Catch got[8]; int ngot; bool paid; V3 devil; float angle, tilt; Storm wind; struct Tornado* storm; struct Skull* skull; uint32_t place[3] /* of the skull, as it goes over the net */, burnt /* rammed in this use, by player */; float jet[SLOTS_] /* points of the jet for each player */, wait_ /* until the next push of the vibration */; uint32_t roar[LOOPS + 2]; bool turned; uint32_t straight[16]; uint32_t round, thrown; float away, off[4];     /* round: the last picture in which the program worked on the car (gone); away: how far the view has gone back, 0..1, off: how far it goes (look_back) */
};
constexpr int SLOTS = SLOTS_; Special s_all[SLOTS];
/* ---- what one kind of special does in its own way ----
 * One row a kind, and never a chain of "is he A, is he B, else he is C": a new kind fell into the last one's arms there. The rows of the six older kinds stand in tm_newcars_kinds.inc, those of cars 929 to 933 each in its own file
 * (tm_newcars_dtooth.inc ..), which is the only one that has to be touched to build it. What may be nullptr says so; all others must be there. */
struct Man; struct Sight;      /* tm_newcars_driver.inc */
struct Kind {
    const char* says;                                                            /* his name in the log */
    bool ready = true;                                                           /* false: not built yet, he fires his lender's special and none of this runs */
    float reach = 45;                                                            /* how far the program takes this weapon to shoot, feet */
    bool (*has)(int st);                                                         /* a state of his, besides IDLE, ARMED and PAUSE: others come from damaged packets */
    void (*enter)(Game&, Special&, int was);                                     /* a state begins, on every PC */
    void (*tick)(Game&, Special&, float d);                                      /* every frame while he is alive, before the physics, on every PC. All that lasts has to end here: done() */
    void (*input)(Game&, Special&, bool down, bool edge, bool alt, bool rear);   /* where he is driven, the special in his hand: edge = pressed in this frame; alt, rear: the alternate one, to the rear */
    uint32_t (*aim)(Game&, const Special&, bool alt, bool rear);                 /* whom it would take now, 0 = nobody: the ring on the target shows him */
    uint32_t (*word)(const Special&, uint32_t type);                             /* the text (address) for a hit of T_ARC or T_WIND, 0 = the one that is there stays */
    bool (*may)(Game&, Special&, int st, uint32_t target) = nullptr;             /* a message says so: is it possible? nullptr: always */
    bool (*placed)(int st) = nullptr;                                            /* the place (skull_place) goes over the net before this state */
    bool (*runs_on)(int was, int st) = nullptr;                                  /* looks and noises of the state before go on; else off() ends them */
    void (*again)(Game&, Special&) = nullptr;                                    /* LINK_A <-> LINK_B: no new state, a surge or a tap */
    bool (*held)(int st) = nullptr;                                              /* this state ends when he takes another weapon */
    void (*off)(Game&, Special&) = nullptr;                                      /* with the looks and noises of a state */
    uint8_t follows = 1;                                                         /* what follows noises of his, ended by quiet() while s.humming: 1 the point of his PLACE matrix, 2 the one of DRAGGED */
    void (*look)(Special&, float d) = nullptr;                                   /* the view of who drives him (look_so) */
    void (*late)(ppu_context*, Game&, Special&, float d) = nullptr;              /* every frame, a wreck too, behind tick and look: turret, joints */
    bool (*shows)(const Special&) = nullptr;                                     /* is the part of his model there that comes and goes? nullptr: while the special is ready or runs */
    float (*gauge)(const Special&) = nullptr;                                    /* 0..1, the bar beside the weapon */
    float (*locked)(const Special&) = nullptr;                                   /* the ring stays on s.target and is so full, 0..1; below 0: it looks for the next one as always */
    uint8_t free_shot = 0;                                                       /* fires with nobody there: 1 the main one, 2 the alternate one */
    bool (*passes)(const Special&) = nullptr;                                    /* nothing hits, rams or touches him now, and he nobody (walls and the ground hold him) */
    void (*drawn)(Game&, Special&) = nullptr;                                    /* he has been drawn: behind the physics of this frame, only for the eye */
    /* all of a kind together, also when nobody drives one any more */
    void (*on)(Game&, float d) = nullptr;                                        /* once a frame, not while the game is paused: what lives longer than the use */
    void (*frame)() = nullptr;                                                   /* the start of every frame, also while it is paused */
    void (*draw)(rsx_five&) = nullptr;                                           /* put your rings, cuts, strands, ghosts, swarms in (more()): several times in a frame, so nothing may be counted on here. s_five_seen: the renderer draws them; else show it with the program's particles */
    void (*gone)(Game&, uint32_t v) = nullptr;                                   /* this car goes away or gets new weapons: forget it, as owner and as victim */
    void (*prepare)() = nullptr;                                                 /* one of them is in the match: the renderer makes its patterns */
    /* computer drivers (tm_newcars_driver.inc) */
    bool (*worth)(Game&, const Special&, const Man&, const Sight&, int next, float& hold);      /* is there use in it now? next: 0 the main one, 1 the alternate one, 2 to the rear */
    bool rear = true;                                                            /* ask for 2 first: somebody behind him is there and gone */
    bool (*busy)(int st) = nullptr;                                              /* a use that is won by driving on: he keeps the wheel */
    float rest = 1.6f, alone = 1, from = 260, longer = 1;                        /* x the time between two uses, x the time he leaves the wheel alone; he takes it from so far, and for so much longer */
    float ease[3] = { 1, 1, 1 }, much[3] = { 50, 50, 50 };                       /* NORMAL, HARD, TWISTED: see tm_newcars_driver.inc */
};
const Kind& kind_of(const Special& s);

struct Pool { V3 at; float left; uint32_t shot, from; } s_pools[24];      /* shot: the bottle while it flies, 1: it burns */
struct Model { uint32_t veh, shot[2]; } s_models[SLOTS];                  /* the car's own stake and bottle */
tm_ppu_fn s_update, s_draw, s_hit, s_told, s_message, s_object, s_touch;
bool s_log, s_drivers = true;

void tell(const char* form, ...) { if (!s_log) return; char b[200]; va_list a; va_start(a, form); vsnprintf(b, sizeof b, form, a); va_end(a); fprintf(stderr, "[newcars] %.2f %s\n", now(), b); }

/* ---- our numbers stay ours ---- */
/* The words our weapons hit by, with what has to stand there; looked at once a frame. A line in the log, always, when something else stood there (tools/problems.py knows it). */
struct Word { uint32_t at, v; }; std::vector<Word> s_words; int s_wrong;
void wrong(const char* form, ...) { if (s_wrong++ >= 40) return; char b[200]; va_list a; va_start(a, form); vsnprintf(b, sizeof b, form, a); va_end(a); fprintf(stderr, "[newcars] WRONG NUMBER: %s\n", b); }
void keep(uint32_t at, uint32_t v) { wr(at, v); for (auto& q : s_words) if (q.at == at) { q.v = v; return; } s_words.push_back({ at, v }); }
void keepf(uint32_t at, float v) { keep(at, bits(v)); }
void prepare();
void check()
{
    bool any = false; for (const auto& s : s_all) any |= s.veh && rd(s.veh + V_SPECIAL) == VT; if (!any) return; prepare();
    for (const auto& q : s_words) if (const uint32_t v = rd(q.at); v != q.v) { wrong("%08X has %08X (%g), ours is %08X (%g); put right", q.at, v, rf(q.at), q.v, [&] { float f; memcpy(&f, &q.v, 4); return f; }()); wr(q.at, q.v); }
    for (const auto& s : s_all) if (s.veh && rd(s.veh + V_SPECIAL) == VT && s.recharge > 0 && rf(s.veh + V_REGAIN) != s.recharge) { wrong("the special of car %08X comes back in %g s, ours is %g; put right", s.veh, rf(s.veh + V_REGAIN), s.recharge); wf(s.veh + V_REGAIN, s.recharge); }
}

/* ---- cars ---- */
Special* find(uint32_t v) { if (v) for (auto& s : s_all) if (s.veh == v) return rd(v + V_SPECIAL) == VT ? &s : nullptr; return nullptr; }
uint32_t slot_of(const Special& s) { return (uint32_t)(&s - s_all); }
uint32_t flags(uint32_t v) { return rd(rd(v + V_CAR) + 0x8E94u); }
bool own(uint32_t v) { return flags(v) & 0x10u; }                    /* driven from this PC, by a person or by the computer */
bool bot(uint32_t v) { return flags(v) & 2u; }
bool person(uint32_t v) { return (flags(v) & 0x13u) == 0x11u; }      /* a player at this PC */
/* What it is, written once when the vehicle is made: 1 a car, 2 Talon. Not where it is driven (as was believed here): the copy of another PC's car has a 1, too. */
bool on_wheels(uint32_t v) { return vm_read8(v + V_KIND) == 1; }
uint32_t player(uint32_t v) { return rd(rd(v + V_CAR) + 0x951Cu); }
uint32_t car_of(uint32_t player) { const uint32_t i = vm_read8(PLAYERS + PLAYER * player + 0x168u); return i < TM_DRIVERS ? rd(BY_PLAYER + 4 * i) : 0; }
bool net() { return (int32_t)rd(CLIENT) > 0; }
uint32_t body(uint32_t v) { return rd(v + 8); }                      /* the drawn object: matrix +0x10 (side, front, up), place +0x40 */
V3 side(uint32_t v) { return rv(body(v) + 0x10); }
V3 front(uint32_t v) { return rv(body(v) + 0x20); }
V3 up(uint32_t v) { return rv(body(v) + 0x30); }
V3 place(uint32_t v) { return rv(body(v) + 0x40); }
bool copter(uint32_t v) { return vm_read8(v + V_KIND) == 2; }        /* Behind +0x59F0 Talon's class is laid out in another way than the cars': nothing of theirs is there */
uint32_t rigid(uint32_t v) { return rd(v + (copter(v) ? 0x59F4u : V_BODY)); }
V3 speed(uint32_t v) { const uint32_t b = rigid(v); return b ? rv(b + 0x1B0u) : V3{}; }
V3 turning(uint32_t v) { const uint32_t b = rigid(v); return b ? rv(b + 0x1C0u) : V3{}; }
bool alive(uint32_t v) { return v && body(v) && vm_read8(body(v) + 0xFu) & 0x80u && rd(v + V_LIFE) >> 30 == 1u && rd(v + 0x8Cu) == 4u; }
bool shocked(uint32_t v) { return rd(v + V_LIFE) >> 28 & 1u; }
uint32_t team(uint32_t v) { return rd(PLAYERS + 0x50u + PLAYER * (player(v) & 0xFFu)); }
bool ghost(uint32_t v); extern int s_ghosts;      /* tm_newcars_kinds.inc: nothing takes hold of who passes through everybody */
bool enemy(uint32_t me, uint32_t v)      /* the program's own test, 0x32CF68 */
{
    if (v == me || !alive(v) || (s_ghosts && ghost(v))) return false;
    const uint32_t t = rd(v + V_TYPE); if (t == 907 || t == 911 || (!net() && rd(v + V_LIFE) >> 29 & 1u)) return false;
    if (bot(me) && bot(v) && rd(0x12209E4u) != 8) return false;      /* computer drivers spare each other, but not in every kind of match */
    const uint8_t m = vm_read8(MODE); return !(m >= 3 && m <= 8 && team(v) == team(me));
}
template <class T> void each_car(T fn) { for (uint32_t i = 0, n = rd(NCARS); i < n && i < 19u; i++) { const uint32_t v = rd(CARS + 4 * i); if (v) fn(v); } }
bool free_line(Game& f, V3 a, V3 b) { const uint32_t p = f.local(0); wv(p, a, 1); wv(p + 16, b, 1); return f.go(0x330338u, { p, p + 16, p + 32, 1, 0, 0 }) == 1; }
bool sees(Game& f, uint32_t a, uint32_t b) { return free_line(f, place(a) + V3{ 0, 0, 5 }, place(b) + V3{ 0, 0, 3 }); }
uint32_t handle(Game& f, uint32_t v) { return v ? f.go(0x13E090u, { v }) : 0; }
uint32_t object(Game& f, uint32_t handle) { const uint32_t o = handle ? f.go(0x13E468u, { handle }) : 0; return o && vm_read16(o + 4) == 2 ? o : 0; }      /* a car */
/* The nearest enemy with a free line: all round (cone < -1), ahead (dir 1) or behind (dir -1). */
uint32_t nearest(Game& f, uint32_t me, float reach, float cone = -2, float dir = 1)
{
    struct { uint32_t v; float l; } c[19]; int n = 0; const V3 p = place(me), d = front(me) * dir;
    each_car([&](uint32_t v) {
        if (!enemy(me, v)) return; const V3 r = place(v) - p; const float l = len(r); if (l > reach || (l > 1 && dot(r, d) < cone * l)) return;
        int i = n++; for (; i > 0 && c[i - 1].l > l; i--) c[i] = c[i - 1]; c[i] = { v, l }; });
    for (int i = 0; i < n; i++) if (sees(f, me, c[i].v)) return c[i].v;
    return 0;
}

/* ---- damage and pushes ---- */
/* The program takes the name in its hit and kill messages from the weapon's record: what the car does at the moment. */
void name(uint32_t from, uint32_t type) { const Special* s = find(from); if (!s) return; if (const uint32_t w = kind_of(*s).word(*s, type)) wr(RECORDS + type * RECORD + 0x1D8, w); }
/* The way of 0x2DC8FC (Warthog's bite): the program's rules (shield, a car that cannot be hurt; 0xE2E98) for one point, from a block of our own, times our number, then the victim's own routine. On every PC. */
void hurt(Game& f, uint32_t from, uint32_t v, uint32_t type, float points, V3 source)
{
    name(from, type); const uint32_t q = f.local(0x100), e = f.local(0x120); for (uint32_t i = 0; i < 0x80; i += 4) wr(q + i, 0);
    wr(q, player(from)); wr(q + 4, handle(f, v)); f.go(0xE2E98u, { POINT, q }); const float k = (float)f.f1();
    if (k != 0 && k != 1 && k != 1000 /* a cheat: everything kills */) wrong("one point of type %02X counts %g", type, k);
    if (!(k > 0)) { tell("player %u does not hurt player %u: type %02X, %.1f lost, his shield stands %.2f s more", player(from), player(v), type, points, rf(v + V_SHIELD)); return; }
    const V3 way = unit(source - place(v)); const float before = rf(v + V_HEALTH);
    wf(e, points * k); wr(e + 8, from); wr(e + 0xC, from + V_SPECIAL); wv(e + 0x10, way * -.01f + V3{ 0, 0, .01f }); wv(e + 0x30, place(v) + way * 7, 1);      /* the arrow on the victim's screen goes by this point */
    vm_write16(e + 0x50, (uint16_t)type); vm_write8(e + 0x52, 0xFF); vm_write8(e + 0x54, 0xFF); vm_write8(e + 0x57, 0xB0); f.virt(v, 0x14, { e });
    tell("player %u hurts player %u: type %02X, %.1f, health %.1f -> %.1f", player(from), player(v), type, points * k, before, rf(v + V_HEALTH));
}
/* The parts of the story's bosses (the clown's head, the crane's cabin and their like) are no cars. Every blow of the program asks which bodies are within its reach (0x643318, as at 0x2DE0F0) and gives each of them its block; our specials
 * looked for cars only and did nothing to a boss (until 1.1.6). Once in `again` seconds for each part; in the three boss levels of the story only. Returns how many were hit. */
bool boss_here() { return !net() && vm_read8(0x16519D5u) == 7 && vm_read8(0x16519D6u) >= 0x11 && vm_read8(0x16519D6u) <= 0x13; }
int hurt_things(Game& f, uint32_t from, V3 c, float reach, uint32_t type, float points, float again = .2f)
{
    struct Had { uint32_t of, what; double until; }; static Had had[32]; static int next; if (!boss_here() || !own(from)) return 0;
    Game g(f.c, 0x900); constexpr uint32_t MOST = 14; const uint32_t hits = g.local(0xC0), e = g.local(0x20); for (uint32_t i = 0; i < MOST; i++) vm_write8(hits + 0x50 * i, 0);
    const int n = (int)g.go(0x643318u, { hi(c), lo(c), 0, hits, MOST, 0xFFFFFFFF00040000ull }, { reach, 0, 1 }); int hit = 0;
    for (int i = 0; i < n && i < (int)MOST; i++) {
        const uint32_t h = hits + 0x50u * (uint32_t)i, id = vm_read8(h) ? vm_read16(h + 0xA) : 0, o = id ? g.go(0x13E468u, { id }) : 0; if (!o || vm_read16(o + 4) == 2) continue;
        if (!rd(o + 8) && (vm_read16(o + 4) != 7 || vm_read16(rd(o + 0x2C) + 4) == 0x46)) continue; const uint32_t at = rd(o + 8) ? rd(o + 8) + 0x40 : g.virt(o, 0x10); if (!at) continue;
        bool was = false; for (auto& q : had) was |= q.of == from && q.what == id && now() < q.until && q.until < now() + 20; if (was) continue; had[next++ & 31] = { from, id, now() + again };
        name(from, type); for (uint32_t j = 0; j < 0x80; j += 4) wr(e + j, 0); const V3 way = unit(c - rv(at));
        wf(e, points); wr(e + 8, from); wr(e + 0xC, from + V_SPECIAL); wv(e + 0x10, way * -.01f + V3{ 0, 0, .01f }); wv(e + 0x30, rv(at), 1); vm_write16(e + 0x50, (uint16_t)type); vm_write8(e + 0x52, 0xFF); vm_write8(e + 0x54, 0xFF); vm_write8(e + 0x57, 0xB0);
        tell("player %u hurts a thing: handle %u, kind %u, table %08X, type %02X, %.1f, %.0f ft away", player(from), id, vm_read16(o + 4), rd(o), type, points, len(c - rv(at))); g.virt(o, 0x14, { e }); hit++; }
    return hit;
}
/* The red limousine of the fight with Iron Maiden. When it dies the program looks for the road within ten feet below it (00062FB8), and there the one gets out who is to be sacrificed; without a road there is nobody, and after a while another
 * limousine comes. Twister's storm killed it up in the air. So nothing of ours lifts it: it is only hurt. */
bool red_limo(uint32_t v) { return !net() && vm_read8(0x16519D5u) == 7 && vm_read8(0x16519D6u) == 0x12 && player(v) == rd(0xFC5330u); }
void speeds(Game& f, uint32_t v, V3 vel, V3 spin) { if (red_limo(v)) return; if (!std::isfinite(dot(vel, vel) + dot(spin, spin))) { static unsigned n; if (++n <= 20) fprintf(stderr, "[newcars] player %u is not pushed: the push is no number\n", player(v)); return; } const uint32_t p = f.local(0x100); wv(p, vel); f.virt(v, 0x1E8, { p }); wv(p, spin); f.virt(v, 0x1EC, { p }); }
void move(Game& f, uint32_t v, V3 vel, V3 spin) { if (on_wheels(v)) speeds(f, v, vel, spin); }      /* Talon is not pushed, a copy is, on every PC */
void twitch(Game& f, uint32_t v) { move(f, v, speed(v) + V3{ 0, 0, 1.5f }, turning(v) + side(v) * (chance() - .5f) + front(v) * (chance() - .5f)); }      /* the car jerks under a surge, but its driver keeps the wheel */
void burn(Game& f, uint32_t v, uint32_t from, uint32_t kind = 0)      /* as a hit of the gas can does (0x1C2E50): only where the victim is driven, the others are told. kind: the program's four fires: 0 takes .13 points a second (the gas can's is for the eye), 1 takes 3.4 */
{
    if (!own(v) || rd(v + 0x3FA0u)) return; wf(v + 0x3E00u, (float)(now() + BURN_TIME)); f.go(0x1C2BE0u, { v, from, player(from) & 0xFFu, kind });
    if (net()) f.go(0x26B684u, { NET, 2, player(v), player(from), kind });
}

/* ---- the state on its way to the others ---- */
void send(Game& f, Special& s)
{
    const Kind& k = kind_of(s); const bool placed = k.placed && k.placed(s.st);      /* the place comes before the state, and again with every one of them: who has lost the shot still knows where it hangs */
    s.again = placed && s.t < .25f ? .1f : .5f; if (!own(s.veh) || !net() || f.go(0x2A4CECu, { ROOM }) != 9u) return;
    for (int i = placed ? 0 : 3; i < 4; i++) {
        if (!f.go(0x25D2CCu, { NET, 4, 0x5B })) { s.again = .1f; return; }      /* this packet is full */
        const uint32_t p = rd(NET + 0x63544u), what = i < 3 ? s.place[i] : s.target, st = i < 3 ? PLACE_X + (uint32_t)i : (uint32_t)s.st; wr(p, (rd(p) & 0xFF000000u) | (player(s.veh) & 31u) << 19 | (what & 0xFFFu) << 6 | (st & 31u) << 1); wr(NET + 0x63544u, p + 4); }
}

/* ---- sounds ---- */
bool twin(uint32_t rec)      /* "name", and behind it "name_r" */
{
    if (!rd(rec + 0x18) || rd(rec + 0x14) != 0xCFB104u) return false; const char *a = (const char*)vm_base + rd(rec + 4), *b = (const char*)vm_base + rd(rec + 0x18); const size_t n = strlen(a);
    return !strncmp(a, b, n) && !strcmp(b + n, "_r");
}
uint32_t noise(Game& f, uint32_t who, uint32_t rec, uint32_t at, bool stays) { return f.go(0x6298ECu, { SOUNDS, person(who) || !twin(rec) ? rec : rec + 0x14, at, 1, stays, 0 }); }      /* at: address of a point; the sound stays there or goes with it */
void sound(Game& f, const Special& s, uint32_t rec, bool stays = false) { noise(f, s.veh, rec, body(s.veh) + 0x40, stays); }
void quiet(Game& f, Special& s) { if (s.humming && body(s.veh)) f.go(0x629DFCu, { SOUNDS, body(s.veh) + 0x40, 0 }); if (s.humming && kind_of(s).follows & 1) f.go(0x629DFCu, { SOUNDS, PLACE + 0x40u * slot_of(s) + 0x30, 0 }); if (s.humming && kind_of(s).follows & 2) f.go(0x629DFCu, { SOUNDS, DRAGGED + 16 * slot_of(s), 0 }); s.humming = false; s.loop = 0; for (auto& r : s.roar) r = 0; }
void hum(Game& f, Special& s, uint32_t rec, uint32_t more = 0) { quiet(f, s); s.loop = noise(f, s.veh, rec, body(s.veh) + 0x40, false); if (more) sound(f, s, more); s.humming = true; }      /* loops, until quiet() */

void louder(Game& f, uint32_t fx, float loud, float bend) { f.go(0x628B7Cu, { fx }, { loud }); f.go(0x628AE0u, { fx }, { bend }); }      /* 0..1; -1..1 of what the sound allows (1 to 4 semitones) */
void noise_at(Game& f, uint32_t who, uint32_t rec, V3 at, float loud, float bend = 0) { const uint32_t p = f.local(0x100); wv(p, at, 1); if (const uint32_t fx = noise(f, who, rec, p, true)) louder(f, fx, loud, bend); }      /* a single one that stays there */

/* ---- looks ---- */
/* A burst. The program has 128 places for these, and one without an end would keep its place for ever. */
void puff(Game& f, uint32_t id, V3 at, float scale)
{
    const uint32_t e = f.go(0x690C70u, { hi(at), lo(at), id, 0, 0, 0, 0 }, { scale });
    if (e && !(rd(e + 0x15DCu) >> 31)) { wf(e + 0x15E4u, 2); wr(e + 0x15DCu, rd(e + 0x15DCu) | 0x80000000u); }
}
/* Particles that come from a point of a matrix until they are ended; i = one of four places of the car. */
void ended(Game& f, const Special& s, uint32_t i) { const uint32_t d = HAND + 16 * slot_of(s) + 4 * i; if (rd(d)) f.go(0x694390u, { d, 0 }); wr(d, 0); }
void lasting(Game& f, const Special& s, uint32_t i, uint32_t id, uint32_t matrix, V3 at, float scale)
{
    ended(f, s, i); const uint32_t d = HAND + 16 * slot_of(s) + 4 * i, p = f.local(0x100); wv(p, at);
    const uint32_t e = f.go(0x691BE8u, { matrix + 0x30, matrix, id, 0, p, 0, 0 }, { scale }); if (!e) return;
    wr(e + 0x15DCu, rd(e + 0x15DCu) & 0x7FFFFFFFu); wr(d, e); f.go(0x6918D0u, { d });      /* the program sets our word to 0 when it ends them by itself */
}
/* A bolt from a point of one car to a point of another, or of the same; its ends stay with the cars. */
uint32_t arc(Game& f, uint32_t from, V3 a, uint32_t to, V3 b, float life, uint32_t preset = BOLT)
{
    const uint32_t h = f.local(0x100); if (!f.go(0x589BFCu, { h, preset })) return 0; const uint32_t z = rd(h);
    f.go(0x589DA0u, { z, body(from) + 0x10, hi(a), lo(a) }); f.go(0x589E34u, { z, body(to) + 0x10, hi(b), lo(b) }); if (life > 0) f.go(0x589D30u, { z }, { life });
    return z;
}
void lamp(Game& f, Special& s, V3 at, V3 rgb, float reach, int which = 0)
{
    uint32_t& l = s.light[which]; if (!l) { if (!(l = f.go(0x68A120u))) return; wf(l + 0x1C, reach); f.go(0x689DA0u, { l }); }
    wv(l, at, 1); wv(l + 0x10, rgb, reach);
}
void dark(Game& f, Special& s, int which) { if (uint32_t& l = s.light[which]; l) { f.go(0x68A1B8u, { l }); l = 0; } }
bool burns(Game& f, uint32_t bolt) { return bolt && f.go(0x589F4Cu, { bolt }); }
void cut(Game& f, uint32_t& bolt) { if (burns(f, bolt)) { const uint32_t h = f.local(0x100); wr(h, bolt); f.go(0x58A12Cu, { h }); } bolt = 0; }
void off(Game& f, Special& s)      /* all looks and noises of the running state */
{
    for (auto& b : s.bolt) cut(f, b);
    if (const auto end = kind_of(s).off) end(f, s);
    for (uint32_t i = 0; i < 4; i++) ended(f, s, i);
    dark(f, s, 0); dark(f, s, 1);
    quiet(f, s);
}
/* A word on the player's own screen; big: in the middle, as for the program's great hits. */
void say(Game& f, uint32_t v, int text, bool big = false)
{
    if (!person(v)) return; const uint32_t p = f.local(0x100); f.go(0xD28C0u, { p, rd(v + V_CAR) }); const double a = big ? .25 : -1, b = big ? 1 : -1;
    f.go(0x13D6ACu, { rd(HUD), word(text), 0xCFB000u, 0, vm_read8(p), big ? 10ull : 0ull, ~0ull, ~0ull }, { a, b, -1 }, { 0, 0, 0, 0 });
}
void rumble(Game& f, uint32_t v) { if (!copter(v)) f.go(0x84390u, { v + 0xA9D8u, 0xB0 }); }      /* the big motor of the player at this car, a hard short push */
void shake(Game& f, uint32_t v, float how)      /* the view of the player at this car, as the program's own great hits do it: dies down in 2 s; 1 is a lot, and the most there is: from about 1.1 on the title's shake grows by itself (tm_look.cpp, calm) */
{ static const char* const as_it_was = tm_test_env("TM_SPECIAL_SHAKE"); if (!as_it_was || *as_it_was != '1') return;      /* the owner, 2027-01-01: no special weapon shakes anybody's view. The motors of the pad stay (rumble) */
  if (!person(v)) return; how = std::fmin(how, 1.f); const uint32_t p = f.local(0x100); f.go(0xD28C0u, { p, rd(v + V_CAR) }); const uint32_t i = vm_read8(p); if (i < 4) f.go(0x7F13Cu, { CAMERAS + 0x24A0u * i }, { how }); }

/* ---- one line for many small hits ---- */
/* The program writes "name N" on the shooter's screen for every single hit: a Static Field would write thirty. Ours are added up in one line for as long as that line is shown. */
struct Lines { uint32_t id[4], old[4]; }; struct Sum { uint32_t line, name; float points; } s_sum[4];
constexpr uint32_t LINES = 0x60, VIEW = 0x358, LINE = 0x1AC, LINE_ID = 0x1A8, LINE_COUNT = 0xDC0;      /* two lines for each of the four views, the newest first */
bool ours(uint32_t type) { return type == T_STAKE || type == T_BOTTLE || type == T_ARC || type == T_WIND; }
Lines lines() { Lines n{}; const uint32_t h = rd(HUD); for (uint32_t i = 0; h && i < 4; i++) { n.id[i] = rd(h + LINES + VIEW * i + LINE_ID); n.old[i] = rd(h + LINES + VIEW * i + LINE + LINE_ID); } return n; }
void add_up(Game& f, const Lines& before, uint32_t type, float points)
{
    const uint32_t h = rd(HUD), name = rd(RECORDS + type * RECORD + 0x1D8);
    for (uint32_t i = 0; h && i < 4; i++) {
        const uint32_t e = h + LINES + VIEW * i, id = rd(e + LINE_ID); Sum& s = s_sum[i]; if (!id || id == before.id[i]) continue;      /* no new line in this view */
        const bool shown = s.line && s.name == name && (s.line == before.id[i] || s.line == before.old[i]); s = { s.line, name, (shown ? s.points : 0) + points };
        if (shown && rd(e + LINE + LINE_ID) == s.line) { f.go(0x1392D8u, { e, e + LINE }); wr(e + LINE + LINE_ID, 0); wr(h + LINE_COUNT + 4 * i, 1); } else s.line = id;      /* the old line back in the place of the new one */
        const uint32_t buf = f.local(0x180); f.go(0x97EC80u, { buf, 0x58, tm_text(f, "trans", 0x2CFC), name, (uint64_t)(int64_t)(s.points + .5f) }); f.go(0x139DA0u, { s.line, i, buf });
    }
}

/* ---- states ---- */
bool link(int st) { return st == LINK_A || st == LINK_B; }      /* the same numbers: SPIN_A, SPIN_B */
bool in_hand(const Special& s) { const Kind& k = kind_of(s); return s.st == ARMED || (k.held && k.held(s.st)); }      /* ends when another weapon is taken; all other states run on */
void take_round(Game& f, Special& s) { s.spent = true; f.go(0x32ACE8u, { s.l, 1 }); }
int rounds(Game& f, const Special& s) { return (int)f.go(0x329F34u, { s.l }); }

void let_go(Game& f, Special& s, int how);
/* What is seen and heard of a new state, on every PC. told: it came with a message. */
int s_begun; bool waits(int st) { return st == IDLE || st == ARMED || st == PAUSE; }
struct Lately { double at; int who, car, st; } s_lately[16]; unsigned s_lately_n;      /* the last states of all specials, for the words of a game that stands still */
void enter(Game& f, Special& s, int st, uint32_t target = 0, bool told = false)
{
    const Kind& k = kind_of(s); const int was = s.st; const bool again = k.again && link(was) && link(st);      /* a surge, a tap */
    if (s.car == TWISTER && was == CYCLONE && !s.over) let_go(f, s, st);
    s.st = st; wr(s.l + 0x140, (uint32_t)st); if (!again) s.target = target; s_lately[s_lately_n++ & 15u] = { now(), (int)player(s.veh), s.car, st };
    if (!told) send(f, s);
    if (!told && waits(was) && !waits(st) && person(s.veh)) s_begun = vm_read8(s.l + 0x134u) & 0x40 ? 2 : 1;      /* the training wants to know */
    if (!again) tell("player %u, %s: state %02X -> %02X, target %u%s", player(s.veh), k.says, was, st, target, told ? " (message)" : "");
    if (again) { if (!s.over) k.again(f, s); return; }
    if (!k.runs_on || !k.runs_on(was, st)) off(f, s);      /* (the same skull goes on; so does the bucket) */
    s.t = s.tick = s.blind = s.look = s.spark = 0; s.zap = -1; s.taps = 0; s.over = false;
    k.enter(f, s, was);
}
/* The end of a use. A copy only goes quiet: what comes next is its owner's word. The program changes to another weapon when the last charge is gone. */
void done(Game& f, Special& s, int next = PAUSE)
{
    if (!own(s.veh)) { off(f, s); s.over = true; return; }
    enter(f, s, next); s.wait = REFIT; if (!s.spent) return; s.spent = false;
    if (rounds(f, s) < 1 && rd(s.veh + 0x188u + 4 * rd(s.veh + 0x170u)) == s.l && rd(rd(s.l + 0xE4u) + 0xB4u) == 1) f.go(0x32A370u, { s.veh + V_LIST, 1 });
}
void nobody(Game& f, Special& s) { say(f, s.veh, NO_TARGET); if (person(s.veh)) sound(f, s, NOBODY); s.wait = .5f; }      /* the charge is kept */

/* ---- Crazy 8 ---- */
/* Where the lightning is at home on the car: front left, front right, rear right, rear left. The bulbs on his four arms (a tool of ours); on a body without them the ends of the bumpers. */
constexpr V3 BULB[4] = { { -5.16f, 8.06f, .32f }, { 5.16f, 8.06f, .32f }, { 4.42f, -8.74f, .28f }, { -4.42f, -8.74f, .28f } }, CORNER[4] = { { -3, 6.5f, .5f }, { 3, 6.5f, .5f }, { 3, -7, .5f }, { -3, -7, .5f } };
const V3* poles(uint32_t v) { const uint32_t n = rd(v + 0xAE10u); return n && vm_read8(n + 1) > 1 ? BULB : CORNER; }
V3 knot(bool back) { return { 0, back ? -10.f : 9.5f, .8f }; }                               /* where a Surge gathers: before the front bumper or behind the rear one */
V3 out_there(uint32_t v, V3 p) { return place(v) + side(v) * p.x + front(v) * p.y + up(v) * p.z; }
float longer(uint32_t v, V3 way);      /* so much further than any car of the title a very long one stands out in that direction: tm_newcars_slam.inc */
V3 about(V3 p, float r) { return p + V3{ chance() - .5f, chance() - .5f, chance() - .5f } * (2 * r); }
V3 somewhere() { return { 2.5f - 5 * chance(), 5 - 10 * chance(), 1 + chance() }; }          /* on the victim */
void two_nearest(uint32_t me, uint32_t v, V3 (&q)[2])      /* the two bulbs on the victim's side */
{
    const V3 *p = poles(me), r = place(v) - place(me), l{ dot(r, side(me)), dot(r, front(me)), dot(r, up(me)) }; const auto far = [&](int i) { return len(p[i & 3] - l); };
    int a = 0; for (int i = 1; i < 4; i++) if (far(i) < far(a)) a = i; q[0] = p[a]; q[1] = p[(far(a + 1) < far(a + 3) ? a + 1 : a + 3) & 3];
}
void ball(Game& f, Special& s, bool back, float size) { s.back = back; lasting(f, s, 1, BALL, body(s.veh) + 0x10, knot(back), size); for (int i = 5; i < 9; i++) cut(f, s.bolt[i]); }
void c8_enter(Game& f, Special& s)
{
    if (s.st < LINK_A) return; s.full = false; if (s.st == CHARGE) { ball(f, s, s.target, .5f); hum(f, s, LOOP_BUZZ); return; }
    hum(f, s, LOOP_BUZZ, LOOP_CRACKLE); const uint32_t v = object(f, s.target); const bool big = s.st >= BURST, max = s.st == BURST_MAX;
    if (v) { lasting(f, s, 0, big ? FOUNTAIN : CRACKLE, body(v) + 0x10, { 0, 0, 2 }, max ? 1.4f : 1); if (big) lasting(f, s, 2, EMBER, body(v) + 0x10, { 0, 0, 1.5f }, max ? 1.3f : 1); }
    if (!big) return; ball(f, s, v && dot(place(v) - place(s.veh), front(s.veh)) < 0, max ? 1.5f : 1);
    sound(f, s, DISCHARGE); if (s.st != BURST_WEAK) sound(f, s, SHOCK); puff(f, 0x12, out_there(s.veh, knot(s.back)), max ? 1.2f : .8f);
}
void surge(Game& f, Special& s)
{
    s.taps++; const uint32_t v = object(f, s.target); if (!v) return; V3 q[2]; two_nearest(s.veh, v, q);
    hurt(f, s.veh, v, T_ARC, SURGE_DMG, place(s.veh)); twitch(f, v); puff(f, SPARKS, place(v) + V3{ 0, 0, 2 }, 1); arc(f, s.veh, q[0], v, somewhere(), .15f, BOLT_THICK);
    if (s.t > s.zap + .14f) { s.zap = s.t; sound(f, s, ZAP); }
}
void c8_tick(Game& f, Special& s, float d)
{
    const auto every = [&](float pause) { s.spark -= d; if (s.spark > 0) return false; s.spark = pause; return true; }; const V3* p = poles(s.veh);
    if (s.st == ARMED && every(.3f + .7f * chance())) { const V3 q = p[(int)(chance() * 4) & 3]; arc(f, s.veh, q, s.veh, { q.x * .87f, q.y * .95f, q.z - .95f }, .1f); }      /* a small spark down one of the arms now and then warns the others */
    if (s.st < LINK_A || s.over) return;
    if (s.st == CHARGE) {
        const float k = lim(s.t / MAX_FROM, 0, 1); const bool best = s.t >= MAX_FROM && s.t <= MAX_TO, back = s.target;      /* its target only says where to: 1 = to the rear */
        if (best != s.full) { s.full = best; ball(f, s, back, best ? 1.3f : .5f); }
        if (every(.09f - .055f * k)) arc(f, s.veh, p[(back ? 2 : 0) + (chance() < .5f)], s.veh, about(knot(back), .5f), .12f, best ? BOLT_THICK : BOLT);      /* from the two bulbs on that side into the ball */
        lamp(f, s, out_there(s.veh, knot(back)) + V3{ 0, 0, 1 }, V3{ .9f, .5f, 1 } * (2 * k), 40 * k + 5); return; }
    const uint32_t v = object(f, s.target); bool lost = !v || !alive(v) || shocked(s.veh);
    if (!lost && own(s.veh)) {
        if ((s.look -= d) <= 0) { s.look = .1f; s.blind = sees(f, s.veh, v) ? 0 : s.blind + .1f; }
        lost = s.blind > LINK_BLIND || len(place(v) - place(s.veh)) > LINK_BREAK; }
    if (lost) { if (own(s.veh)) { say(f, s.veh, LOST); sound(f, s, FIZZLE, true); } done(f, s); return; }
    const bool field = link(s.st), max = s.st == BURST_MAX; const float end = field ? LINK_TIME : BURST_TIME;
    for (; s.tick < end && s.tick <= s.t; s.tick += LINK_TICK) hurt(f, s.veh, v, T_ARC, field ? LINK_DMG : BURST_DMG[s.st - BURST] * LINK_TICK / BURST_TIME, place(s.veh));
    if (s.t >= end) { done(f, s); return; }
    /* The bolts: the field's two from the bulbs nearest to the victim, a Surge's all out of the ball. They stay, only their near end moves along. */
    const int n = field ? 2 : max ? 5 : s.st == BURST ? 4 : 3; V3 q[2]; two_nearest(s.veh, v, q); const float y = dot(place(v) - place(s.veh), front(s.veh));
    if (!field && (s.back ? y > 4 : y < -4)) ball(f, s, !s.back, max ? 1.5f : 1);
    for (int i = 0; i < n; i++) {
        uint32_t& z = s.bolt[i]; const V3 a = field ? q[i] : knot(s.back) + V3{ .45f * (float)(i - n / 2), 0, .3f * (float)(i % 2) };
        if (burns(f, z)) f.go(0x589DA0u, { z, body(s.veh) + 0x10, hi(a), lo(a) }); else z = arc(f, s.veh, a, v, somewhere(), 0, field ? BOLT : BOLT_THICK); }
    for (int i = 0; i < (field ? 4 : 2); i++) if (!burns(f, s.bolt[5 + i])) s.bolt[5 + i] = field ? arc(f, s.veh, p[i], s.veh, p[(i + 1) & 3], 0) : arc(f, s.veh, p[(s.back ? 2 : 0) + i], s.veh, knot(s.back), 0, BOLT_THICK);      /* the field: from bulb to bulb round the car */
    if (field && every(.1f)) { const int a = (int)(chance() * 4) & 3; arc(f, s.veh, p[a], s.veh, p[(a + 1) & 3], .12f); }
    if (field) lamp(f, s, (place(s.veh) + place(v)) * .5f + V3{ 0, 0, 6 }, { .9f, .8f, 1.6f }, 45 + .5f * len(place(v) - place(s.veh)));
    else { const float k = .7f + .3f * chance(); lamp(f, s, out_there(s.veh, knot(s.back)) + V3{ 0, 0, 2 }, V3{ 2, 1.3f, 2.2f } * k, 45); lamp(f, s, place(v) + V3{ 0, 0, 6 }, V3{ 2.4f, .4f, .5f } * k, 35, 1); }
}
void c8_input(Game& f, Special& s, bool down, bool edge, bool alt, bool rear)
{
    if (link(s.st)) { s.gap += dt(); if ((edge && s.gap >= SURGE_FAST) || (down && s.gap >= SURGE_SLOW)) { s.gap = 0; enter(f, s, s.st == LINK_A ? LINK_B : LINK_A); } return; }
    if (s.st == CHARGE) {
        if (down && s.t < TOO_LONG) return; const uint32_t v = nearest(f, s.veh, SURGE_REACH, SURGE_CONE, s.rear ? -1.f : 1.f);
        const int st = s.t >= TOO_LONG || s.t < TOO_SHORT ? BURST_WEAK : s.t >= MAX_FROM && s.t <= MAX_TO ? BURST_MAX : BURST;
        const bool boss = hurt_things(f, s.veh, place(s.veh) + front(s.veh) * (s.rear ? -75.f : 75.f), 75, T_ARC, BURST_DMG[st - BURST], 1) > 0; if (!v && !boss) { enter(f, s, IDLE); nobody(f, s); return; }
        if (!v) { take_round(f, s); rumble(f, s.veh); sound(f, s, DISCHARGE, true); sound(f, s, SHOCK, true); puff(f, 0x12, out_there(s.veh, knot(s.rear)), 1.2f); done(f, s); return; }
        take_round(f, s); if (st == BURST_MAX) say(f, s.veh, MAX, true); rumble(f, s.veh); enter(f, s, st, handle(f, v)); return; }
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1) return;
    if (alt) { enter(f, s, CHARGE, rear); return; }
    const uint32_t v = nearest(f, s.veh, LINK_REACH); const bool boss = hurt_things(f, s.veh, place(s.veh), LINK_REACH, T_ARC, LINK_DMG * (LINK_TIME / LINK_TICK), 1) > 0; if (!v && !boss) { nobody(f, s); return; }
    if (!v) { take_round(f, s); rumble(f, s.veh); sound(f, s, ZAP, true); puff(f, SPARKS, place(s.veh) + V3{ 0, 0, 4 }, 1); done(f, s); return; }
    take_round(f, s); s.gap = 0; rumble(f, s.veh); enter(f, s, LINK_A, handle(f, v));
}

/* ---- Yellow Jacket ---- */
/* The look of a shot: from the file of the car that fired it, else (or when that car goes away) the program's own: a fire missile, smaller, and the grenade of the suv.
 * The object's size (+0x5C) starts at record +0x190 and goes to +0x194.
 * And its numbers: a shot carries the address of its record (+0x3BC), the program takes the points of its hit from there. Ours gets our own, before it moves for the first time. */
void dress(Game& f, uint32_t w, uint32_t v)
{
    const uint8_t t = vm_read8(w + 0xCB2); const uint32_t o = rd(w + 0x3D4), r = own_record(t); uint32_t k = rd(0x14E1170u + 4u * t); float size = t == T_STAKE ? STAKE_SIZE : 1;
    for (const auto& m : s_models) if (m.veh == v && v && m.shot[t == T_BOTTLE]) k = m.shot[t == T_BOTTLE], size = 1;
    if (k && rd(o) != k) { f.go(0x9A2020u, { o, k }); wf(o + 0x5C, size); }
    if (rd(w + 0x3BC) != r) { wr(w + 0x3BC, r); wf(o + 0x5C, size); const float is = rf(RECORDS + t * RECORD + 0x138), ours = rf(r + 0x138); wf(w + 0x9E8, is > 0 ? rf(w + 0x9E8) * ours / is : ours); }      /* +0x9E8: how hard it steers */
    wf(r + 0x190, size); wf(r + 0x194, size);
}
bool our_shot(uint32_t w, uint32_t v) { const uint8_t t = vm_read8(w + 0xCB2); return (t == T_STAKE || t == T_BOTTLE) && rd(w + 0x3CC) == v && rd(w + 0x3D4); }
/* One shot, seen by everybody (0x1EDDE0 = add + message 0x16): from `at` towards `dir`, with the car's speed + `push` along it and `lift` upwards. */
void shoot(Game& f, const Special& s, uint32_t type, V3 at, V3 dir, float push, float lift, uint32_t target)
{
    const uint32_t A = f.local(0x100), S = f.local(0x110), P = f.local(0x120), M = f.local(0x130); wv(P, at, 1);
    wv(A, { std::asin(lim(unit(dir).z, -1, 1)), 0, std::atan2(dir.x, dir.y) }); f.go(0x5C8730u, { M, 0, vm_read64(A), vm_read64(A + 8) });      /* the shot's axes */
    const V3 v = speed(s.veh); wv(S, { dot(rv(M), v), dot(rv(M + 16), v) + push, lift > 0 ? lift : dot(rv(M + 32), v) });
    const int n = (int)f.go(0x1EDDE0u, { WEAPONS, type, s.veh, player(s.veh), target, 0, 0, P }, { 0 }, { A, S, 0, 0, 0, 0, 2, 0 }); if (n >= 0 && n < N_SHOTS) dress(f, SHOTS + (uint32_t)n * SHOT, s.veh);
}
V3 lead(const Special& s, uint32_t t)      /* the moment when |r + u t| = STAKE_SPEED t */
{
    const V3 r = place(t) - place(s.veh), u = speed(t) - speed(s.veh); const float a = STAKE_SPEED * STAKE_SPEED - dot(u, u), b = dot(r, u), l = len(r);
    return u * lim(a > 1 ? (b + std::sqrt(b * b + a * l * l)) / a - 7 / STAKE_SPEED : l / STAKE_SPEED, 0, STAKE_LIFE);
}      /* a computer driver's: the way his target goes until the stakes are there (they carry the car's own speed) */
void blast(Game& f, const Special& s)      /* the stakes in a ram */
{ const V3 p = place(s.veh) + front(s.veh) * 7, b = side(s.veh); puff(f, 0x12, p, 1); for (int i = -1; i < 2; i++) puff(f, 0x14, p + b * (3.f * (float)i), i ? .8f : 1.5f); sound(f, s, BANG, true); sound(f, s, CRUNCH, true); }
void yj_enter(Game& f, Special& s, int was)
{
    if (s.st == READY) sound(f, s, CLANK);
    if (s.st == FIRED && was == READY) { puff(f, 0x12, place(s.veh) + V3{ 0, 0, 2 }, 1.25f); sound(f, s, SALVO, true); }
    if (s.st == RAMMED) { s.paid = false; blast(f, s); }
}
void star(Game& f, Special& s)
{
    const V3 p = place(s.veh), a = front(s.veh), b = side(s.veh); const uint32_t t = nearest(f, s.veh, STAR_REACH, STAR_CONE);
    for (int k = 0; k < 8; k++) {
        const float w = .785398f * (float)k; V3 d = a * std::cos(w) + b * std::sin(w); const V3 at = p + d * 7 + up(s.veh) * 1.5f; const bool homes = t && (k == 0 || k == 1 || k == 7);
        if (homes) { const V3 r = place(t) + V3{ 0, 0, 2 } + (s_drivers && bot(s.veh) ? lead(s, t) : V3{}) - at; const float star = lim((len(r) - 80) / 150, 0, 1); d = unit(d * star + unit(r) * (1.01f - star)); }      /* they turn slowly: the nearer the target, the straighter they start towards it */
        shoot(f, s, T_STAKE, at, d, STAKE_SPEED, 0, homes ? t : 0); }
    take_round(f, s); rumble(f, s.veh); enter(f, s, FIRED);
}
void yj_input(Game& f, Special& s, bool down, bool edge, bool alt, bool)
{
    const bool ready = s.wait <= 0 && rounds(f, s) > 0;
    if (s.st == HOLD) {
        if (down && s.t < HOLD_MAX) return; const float k = lim(s.t / HOLD_MAX, 0, 1); V3 d = front(s.veh); d.z = 0; const V3 p = place(s.veh) + up(s.veh) * 5;
        if (s.rear) for (int i = 0; i < 3; i++) shoot(f, s, T_BOTTLE, p, d * -1, 15 + 28.f * (float)i, 14, 0); else shoot(f, s, T_BOTTLE, p, d, THROW_NEAR + (THROW_FAR - THROW_NEAR) * k, 40 + 15 * k, 0);
        take_round(f, s); enter(f, s, FIRED); return; }
    if (s.st == READY && (alt || !ready)) enter(f, s, IDLE);
    if (s.st == READY && edge) { star(f, s); return; }
    if (s.st >= READY || !ready) return;
    if (alt) { if (edge) enter(f, s, HOLD); } else if (s.hand || edge || (s_drivers && bot(s.veh) && s.man.next == 3 && s.think <= 0)) { enter(f, s, READY); if (edge && s_drivers && bot(s.veh)) star(f, s); }      /* a computer driver mostly has another weapon in the hand: his press fires, it does not only put them out */
}
void yj_tick(Game& f, Special& s, float) { if (s.st > READY && s.st != HOLD && s.t >= REFIT && !s.over) { done(f, s, IDLE); s.wait = 0; } }      /* the next set of stakes, if there is a charge */
/* Our shots in the air, on every PC, before the program moves them: the stakes' short life, the bottle's fall and tumble, the fire it leaves. */
void shots(Game& f, uint32_t v, float d)
{
    for (uint32_t w = SHOTS; w < SHOTS + N_SHOTS * SHOT; w += SHOT) {
        if (!our_shot(w, v)) continue; dress(f, w, v); if (vm_read8(w + 0xCB2) == T_STAKE) { wf(w + 0x8D0, STAKE_LIFE); continue; }
        wf(w + 0x8D4, 1e6f); wf(w + 0x118, rf(w + 0x118) - BOTTLE_FALL * d); wf(w + 0x170, -9 * d);      /* it tumbles over its nose */
        Pool* p = nullptr; for (auto& q : s_pools) if (q.shot == w) p = &q; if (!p) for (auto& q : s_pools) if (!q.shot) { p = &q; break; }
        if (p) *p = { rv(rd(w + 0x3D4) + 0x40), 0, w, v }; }
}
void pools(Game& f, uint32_t yj, float d)      /* where a bottle was last seen, fire lies for a while (the program's own pool hurts nobody) */
{
    for (auto& q : s_pools) {
        if (!q.shot || q.from != yj) continue;
        if (q.shot != 1) { if (vm_read8(q.shot + 0xCB2) == T_BOTTLE && our_shot(q.shot, yj)) continue; q.shot = 1; q.left = POOL_TIME; }
        if ((q.left -= d) <= 0) { q.shot = 0; continue; }
        each_car([&](uint32_t v) { if (enemy(yj, v) && on_wheels(v) && len(place(v) - q.at) < POOL_SIZE + longer(v, unit(flat(place(v) - q.at)))) burn(f, v, yj); }); }
}
/* What a ram with the stakes out adds. The program keeps a ram that came by message until the end of the frame (0x27B584 -> 0x2682E0), so the message "used by a ram" may be worked
 * off first: then the ram that belongs to it still counts, once. */
bool stakes_out(uint32_t at) { const Special* s = find(at); return s && s->car == YELLOW && (s->st == READY || (s->st == RAMMED && !own(at) && !s->paid && s->t < .5f)); }
void stakes_used(Game& f, uint32_t at)
{
    Special& s = *find(at); if (own(at)) { take_round(f, s); rumble(f, at); enter(f, s, RAMMED); }
    else if (s.st != RAMMED) enter(f, s, RAMMED, 0, true);
    s.paid = true;
}

/* ---- Twister ---- */
/* Her tornado: a body of dust that the renderer draws (rsx_storm.h). From here it gets its place, its age, its lightning and the way it went; it is there for some seconds longer than the attack:
 * its dust drifts apart and what flew in it comes down. All of it comes from the state of the car, so every PC shows the same. */
struct Shape { float high, foot, top, far /* the same storm of particles: how wide at the ground and on top; how far outside the pale bands run */, narrow, wide, skirt /* of the body: at the foot, on top, the dust on the ground */, wind, turn; };      /* feet */
constexpr Shape SPINNING = { 64, 3.8f, 21, 8.5f, 7.2f, 20, 30, 3, 1.25f }, AHEAD = { 54, 2.5f, 16.5f, 6.4f, 5.8f, 15.5f, 23, 3.4f, 1.35f }, SMALL = { 28, 1.3f, 7.5f, 1.7f, 3.1f, 8.4f, 12, 1.9f, 1.7f };
const Shape& shape(int st) { return st == CYCLONE ? AHEAD : st == DEVIL ? SMALL : SPINNING; }
float fract(float v) { return v - std::floor(v); }
struct Tornado { uint32_t of; int st, fell /* pieces that have landed */; float age, ended, jolt, seed, heard[2] /* the last flash of either way that made a noise */, clash /* until the next two pieces meet */; V3 at, lean, on, hill /* how steeply the ground rises in x and in y */; float lit[2]; int nway; struct { V3 at; float t; } way[16]; };      /* whose; ended: seconds since then, < 0 while it stands; on: how fast it goes; way: the newest first */
Tornado s_tornado[RSX_STORMS]; bool s_body;      /* the renderer draws them */
constexpr float FALLS = 3.2f /* so long something of it is left */, TRACE = 3.4f /* so long the road is dark */;
/* Lightning: on two ways in turn, each at its own place; how bright it is after t seconds: three strokes in quick succession, over after a third of a second. Every second one stays in the funnel and only lights it from within (number < 0). */
struct Flash { V3 at; float bright, number; };
Flash flash(const Tornado& w, int i)      /* at: from its foot */
{
    if (w.st == DEVIL) return {}; const Shape& g = shape(w.st); const float every = 1.8f, x = (w.age + .9f * (float)i) / every + 1, n = std::floor(x), t = (x - n) * every, h = fract(n * .6180f + w.seed + .29f * (float)i), k = fract(n * .7549f + w.seed * 3 + .53f * (float)i);
    if (w.age < .35f || k < .16f || t > .34f || w.ended > .1f) return {}; const bool in = fract(h * 3.7f + .5f * n) < .5f; const auto hit = [](float a) { return a < 0 ? 0 : std::exp(-a * 22) * lim(a * 120, 0, 1); };
    const float a = 6.28319f * h, r = g.narrow * (.25f + .6f * k), z = g.high * (.28f + .42f * fract(h * 7.3f)); return { { r * std::cos(a), r * std::sin(a), z }, (5 + 4 * k) * (in ? .8f : 1) * (hit(t) + .8f * hit(t - .08f) + .5f * hit(t - .19f)), (n + 100 * (float)i) * (in ? -1.f : 1.f) };
}
/* TM_NEWCAR_LOG: what the storms cost the processor in a frame (the renderer has a line of its own: [storm]). */
struct Took { static inline double now_, all, most; static inline int n; std::chrono::steady_clock::time_point at; Took() { if (s_log) at = std::chrono::steady_clock::now(); } ~Took() { if (s_log) now_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count(); }
    static void frame() { if (now_ > 0) { all += now_; most = now_ > most ? now_ : most; if (++n == 240) { tell("storms: %.3f ms a frame of the processor, longest %.3f (of 240 frames)", all / n, most); all = most = 0; n = 0; } } now_ = 0; } };
bool show_storms()      /* all of them to the renderer, for the frame that is being worked out */
{
    rsx_storm o[RSX_STORMS]; int n = 0;
    for (const auto& w : s_tornado) if (w.of) {
        rsx_storm& q = o[n++]; q = {}; const Shape& g = shape(w.st); const float up = 1 - lim(w.age / .8f, 0, 1); q.foot[0] = w.at.x; q.foot[1] = w.at.y; q.foot[2] = w.at.z; q.seed = w.seed; q.high = g.high; q.narrow = g.narrow; q.wide = g.wide; q.skirt = g.skirt;
        q.lean[0] = w.lean.x; q.lean[1] = w.lean.y; q.wind = g.wind; q.turn = g.turn; q.age = w.age; q.up = 1 - up * up * std::sqrt(up); q.ended = lim(w.ended, 0, 99); q.gone = lim(q.ended / 2.4f, 0, 1); q.thick = 1; q.speed[0] = w.on.x; q.speed[1] = w.on.y; q.burst = w.jolt;
        for (int i = 0; i < 2; i++) { const Flash l = flash(w, i); const V3 p = w.at + l.at; q.flash[i][0] = p.x; q.flash[i][1] = p.y; q.flash[i][2] = p.z; q.flash[i][3] = l.bright; q.bolt[i] = l.number; }
        for (int i = 0; i < w.nway; i++) { q.path[i][0] = w.way[i].at.x; q.path[i][1] = w.way[i].at.y; q.path[i][2] = w.way[i].at.z; q.path[i][3] = lim(1 - w.way[i].t / TRACE, 0, 1); } q.hill[0] = w.hill.x; q.hill[1] = w.hill.y; q.lit[0] = w.lit[0]; q.lit[1] = w.lit[1]; const V3 c = place(w.of); q.car[0] = c.x; q.car[1] = c.y; q.car[2] = c.z; }
    return s_body = rsx_live_draw_storms(rd(FRAME), o, n) != 0;
}
void storms_on(Game& f, float d)      /* time goes on, once a frame, not while the game is paused */
{
    constexpr struct { float at, loud; } LANDING[] = { { .42f, .9f }, { .60f, .6f }, { .74f, .75f }, { .98f, .5f }, { 1.2f, .6f }, { 1.55f, .35f }, { 1.9f, .25f } };      /* what flew in it comes down */
    for (auto& w : s_tornado) if (w.of) {
        if (w.ended >= 0 && w.fell < (w.st == DEVIL ? 2 : 7) && w.ended > LANDING[w.fell].at) { const float a = 6.28319f * fract(w.seed + .381966f * (float)w.fell), k = fract(w.seed * 7 + .7549f * (float)w.fell); noise_at(f, w.of, storm_sound(w.fell & 1 ? CLASHES : LANDS), w.at + V3{ std::cos(a), std::sin(a), 0 } * (14 + 22 * k), LANDING[w.fell].loud * (w.fell & 1 ? .5f : 1), 1.4f * k - .7f); w.fell++; }
        w.age += d; w.jolt = lim(w.jolt - d * 3.2f, 0, 1); for (int i = 0; i < w.nway; i++) w.way[i].t += d; while (w.nway && w.way[w.nway - 1].t > TRACE) w.nway--;
        if (w.ended >= 0) { w.ended += d; w.at = w.at + w.on * d; w.on = w.on * std::exp(-1.7f * d); if (w.ended > FALLS && !w.nway) w = {}; } }
}
/* What is known of its place (look_about), taken over smoothly. */
void about(Tornado& w, const Storm& s, float d) { const float k = d > 0 ? lim(d * 6, 0, 1) : 1; w.hill = w.hill + (s.hill - w.hill) * k; for (int i = 0; i < 2; i++) w.lit[i] += (s.lit[i] - w.lit[i]) * k; }
void storm_at(Tornado& w, V3 at, V3 lean, float d)
{
    if (d > 0) { V3 v = (at - w.at) * (1 / d); v.z = 0; if (len(v) < 250) w.on = w.on + (v - w.on) * lim(d * 8, 0, 1); } w.at = at; w.lean = lean;
    if (w.st == DEVIL) return; if (w.nway < 2 || len(w.way[1].at - at) > 9) { if (w.nway < 16) w.nway++; for (int i = w.nway - 1; i > 0; i--) w.way[i] = w.way[i - 1]; } w.way[0] = { at, 0 };
}
/* Without it, particles of the program. Where each of them is, is worked out here, frame by frame: 0 the dark bands of dust and 1 the pale ones around them, drawn like the smoke
 * trails of the missiles (one long stretched cloud from particle to particle; bit 3 of +0x2A = none from here to the next), 2 the dust in it and at its foot. 3, the clods, fly by themselves. */
void grain(uint32_t p, V3 at, float seen, float size, bool gap = false)      /* seen 0..1: how thick; the colours run from thick (1/7 of the life) to nothing (7/7) */
{
    wv(p, at, (1 + 5.99f * (1 - lim(seen, 0, 1))) / 7); wv(p + 0x10, {}); wf(p + 0x2C, size); vm_write16(p + 0x2A, (uint16_t)((vm_read16(p + 0x2A) & ~8u) | (gap ? 8u : 0u)));
}
uint32_t grains(const Special& s, uint32_t i) { const uint32_t e = rd(HAND + 16 * slot_of(s) + 4 * i); return e && vm_read8(e + 0x1665) == 96 ? e : 0; }
void funnel(Special& s, V3 c, float d)      /* c: the middle of its foot */
{
    Storm& w = s.wind; const Shape& g = shape(s.st); const float k = g.high / 44, omega = 6.28319f / ROUND;
    w.age += d; w.on = lim(w.on + d / .35f, 0, 1); const float high = g.high * (.35f + .65f * w.on), t = w.age;
    if (d > 0) { V3 v = (c - w.was) * (1 / d); w.was = c; v.z = 0; if (len(v) > 250) v = {}; w.lean = w.lean + (v * (.3f * k) - w.lean) * lim(d * 3, 0, 1); if (const float l = len(w.lean); l > .42f * g.high) w.lean = w.lean * (.42f * g.high / l); }
    if (s.storm && s.storm->of == s.veh) storm_at(*s.storm, c, w.lean, 0);
    if (s_body) return;
    const auto wide = [&](float h) { h = lim(h, 0, 1.1f); return g.foot + (g.top - g.foot) * h * std::sqrt(h); };
    const auto at = [&](float h, float a, float r) {      /* it leans where it goes, and its middle winds like a rope */
        const float x = lim(h, 0, 1.1f), q = .055f * g.high * x; return c + w.lean * (x * std::sqrt(x)) + V3{ q * std::cos(2.6f * t + 4 * h) + r * std::cos(a), q * std::sin(2.1f * t + 4 * h) + r * std::sin(a), h * high }; };
    for (uint32_t o = 0; o < 2; o++) for (int b = 0; b < BANDS; b++) {      /* counter-clockwise from above and upwards, quickest at the foot */
        float &h = w.high[o][b], &a = w.round[o][b]; h += d * (o ? .22f : .3f); if (h > .94f) { h -= 1.06f; a += 2.4f; } a = std::fmod(a + d * omega * (1.45f - .8f * lim(h, 0, 1)) * (o ? .72f : 1), 6.28319f);
        const uint32_t e = grains(s, o); if (!e) continue; const bool out = o && b & 1; const float turn = o ? 4.f : 4.7f, thick = w.on * lim((h + .1f) * 9, 0, 1) * lim((.96f - h) * 5, 0, 1) * (out ? .5f : o ? .7f : .9f);      /* three of the pale ones go round outside, about the cars in the air */
        for (int j = 0; j < BAND; j++) {      /* the first and the last only give the bend */
            const float u = (float)(j - 1) / (BAND - 3), z = h + (.16f + .02f * (float)b) * u, bow = std::sin(3.14159f * lim(u, 0, 1)), r = (wide(z) * (o ? 1.12f : 1) + (out ? g.far * (.4f + .6f * lim(z * 3, 0, 1)) : 0)) * (1 + .07f * std::sin(5 * u + 2.1f * (float)b + 3 * t));
            grain(e + 0x30u * (uint32_t)(b * BAND + j), at(z, a + turn * (u - 1), r), thick * std::sqrt(bow), k * (out ? .75f : o ? .6f : 1.05f) * (.9f + (o ? 2.2f : 1.5f) * lim(z, 0, 1)) * (.35f + .65f * bow), j == 0 || j >= BAND - 2); } }
    if (const uint32_t e = grains(s, 2)) for (int i = 0; i < 96; i++) {
        const float x = fract(.618034f * (float)i), y = 6.28319f * fract(.754878f * (float)i), z = fract(.569840f * (float)i);
        if (i < 70) { const float h = fract(x + .24f * t); grain(e + 0x30u * (uint32_t)i, at(h, y + .8f * omega * t - 3 * h, wide(h) * (.4f + .6f * z)), .75f * w.on * lim(h * 12, 0, 1) * lim((1 - h) * 5, 0, 1), k * (2.3f + 6 * h) * (.8f + .4f * z)); }
        else { const float p = fract(x + 1.15f * t), r = g.foot + k * (1 + (10 + 6 * z) * p); grain(e + 0x30u * (uint32_t)i, at(0, y + .9f * omega * t - 2.4f * p, r) + V3{ 0, 0, k * (.6f + 3.2f * p * z) }, .8f * w.on * lim(p * 7, 0, 1) * (1 - p), k * (1.8f + 4.2f * p)); } }
}
void blow_out(Game& f, Special& s)      /* it comes apart: half a second more, without us */
{
    if (Tornado* t = s.storm) { s.storm = nullptr; if (t->of == s.veh && t->ended < 0) { t->ended = 0; if (s.st == THROW) { noise_at(f, s.veh, SHOCK, t->at, .9f); noise_at(f, s.veh, storm_sound(BLOW), t->at, 1); } noise_at(f, s.veh, storm_sound(DIES), t->at, t->st == DEVIL ? .35f : .7f); t->on = s.st == THROW ? speed(s.veh) + front(s.veh) * 95 : t->on * .5f; t->on.z = 0; if (s.st == THROW) t->jolt = 1; } }
    if (s.wind.on <= 0) return; s.wind.on = 0; const V3 on = speed(s.veh) * .02f + (s.st == THROW ? front(s.veh) * 2 : V3{});      /* thrown: a gust ahead */
    for (uint32_t i = 0; i < 3; i++) if (const uint32_t e = grains(s, i)) for (uint32_t p = e; p < e + 0x1200; p += 0x30) {
        V3 r = rv(p) - s.wind.was; const float h = r.z; r.z = 0; r = unit(r); wv(p + 0x10, V3{ -r.y, r.x, 0 } * .45f + r * .3f + on + V3{ 0, 0, .1f + .006f * h }, (1 - rf(p + 0xC)) / 16); }
}
V3 eye(const Special& s) { const V3 p = place(s.veh) - V3{ 0, 0, 2 }; return s.st == DEVIL ? s.devil : s.st == CYCLONE ? p + front(s.veh) * CYC_AHEAD : p; }
/* The ground below a point, or as far down as below her own middle: only a yes or no can be asked, so the way down is halved. */
float floor_of(Game& f, V3 p) { const V3 a = p + V3{ 0, 0, 10 }; float lo_ = 0, hi_ = 26; if (free_line(f, a, a - V3{ 0, 0, hi_ })) return p.z - 4; for (int i = 0; i < 5; i++) { const float m = (lo_ + hi_) / 2; (free_line(f, a, a - V3{ 0, 0, m }) ? lo_ : hi_) = m; } return a.z - hi_; }
/* What lies about the foot p of a storm: the ground 12 ft to one side of it (0..3; a wall or a hole does not count), whether the sun reaches it between the houses, low (4) and high (5). */
void look_about(Game& f, Storm& w, V3 p, float high, int what, float soon)
{
    if (what < 4) { const float a = what & 1 ? -12.f : 12.f, z = floor_of(f, p + (what < 2 ? V3{ a, 0, 0 } : V3{ 0, a, 0 })) - w.floor; w.side[what] = std::fabs(z) < 7 ? z : 0; w.hill = V3{ w.side[0] - w.side[1], w.side[2] - w.side[3], 0 } * (1 / 24.f); return; }
    const V3 to = unit(rv(SUN_WAY) * -1), off = unit(V3{ -to.y, to.x, 0 }) * 8; float seen = 0;
    for (int i = 0; i < 2; i++) { const V3 a = V3{ p.x, p.y, w.floor + (what == 4 ? 9 : high * (i ? .8f : .45f)) } + off * (i ? 1.f : -1.f); if (free_line(f, a, a + to * 170)) seen += .5f; }
    w.lit[what - 4] += (seen - w.lit[what - 4]) * soon;
}
/* Its foot on the ground. The ground is looked for sixteen times a second, of the rest one thing at a time: a look costs time. The foot goes there in every picture (until 1.1.12 only with every look: when she jumped it shook).
 * In the air it hangs as far below her as the look goes, 16 ft: so it neither leaps up to her nor down again when she leaves the ground's reach. */
V3 foot(Game& f, Special& s, float d)
{
    V3 p = eye(s); Storm& w = s.wind; p.z += 2;
    if ((w.look -= d) <= 0) {
        w.look = .06f; float z = floor_of(f, p); const float high = shape(s.st).high; if (z > p.z + (s.st == CYCLONE ? 7.5f : 5)) z = p.z - 2.2f;      /* that is a roof: it stays down at the car */ else if (z == p.z - 4) z = p.z - 16;
        w.to = z; if (w.age > 0) look_about(f, w, p, high, w.next++ % 6, .5f); else { w.floor = z; for (int i = 0; i < 6; i++) look_about(f, w, p, high, i, 1); } }
    w.floor += (w.to - w.floor) * (1 - std::exp(-8.5f * d)); p.z = w.floor + .3f; return p;
}
/* The loops of a storm: they swell up with it, some of them come and go with every turn, every tap makes them higher. The roar twice, the second time lower and half a turn later. */
constexpr struct { int sound; float loud[3] /* Spin, Cyclone, Dust Devil */, bend[2] /* at its start, when it stands */, swell, later; } LAYER[] = { { ROAR, { 1, .9f, .4f }, { -1, .3f }, .2f, 0 }, { ROAR, { .7f, .6f, 0 }, { -1, -.75f }, .5f, .5f }, { WIND, { 1, .95f, .6f }, { -1, -.1f }, .45f, .25f }, { GUST, { .65f, .6f, .3f }, { -1, -.2f }, .3f, 0 },
    { DEEP, { 1, .95f, .5f }, { -1, -.5f }, .15f, 0 }, { DEEP, { 1, .9f, 0 }, { -1, .4f }, .4f, .5f }, { TRAIN, { 1, .9f, .35f }, { -1, -.4f }, .35f, .3f }, { SCRAPE, { .8f, .7f, 0 }, { -1, -.5f }, .6f, .7f } };
constexpr int VOICES = sizeof LAYER / sizeof *LAYER; static_assert(VOICES == LOOPS + 2);
int layer(const Special& s) { return s.st == DEVIL ? 2 : s.st == CYCLONE ? 1 : 0; }
void roar(Game& f, Special& s)
{
    const float t = s.storm ? s.storm->age : s.t, up = lim(t / 1.1f, 0, 1), grown = lim((t - .8f) / 2.4f, 0, 1) /* it goes on growing until it lets go */, high = (float)s.taps / TAPS;
    for (int i = 0; i < VOICES; i++) if (const uint32_t fx = s.roar[i]) { const auto& l = LAYER[i]; if (const uint32_t rec = rd(fx + 4); rec != storm_sound(l.sound) && rec != storm_sound(l.sound) + 0x14) { s.roar[i] = 0; continue; }      /* it has ended, and another sound has its place */
        louder(f, fx, (s.st == DEVIL ? 1.75f : 1.6f) * l.loud[layer(s)] * (.3f + .7f * up * up) * (1 + .6f * grown) * (1 - l.swell * (.5f + .5f * std::sin(6.28319f * (t * shape(s.st).turn + l.later)))), lim(l.bend[0] + (l.bend[1] - l.bend[0]) * up + .25f * grown + .5f * high, -1, 1)); }
}
/* Lightning lights the road and the cars about it, and is heard; metal meets metal in the air. */
void storm_life(Game& f, Special& s, float d)
{
    if (!s.storm) return; Tornado& w = *s.storm; roar(f, s); if (w.st == DEVIL) return;
    for (int i = 0; i < 2; i++) {
        const Flash l = flash(w, i); if (l.bright < .08f || !s_body) { dark(f, s, i); continue; }
        lamp(f, s, w.at + V3{ l.at.x, l.at.y, 13 }, V3{ .56f, .74f, 1.3f } * (.55f * l.bright), 85, i);
        if (w.heard[i] != l.number) { w.heard[i] = l.number; noise_at(f, s.veh, storm_sound(STRIKES), w.at + V3{ 0, 0, 12 }, l.number < 0 ? .4f : .5f + .055f * l.bright, l.number < 0 ? -.8f : .5f - .1f * l.bright); } }
    if ((w.clash -= d) <= 0) { w.clash = .35f + .5f * chance(); const float a = 6.28319f * chance(); noise_at(f, s.veh, storm_sound(CLASHES), w.at + V3{ 12 * std::cos(a), 12 * std::sin(a), 10 }, .16f + .22f * chance(), 1.6f * chance() - .8f); }
}
void tw_enter(Game& f, Special& s)
{
    if (s.st < SPIN_A || s.st == DOWN || s.st == THROW) return;
    s.ngot = 0; s.thrown = 0; s.angle = 0; if (s.st == DEVIL) s.devil = place(s.veh) - front(s.veh) * DEVIL_BEHIND - V3{ 0, 0, 2 };
    Storm& w = s.wind; w = {}; for (int o = 0; o < 2; o++) for (int b = 0; b < BANDS; b++) { w.high[o][b] = -.08f + (.1767f * (float)b + .09f * (float)o); w.round[o][b] = 2.4f * (float)b + (float)o; }
    const uint32_t m = PLACE + 0x40u * slot_of(s); const float k = s.st == CYCLONE ? .8f : s.st == DEVIL ? .55f : 1; w.was = foot(f, s, 0); upright(m, w.was);
    Tornado* t = &s_tornado[0]; for (auto& q : s_tornado) if (!q.of) { t = &q; break; } else if (q.ended > t->ended) t = &q;
    static float count; count = fract(count + .6180f); *t = {}; t->of = s.veh; t->st = s.st; t->ended = -1; t->at = w.was; t->seed = fract(count + .13f * (float)player(s.veh)); about(*t, w, 0); s.storm = t;
    if (!show_storms()) { lasting(f, s, 0, DARK, m, {}, 1); lasting(f, s, 1, PALE, m, {}, 1); lasting(f, s, 2, DUST, m, {}, 1); lasting(f, s, 3, CLODS, m, { 0, 0, .5f }, k); }
    shake(f, s.veh, s.st == DEVIL ? .2f : .45f);
    noise_at(f, s.veh, storm_sound(ERUPTS), w.was, s.st == DEVIL ? .3f : s.st == CYCLONE ? .55f : .75f); if (s.st != DEVIL) noise_at(f, s.veh, storm_sound(BLOW), w.was, s.st == CYCLONE ? .8f : 1); noise(f, s.veh, JET, m + 0x30, true); s.humming = true; for (int i = 0; i < VOICES; i++) if (LAYER[i].loud[layer(s)] > 0) s.roar[i] = noise(f, s.veh, storm_sound(LAYER[i].sound), m + 0x30, false);
    roar(f, s);
}
void tap(Game&, Special& s)      /* makes the throw harder, and the roar goes up (roar), four semitones at most */
{ s.taps = s.taps < TAPS ? s.taps + 1 : TAPS; if (s.storm) s.storm->jolt = lim(s.storm->jolt + .35f, 0, 1); }
void toss(Game& f, Special& s, Catch& k, V3 vel, float points, V3 c)
{
    if (const uint32_t bit = 1u << (player(k.veh) & 31u); link(s.st)) { if (s.thrown & bit) points = lim(points, 0, FAST_DMG); else if (points > FAST_DMG) s.thrown |= bit; }      /* the full throw once in a Spin; who falls back into it is only knocked aside */
    k.done = true; k.rest = 1.5f; hurt(f, s.veh, k.veh, T_WIND, points, c); move(f, k.veh, vel, { 3, 2, 5 }); puff(f, 0x51, place(k.veh), .8f); noise(f, s.veh, TOSS, body(k.veh) + 0x40, true);
    if (s.storm) s.storm->jolt = 1; shake(f, k.veh, .9f); shake(f, s.veh, .4f); rumble(f, k.veh);
    tell("player %u throws player %u: %.0f %.0f %.0f ft/s", player(s.veh), player(k.veh), vel.x, vel.y, vel.z);
}
/* Everybody who is still in the air when the storm ends: off the ring as always, from the cyclone where she points, hard (THROW) or when its time is up less so. */
void let_go(Game& f, Special& s, int how)
{
    const V3 v = speed(s.veh), c = place(s.veh);
    for (int i = 0; i < s.ngot; i++) {
        Catch& k = s.got[i]; if (k.done || !alive(k.veh)) continue; V3 out = place(k.veh) - c; out.z = 0; out = unit(out);
        if (link(s.st)) toss(f, s, k, v + out * 60 + V3{ -out.y, out.x, 0 } * 70 + V3{ 0, 0, 34 }, SPIN_DMG + TAP_DMG * (float)s.taps, c);
        else toss(f, s, k, how == THROW ? v + front(s.veh) * 110 + V3{ 0, 0, 30 } : v + front(s.veh) * 45 + V3{ 0, 0, 24 } /* ahead and away: not down in front of her wheels */, CYC_THROW, c); }
}
struct Wind { float reach, ring, high; int most; float round, points; };      /* round: seconds until it throws somebody off by itself, 0 = never; points: of the throw, else of the catch */
/* Another Twister whose own storm runs stands in its eye: no second storm takes her. Two that held each other added their speeds in every picture, and both flew off (measured: 140 ft up, thrown at 470 ft/s). */
bool hangs(uint32_t v);      /* a Dragula's skull has him, or Mr. Slam's bucket */
bool lifted(uint32_t v); uint32_t lifter(uint32_t v); bool grips(const Special& s); void pass_by(Game& f); extern int s_grips;      /* Mr. Slam's bucket; whose; how many are in use */
bool in_her_eye(uint32_t v) { const Special* q = find(v); return q && q->car == TWISTER && !q->over && ((link(q->st) && q->t < SPIN_TIME) || q->st == CYCLONE); }
/* The wind takes whoever is near `c` and carries him round on a ring. */
void whirl(Game& f, Special& s, V3 c, const Wind& w, float d)
{
    const V3 me = speed(s.veh), cv{ me.x, me.y, 0 }; const bool fast = w.round > 0 && len(cv) > FAST;
    for (int i = 0; i < s.ngot;) { Catch& k = s.got[i]; if (!alive(k.veh) || (k.done && (k.rest -= d) <= 0)) s.got[i] = s.got[--s.ngot]; else i++; }
    each_car([&](uint32_t v) {
        if (!enemy(s.veh, v)) return; Catch* k = nullptr; int held = 0; for (int i = 0; i < s.ngot; i++) { if (s.got[i].veh == v) k = &s.got[i]; held += !s.got[i].done; }
        const V3 r = place(v) - c; const float h = std::sqrt(r.x * r.x + r.y * r.y) + .01f;
        if (!k) {
            if (held >= w.most || s.ngot >= 8 || h > w.reach + longer(v, { r.x / h, r.y / h, 0 }) || std::fabs(r.z) > 16 || in_her_eye(v) || hangs(v) || (!sees(f, s.veh, v) && !free_line(f, place(s.veh) + V3{ 0, 0, 10 }, place(v) + V3{ 0, 0, 5.5f }) /* over a parked car or a low wall */)) return;
            k = &s.got[s.ngot++]; *k = { v, 0, 0, false }; if (w.round <= 0) hurt(f, s.veh, v, T_WIND, w.points, c);
            if (s.storm) s.storm->jolt = 1; puff(f, 0x51, place(v), .7f); noise(f, s.veh, CRUNCH, body(v) + 0x40, true); shake(f, v, .8f); rumble(f, v); rumble(f, s.veh); }      /* a jolt: metal, dust, both drivers feel it */
        if (k->done) return; k->t += d; const V3 out{ r.x / h, r.y / h, 0 }, on{ -out.y, out.x, 0 };      /* counter-clockwise from above */
        if (w.round > 0 && k->t > w.round) { toss(f, s, *k, cv + out * 60 + on * 70 + V3{ 0, 0, 34 }, fast ? FAST_DMG : w.points, c); return; }
        const float turn = 6.28319f / ROUND, over = lim(r.z / (w.high * .6f), 0, 1), ring = w.ring + (w.round > 0 ? 9 * (1 - over) : 0);      /* up first, then in: nobody goes through her */
        move(f, v, cv + on * (turn * w.ring * lim(k->t / .15f, 0, 1) * (.35f + .65f * over)) + out * lim((ring - h) * 8, -90, 90) + V3{ 0, 0, lim((w.high * lim(k->t / .2f, 0, 1) - r.z) * 8, -50, 75) }, { 1.5f, 1, turn * .5f }); });
}
/* She is the eye of the storm: what she has caught must not throw her. Cars that flew round her knocked against her while they were pulled in and when they fell (measured: up to 118 ft/s from one of them, 20 ft up
 * into the air; and at that speed the wind took her for a fast car and gave everybody FAST_DMG only). So they pass her by, the way the program has it for a car and what hangs on it (0x1065xx): the two bodies get
 * the number of her group (vehicle +0x5B6C) and each the other's part as the one it does not meet (body +0x2C: layer | part << 5 | not with << 10 | group << 16). Between each other, and with walls, ground and everybody else,
 * they collide as always. Whom she has let go gets his own back when he is clear of her. On every PC the same, each for the bodies it has. */
struct Pass { uint32_t veh, body, of, is; } s_pass[19];
constexpr uint32_t V_GROUP = 0x5B6C, B_MEETS = 0x2C, ALL_CARS = 2, HERS = 2 | 4 << 5 | 5 << 10, THEIRS = 2 | 5 << 5 | 4 << 10;
void pass_by(Game& f)
{
    const uint32_t n = std::min<uint32_t>(rd(NCARS), 19); bool any = false; for (const auto& s : s_all) any |= s.veh && s.car == TWISTER && s.ngot > 0; any |= s_grips > 0; for (const auto& q : s_all) any |= q.veh && grips(q); for (const auto& p : s_pass) any |= p.veh != 0; if (!any) return;
    const int counted = s_grips; for (const auto& q : s_all) if (q.veh && grips(q)) s_grips = std::max(s_grips, 1);      /* caught since the last count */
    for (uint32_t i = 0; i < n; i++) {
        Pass& p = s_pass[i]; const uint32_t v = rd(CARS + 4 * i), b = v ? rigid(v) : 0; if (p.veh && (p.veh != v || p.body != b)) p = {}; if (!b) continue;
        uint32_t of = 0; bool blows = false; for (const auto& s : s_all) if (s.veh && s.car == TWISTER && s.veh != v) for (int k = 0; k < s.ngot; k++) if (s.got[k].veh == v && !blows) of = s.veh, blows = in_her_eye(s.veh);
        /* The bucket goes before a storm. A storm that is over kept its list until her next one (until 1.1.6): Mr. Slam, thrown by it once, kept the numbers of HER group for minutes, met whom he held, and was pushed with 50 to 117 ft/s in every tick of every hold (2026-12-25) */
        const Special* me = find(v); const bool slam = me && me->car == SLAM, has = slam && grips(*me); bool had = has; if (slam) for (const auto& q : s_pass) had |= q.veh && q.of == v;      /* he holds somebody; or whom he threw is still beside him */
        if (const uint32_t l = lifter(v)) of = l; else if (has || (had && !blows)) of = 0; else if (of && !blows && p.of && p.of != of && alive(p.of)) if (const Special* q = find(p.of); q && q->car == SLAM && len(place(v) - place(p.of)) < 24) of = p.of;
        if (!of && !had && p.of && alive(p.of)) if (const float away = len(place(v) - place(p.of)); away < 24 || (away < 90 && !alive(v) && in_her_eye(p.of))) of = p.of;      /* still beside her, a wreck too: who dies in the storm
                                                         * dies on her nose; and the wind reaches 40 ft ahead: whom its first touch kills lies on her road, and she ran into him (measured: 60 ft/s, 26 of it up) */
        if (of || p.veh) p.veh = v, p.body = b, p.of = of; }
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t v = rd(CARS + 4 * i), b = v ? rigid(v) : 0; if (!b) continue; Pass& p = s_pass[i];
        bool hers = false; uint32_t his = 0; for (const auto& q : s_pass) if (q.veh && q.of == v) { hers = true; if (const uint32_t w = rd(q.body + B_MEETS); !q.is && w >> 16) his = w; }      /* his: Junkyard Dog has such numbers of his own, for his hook. They stay; the one Mr. Slam holds him with gets the other part of HIS group (2026-12-25: the two bodies shot 280 ft down the road at 280 ft/s) */
        const bool slam = hers && his && [&] { for (const auto& q : s_all) if (q.veh == v && q.car == SLAM) return true; return false; }();
        const uint32_t want = p.of ? rd(p.of + V_GROUP) << 16 | THEIRS : slam ? (his & 0xFFFF001Fu) | (his >> 10 & 31u) << 5 | (his >> 5 & 31u) << 10 : hers ? rd(v + V_GROUP) << 16 | HERS : ALL_CARS, now_ = rd(b + B_MEETS);
        if (now_ != want && (now_ == ALL_CARS || (p.is && now_ == p.is))) {      /* a car with a trailer has such numbers of its own: hands off */
            wr(b + B_MEETS, want); if (rd(b + 8)) { f.go(0x115A74u, { 0x11C9264u }); f.go(0xB434B8u, { rd(0x11C9264u), b, 0, 1 }); f.go(0x115A60u, { 0x11C9264u }); } p.veh = v; p.body = b; p.is = want; }
        if (!p.of && !hers && (!p.is || rd(b + B_MEETS) == ALL_CARS)) p = {}; }
    s_grips = counted;
}
void tw_tick(Game& f, Special& s, float d)
{
    const bool spin = link(s.st); s.tilt = lim(s.tilt + d / (spin && s.t < SPIN_TIME ? RISE : -SETTLE), 0, 1);
    if (!in_her_eye(s.veh)) for (int i = 0; i < s.ngot;) { Catch& k = s.got[i]; if (!alive(k.veh) || !k.done || (k.rest -= d) <= 0) s.got[i] = s.got[--s.ngot]; else i++; }      /* the storm is over: its list ends too. Until 1.1.6 it lasted to her next storm, and whoever had been in one drove right through her (pass_by) */
    if (s.st < SPIN_A || s.over) return;
    const V3 c = eye(s); if ((spin && s.t < SPIN_TIME) || s.st == CYCLONE || s.st == DEVIL) { s.angle = std::fmod(s.angle + 6.28319f / ROUND * d, 6.28319f); Took took; const V3 p = foot(f, s, d); upright(PLACE + 0x40u * slot_of(s), p); funnel(s, p, d); storm_life(f, s, d); }
    if (spin && s.t > RISE && s.t < SPIN_TIME) whirl(f, s, c + V3{ 0, 0, 2 }, { SPIN_REACH, SPIN_RING, SPIN_HIGH, 8, ROUND, SPIN_DMG + TAP_DMG * (float)s.taps }, d);
    if (s.st == CYCLONE) whirl(f, s, c + V3{ 0, 0, 2 }, { CYC_REACH, CYC_RING, CYC_HIGH, CYC_MOST, 0, CYC_DMG }, d);
    if (spin && s.t > RISE + ROUND && s.t < SPIN_TIME) hurt_things(f, s.veh, c, SPIN_REACH, T_WIND, SPIN_DMG + TAP_DMG * (float)s.taps, SPIN_TIME + 1);
    if (s.st == CYCLONE) hurt_things(f, s.veh, c, CYC_REACH, T_WIND, CYC_DMG + CYC_THROW, CYC_TIME + 1);
    if (s.st == DEVIL) hurt_things(f, s.veh, s.devil, DEVIL_REACH, T_WIND, DEVIL_DMG, DEVIL_TIME + 1);
    if ((spin || s.st == CYCLONE) && own(s.veh) && shocked(s.veh)) { done(f, s, DOWN); return; }
    if ((spin && s.t >= SPIN_TIME) || (s.st == CYCLONE && s.t >= CYC_TIME)) let_go(f, s, PAUSE);
    if (s.st == DEVIL) each_car([&](uint32_t v) {
        if (!enemy(s.veh, v) || len(place(v) - s.devil) > DEVIL_REACH + longer(v, unit(flat(place(v) - s.devil))) || s.ngot >= 8 || hangs(v)) return; for (int i = 0; i < s.ngot; i++) if (s.got[i].veh == v) return;
        s.got[s.ngot] = { v, 0, 0, true }; V3 way = speed(v) * .4f; way.z = 36; toss(f, s, s.got[s.ngot++], way, DEVIL_DMG, s.devil); });
    if (s.t >= (spin ? SPIN_TIME + SETTLE : s.st == CYCLONE ? CYC_TIME : s.st == DEVIL ? DEVIL_TIME : SETTLE)) done(f, s);
}
void tw_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (link(s.st)) { if (edge && s.taps < TAPS) enter(f, s, s.st == SPIN_A ? SPIN_B : SPIN_A); return; }
    if (s.st == CYCLONE) { if (edge && s.t > .4f) { rumble(f, s.veh); enter(f, s, THROW); } return; }
    if (s.st >= SPIN_A || s.wait > 0 || !edge || rounds(f, s) < 1) return;
    take_round(f, s); rumble(f, s.veh); enter(f, s, rear ? DEVIL : alt ? CYCLONE : SPIN_A);
}
/* The drawn car, up on her nose and round. After the physics (vehicle +0x58), before the driver is put into his seat; taken back before the next frame's work starts. */
void turn(Special& s)
{
    if (s.tilt <= 0) return; const uint32_t o = body(s.veh); for (uint32_t i = 0; i < 16; i++) s.straight[i] = rd(o + 0x10 + 4 * i);
    const float q = s.tilt * s.tilt * (3 - 2 * s.tilt), t = 1.5708f * q, a = (s.angle > 3.14159f ? s.angle - 6.28319f : s.angle) * lim(s.tilt * 2 - 1, 0, 1) /* at the end the short way back */, ct = std::cos(t), st = std::sin(t), ca = std::cos(a), sa = std::sin(a);
    const V3 x = side(s.veh), y = front(s.veh), z = up(s.veh), y2 = y * ct - z * st, z2 = z * ct + y * st; const auto round = [&](V3 v) { return V3{ v.x * ca - v.y * sa, v.x * sa + v.y * ca, v.z }; };
    wv(o + 0x10, round(x)); wv(o + 0x20, round(y2)); wv(o + 0x30, round(z2)); V3 p = rv(o + 0x40); p.z += 5 * st; wv(o + 0x40, p, 1); s.turned = true;
}
/* Her storm is 64 ft high and 60 wide: from the usual place behind the car the driver looks at a wall of dust. So the view goes back and up while it stands, in every view behind the car, and home again when it is over.
 * The numbers stand in the camera of the player's view (+0x120 the point it looks at, +0x130 its place, both from the car); it goes there by itself, and what the player chose (state +0x174) stays. */
struct View { float back, up, look, ahead; }; constexpr View VIEW_LIFT = { 19, 17, 6, 8 } /* Mr. Slam: the car in the raised bucket stands over his cab, and where it hits the road must be seen over the cab, too */, VIEW_ROAD = { 15, 25, 0, 34 } /* the crack runs ahead of him: from the usual height his own cab hides all of it (seen 2026-12-25) */, VIEW_SPIN = { 38, 11, 6 }, VIEW_AHEAD = { 24, 8, 5 }, VIEW_DEVIL = { 28, 9, 2 }, VIEW_PUSH = { 9, 1.5f, 0 } /* the turbine: the car runs away from its driver's eyes, and its jet is in the picture */;
bool crack_to_see(const Special& s); void mn_look(Special& s, float d);
/* While it is `on` the view goes as far back, up .. as k says, in `secs` seconds, and home again in one. */
void look_so(Special& s, float d, bool on, const View& k, float secs = .6f)
{
    if (!on && s.away <= 0) return;
    if (on) { s.off[0] = k.back; s.off[1] = k.up; s.off[2] = k.look; s.off[3] = k.ahead; }
    s.away = lim(s.away + d / (on ? secs : -1), 0, 1); if (!person(s.veh)) return; const float q = s.away * s.away * (3 - 2 * s.away);
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        const uint32_t c = CAMERAS + 0x24A0u * i, at = vm_read8(c + 0x21u), view = rd(c + 0x174u); if (rd(c - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(c + 0x20u) || rd(BY_PLAYER + 4 * at) != s.veh || view < 1 || (view > 3 && view != 5)) continue;
        const uint32_t row = 0xF382B8u + 0xC0u * rd(s.veh + 0x6Cu) + 0x18u * view; const V3 look = rv(row), stand = rv(row + 0xC); wv(c + 0x120, look + V3{ 0, s.off[3] * q, s.off[2] * q }); wv(c + 0x130, stand + V3{ 0, -s.off[0] * q, s.off[1] * q }); }
}
void look_back(Special& s, float d) { if (const auto look = kind_of(s).look) look(s, d); }
void look_far(Special& s, float d)      /* Twister, Dragula, Mr. Slam */
{
    const bool slam = s.car == SLAM, push = s.car == DRAGULA, spin = link(s.st) && s.t < SPIN_TIME, on = (!s.over && (slam ? s.st == S_HOLD || s.st == S_FIST || s.st == S_ROAD : push ? s.st == TURBINE && s.t < HOWL + PUSH_TIME : spin || s.st == CYCLONE || s.st == DEVIL)) || (slam && crack_to_see(s));
    look_so(s, d, on, slam ? (s.st == S_HOLD ? VIEW_LIFT : VIEW_ROAD) : push ? VIEW_PUSH : s.st == DEVIL ? VIEW_DEVIL : s.st == CYCLONE ? VIEW_AHEAD : VIEW_SPIN, slam ? .45f : .6f);
}
void put_back(Special& s) { if (!s.turned) return; s.turned = false; const uint32_t o = body(s.veh); if (o) for (uint32_t i = 0; i < 16; i++) wr(o + 0x10 + 4 * i, s.straight[i]); }

/* ---- the driver's hands ---- */
/* Whom the special would take now: the marker and the shot ask the same question. */
uint32_t skull_prey(Game& f, const Special& s, bool rear);
uint32_t aim(Game& f, const Special& s, bool alt, bool rear) { return kind_of(s).aim(f, s, alt, rear); }
/* The program's own ring on the target (as 0x2D5888 makes it for Axel); it fills with the charge and blinks while MAX ATTACK is there. */
void marker(Game& f, Special& s, bool alt, bool rear, float d)
{
    const Kind& k = kind_of(s); const float full = k.locked ? k.locked(s) : -1; const uint32_t l = s.l, v = s.veh; const bool charging = s.car == CRAZY8 && s.st == CHARGE, drags = s.car == DRAGULA && s.st == DRAG, linked = full >= 0 || drags || (s.car == CRAZY8 && s.st != CHARGE && s.st >= LINK_A);
    if (!linked && (s.seek -= d) <= 0) { s.seek = .1f; s.mark = s.wait > 0 || rounds(f, s) < 1 ? 0 : handle(f, aim(f, s, alt, rear)); }
    uint32_t t = object(f, linked ? s.target : s.mark); if (t && !alive(t)) t = 0;
    if (!rd(l + 0xE8)) {
        const uint32_t p = f.local(0x100); f.go(0x1CC834u, { v, p, p + 4 }); f.go(0x1CC8A4u, { v }); const double size = f.f1(); const uint32_t view = f.go(0x2B8C6Cu, { PLAYERS + PLAYER * (player(v) & 0xFFu) });
        wr(l + 0xE8, f.go(0xD86D8u, { 0xFDD510u, 0x2055, 0, 0, view }, { rf(p), rf(p + 4), size })); }
    const bool best = charging && s.t >= MAX_FROM && s.t <= MAX_TO; vm_write8(l + 0x135, (uint8_t)((vm_read8(l + 0x135) & ~4u) | (best ? 4u : 0u)));
    wf(l + 0x2C, 1); wf(l + 0x28, full >= 0 ? lim(full, 0, 1) : charging ? lim(s.t / MAX_FROM, 0, 1) : drags ? lim(1 - s.t / DRAG_TIME, 0, 1) : link(s.st) && linked ? lim(1 - s.t / LINK_TIME, 0, 1) : 0);
    f.virt(l, 0x74, { t, 1 }); f.go(0x3294A8u, { l, t || k.free_shot >> alt & 1 });
}
bool on_road(Game& f, uint32_t v);      /* tm_newcars_slam.inc */  uint32_t dki_to_ram(Game& f, uint32_t me);      /* tm_newcars_dtooth.inc: somebody in a popsicle before him */
constexpr float TEAR = 120;      /* the front of Mr. Slam's crack, feet a second */
#include "tm_newcars_driver.inc"
#include "tm_newcars_dragula.inc"
#include "tm_newcars_slam.inc"
#include "tm_newcars_minion.inc"
#include "tm_newcars_minion_special.inc"
/* ---- for the five of cars_lore.md, 929 to 933 ---- */
bool s_five_on, s_five_seen; int s_five_after;      /* some of their forms (rsx_five.h) are there; the renderer draws them; so many frames it still hears of them */
template <class T, size_t N> T* more(T (&a)[N], int& n) { if (n >= (int)N) return nullptr; a[n] = T{}; return &a[n++]; }      /* the next free one, empty: if (rsx_ring* r = more(o.ring, o.rings)) ..; nullptr: all are taken */
constexpr uint32_t FIVE_POINTS = 9; static_assert(0x300u + 0x10u * 5u * FIVE_POINTS <= 0x600u);
constexpr uint32_t five_text(int kind, int alt) { return TM_NC_FIVE + 0x40u * (uint32_t)(2 * (kind - DARKTOOTH) + alt); }      /* the names of his two specials, for Kind::word */
constexpr uint32_t five_point(int kind, uint32_t n) { return TM_NC_FIVE + 0x300u + 0x10u * ((uint32_t)(kind - DARKTOOTH) * FIVE_POINTS + n); }      /* nine places of his own in the guest's memory (wv), for noises and lasting particles to follow; of all cars of this kind together */
void five_words(int kind, const char* main_, const char* alternate)      /* 31 letters at most */
{ for (int i = 0; i < 2; i++) { uint32_t a = five_text(kind, i), n = 0; const char* t = i ? alternate : main_; if (vm_read16(a) == (uint8_t)*t) continue; for (; *t && n < 31; t++, n++) vm_write16(a + 2 * n, (uint16_t)(uint8_t)*t); vm_write16(a + 2 * n, 0); } }
#include "tm_newcars_dtooth.inc"
#include "tm_newcars_pizza.inc"
#include "tm_newcars_spectre.inc"
#include "tm_newcars_thumper.inc"
#include "tm_newcars_widow.inc"
#include "tm_newcars_minion_semi.inc"
#include "tm_newcars_kinds.inc"
uint32_t lifter(uint32_t v) { const Special* s = slam_of(v); return s ? s->veh : 0; }
/* TM_NEWCAR_DRIVERS=0: the computer drivers as they were until 12-23: a use whenever somebody is near enough. */
bool bot_press_old(Game& f, Special& s, float d)
{
    if (s.car == DRAGULA || s.car == SLAM || s.car > MINION) return bot_press(f, s, d);
    if (s.car == CRAZY8 && link(s.st)) return true; if (s.hold > 0) return (s.hold -= d) > 0;
    if ((s.think -= d) > 0) return false; s.think = .3f + 1.2f * chance(); if (s.wait > 0 || s.st >= (s.car == YELLOW ? FIRED : LINK_A)) return false;
    const float luck = chance(); const auto seen = [&](float reach, float cone, float dir) { const uint32_t e = nearest(f, s.veh, reach, cone, dir); return e ? len(place(e) - place(s.veh)) + .1f : 0.f; };
    const auto fire = [&](int plan, float hold) { s.plan = plan; s.hold = hold; return true; };
    if (s.car == CRAZY8) return luck < .35f && seen(130, .8f, 1) > 0 ? fire(1, .8f + .6f * chance()) : seen(105, -2, 1) > 0 && fire(0, 0);
    if (s.car == YELLOW) {
        const float l = luck < .4f ? seen(150, .9f, 1) : 0; if (l > 60) return fire(1, lim((l / 1.25f - THROW_NEAR) / (THROW_FAR - THROW_NEAR), .1f, 1) * HOLD_MAX);
        return luck < .4f && seen(60, .8f, -1) > 0 ? fire(2, .1f) : seen(120, -2, 1) > 0 && fire(0, 0); }
    if (len(speed(s.veh)) > FAST) return seen(40, .8f, 1) > 0 ? fire(1, 0) : seen(45, .8f, -1) > 0 && fire(2, 0);
    return luck < .3f && seen(34, .7f, 1) > 0 ? fire(1, 0) : seen(24, -2, 1) > 0 && fire(0, 0);
}
/* The program's word for "to the rear" (pad object +0x10, bit 0x10) stands for one picture only, the one in which the D-pad's down is pressed (0xF9948 asks 0x5BDBE8 "just pressed"; its own rear shots need no more).
 * What is held (Surge's charge, the Static Field's surges) has to ask the pad's newest report itself: +0xF = the D-pad's down. */
bool rear_held(Game& f, uint32_t pad) { const uint32_t p = rd(pad + 8), r = p ? f.go(0x5C0B98u, { p, 0 }) : 0; return r && vm_read8(r + 0xF); }
void input(Game& f, Special& s)
{
    const uint32_t v = s.veh, pad = rd(v + V_PAD); if (!own(v) || !alive(v)) return; const float d = dt(); if (s.wait > 0) s.wait -= d;
    const bool robot = bot(v), back = !robot && rd(pad + 0x10) & 0x10u, down = robot ? (s_drivers ? bot_press : bot_press_old)(f, s, d) : back || (int8_t)vm_read8(pad + 0x24) > 1 || (s.car == CRAZY8 && s.down && s.rear && rear_held(f, pad)), edge = down && !s.down; s.down = down;      /* the button "to the rear" fires by itself */
    if (!robot && (s.st < LINK_A || (s.car == YELLOW && s.st == READY))) f.go(0x3339F8u, { s.l });      /* the button that changes to the alternate weapon */
    const bool alt = robot ? (down || s.st == HOLD) && (s.plan == 1 || (s.plan == 2 && s.car == YELLOW)) : vm_read8(s.l + 0x134) & 0x40u, rear = robot ? s.plan == 2 : back;      /* HOLD == CHARGE */
    if (edge && s.st != CHARGE) s.rear = rear;
    if (s.car != YELLOW && s.st < LINK_A && s.wait <= 0) { const int st = s.hand && rounds(f, s) > 0 ? ARMED : IDLE; if (st != s.st) enter(f, s, st); }      /* (the stakes of the Yellow Jacket have their own READY) */
    kind_of(s).input(f, s, down, edge, alt, rear);
    if (s.hand && person(v)) { marker(f, s, alt, rear, d); if (alt) vm_write8(v + 0x3E30u, 1); }      /* the picture of the alternate weapon on the panel */
}

/* ---- slots of the class (r3 = launcher) ---- */
Special* mine(ppu_context* ctx) { return find(rd((uint32_t)ctx->gpr[3] + 0xD8u)); }
void slot_on(ppu_context* ctx)
{ Special* s = mine(ctx); uint32_t r; { Game f(ctx); r = f.go(0x328F98u, { ctx->gpr[3], ctx->gpr[4] }); } if (s) { s->down = true; s->mark = 0; s->seek = 0; } ctx->gpr[3] = r; }      /* a button still held from the weapon before must not fire this one */
void slot_off(ppu_context* ctx) { Special* s = mine(ctx); uint32_t r; { Game f(ctx); r = f.go(0x329108u, { ctx->gpr[3] }); if (s) { s->down = false; if (own(s->veh) && in_hand(*s)) enter(f, *s, IDLE); } } ctx->gpr[3] = r; }
void slot_stop(ppu_context* ctx) { if (Special* s = mine(ctx)) { Game f(ctx); enter(f, *s, IDLE, 0, true); s->ngot = 0; } }
void slot_gone(ppu_context* ctx)
{
    Special* s = mine(ctx); if (!s) return; Game f(ctx); put_back(*s); s->humming = true; off(f, *s);      /* humming: whatever still follows the car ends, too */
    if (rd(s->l + 0xE8)) { f.go(0xD6528u, { rd(s->l + 0xE8) }); wr(s->l + 0xE8, 0); }      /* the marker */
    for (uint32_t w = SHOTS; w < SHOTS + N_SHOTS * SHOT; w += SHOT) if (our_shot(w, s->veh)) dress(f, w, 0);
    for (auto& q : s_pools) if (q.from == s->veh) q.shot = 0;
    forget(f, s->veh); *s = Special{};
}
void slot_hand(ppu_context* ctx) { if (Special* s = mine(ctx)) { Game f(ctx); s->hand = true; input(f, *s); } }
void slot_rest(ppu_context* ctx)      /* another weapon is in the hand: a computer driver uses the special all the same (its own choice of weapons takes it only now and then) */
{ if (Special* s = mine(ctx)) { s->hand = false; if (own(s->veh) && bot(s->veh)) { Game f(ctx); input(f, *s); } else if (s->wait > 0) s->wait -= dt(); } }
void slot_gauge(ppu_context* ctx)
{ const Special* s = mine(ctx); const auto gauge = s ? kind_of(*s).gauge : nullptr; ctx->fpr[1] = gauge ? gauge(*s) : 0; }
void slot_state(ppu_context* ctx)      /* the bots' code for 910 and 914 takes only 1 for "ready" (0x52EA0C) */
{ const Special* s = mine(ctx); const uint32_t st = rd((uint32_t)ctx->gpr[3] + 0x140u); ctx->gpr[3] = !st || (st == READY && s && s->car == YELLOW) ? 1 : st; }
constexpr struct { int slot; void (*fn)(ppu_context*); } SLOT[] = { { 0x0C, slot_on }, { 0x10, slot_off }, { 0x14, slot_stop }, { 0x20, slot_gone }, { 0x24, slot_hand }, { 0x28, slot_rest }, { 0x50, slot_gauge }, { 0xA8, slot_state } };

/* ---- hooks ---- */
void on_object(ppu_context* ctx)      /* 0x110018: every numbered thing of a file while it is loaded (r4 the node) */
{
    const uint32_t node = (uint32_t)ctx->gpr[4], id = vm_read16(node + 4); const bool model = vm_read8(node) == 4; s_object(ctx); drain(ctx);
    const uint32_t v = model ? rd(0xF3EB64u) : 0; if (!v) return;      /* the car that is being loaded */
    if (id >= 900 && id < 960) { for (auto& m : s_models) if (m.veh == v) m = Model{}; }
    else if (id == 4018 || id == 4020) { Model* k = nullptr; for (auto& m : s_models) if (m.veh == v) k = &m; if (!k) for (auto& m : s_models) if (!m.veh) { k = &m; break; } if (k) k->veh = v, k->shot[id == 4020] = node; }
}
void show(const Special& s)      /* the part of the model that is only there while the special is ready or running */
{ const uint32_t n = rd(s.veh + 0xAE10u); if (n && vm_read8(n + 1) > 1) { const auto shows = kind_of(s).shows; vm_write8(rd(s.veh + 0xAE14u), shows ? shows(s) : s.st == ARMED || (s.st >= LINK_A && !s.over)); } }
/* The program does not work on a wreck (vehicle +0x54 is not called for it): what ran would stand still as it was, storm, lightning and noise, and go on when the car is back. So whichever car comes
 * first in a picture looks after all of them: who is not alive, or was left out for more than three pictures, has nothing running. Whom she held just falls. Nothing is sent: every PC sees it by itself. */
uint32_t s_round;
void gone(Game& f)
{
    s_round++;
    for (auto& s : s_all) if (s.veh && (s.st >= LINK_A || s.storm || s.tilt > 0) && (s_round - s.round > 3 || !alive(s.veh))) {
        const int was = s.st; put_back(s); s.ngot = 0; s.tilt = 0; s.spent = false;
        if (find(s.veh)) enter(f, s, IDLE, 0, true); else { off(f, s); s.st = IDLE; } look_back(s, 9);
        tell("the car of player %u is a wreck: its special (state %02X) ends", player(s.veh), was); }
}
void say_cars(Game& f);
void first(ppu_context* ctx) { static uint32_t frame; if (rd(FRAME) == frame) return; frame = rd(FRAME); check(); Game f(ctx); Took::frame(); gone(f); pass_by(f); for (const Kind& k : KINDS) if (k.on) k.on(f, dt()); s_ghosts = 0; for (const auto& s : s_all) s_ghosts += passes(s); show_five(); say_cars(f); }      /* once in a picture */
void held(ppu_context* ctx) { if (s_holding) { Game f(ctx); const uint32_t v = (uint32_t)ctx->gpr[3]; unlift(v); dragged(f, v, dt()); if (s_grips) { lift(f, v, dt()); hooked(f, v, dt()); } } }
void on_update(ppu_context* ctx)      /* vehicle +0x54, first thing of a car in a frame, before the weapons move; not while the game is paused */
{
    first(ctx); held(ctx);
    if (Special* s = find((uint32_t)ctx->gpr[3])) {
        Game f(ctx); const Kind& k = kind_of(*s); const float d = dt(); put_back(*s); s->round = s_round; s->t += d;
        if (alive(s->veh)) k.tick(f, *s, d); else if (s->st) enter(f, *s, IDLE, 0, true);
        look_back(*s, d); if (k.late) k.late(ctx, f, *s, d);
        if (s_drivers && own(s->veh) && bot(s->veh)) at_the_wheel(f, *s, d);
        if (s->car == YELLOW) { shots(f, s->veh, d); pools(f, s->veh, d); }
        if ((s->again -= d) <= 0 && (s->st || s->t < 1.2f)) send(f, *s);
        show(*s); }
    s_update(ctx); drain(ctx);
}
/* Ten classes have an update of their own in that place of their table. It calls 5F410 directly (the two trucks through 189680) or not at all (Talon), and on_update never sees their cars: Junkyard Dog drove off in
 * the skull's chain. All that is done to somebody else's car THERE is to hold it, so that is all they need; as long as nobody hangs nothing is changed for them. (Of what else hangs on a class: the hit, +0x14, is the same
 * in all of them, and the drawing, +0x58, is only needed for our own cars, which are of the plain class.) */
constexpr uint32_t OWN_UPDATE[] = { 0x186158u /* 900 Darkside */, 0x1AD60u /* 903 the first boss */, 0x196F38u /* 904 Warthog */, 0x14D838u /* 907 launcher truck */, 0x19EA58u /* 908 Junkyard Dog */, 0x163880u /* 909 Juggernaut */, 0x11AF78u /* 911 health truck */, 0x197A14u /* 913 Road Boat */, 0x120128u /* 924 Talon */, 0x189680u /* what the trucks are made of */ };
constexpr size_t OWNS = sizeof OWN_UPDATE / sizeof *OWN_UPDATE; tm_ppu_fn s_own[OWNS];
template <size_t N> void own_update(ppu_context* ctx) { if (s_holding) { first(ctx); held(ctx); } s_own[N](ctx); drain(ctx); }
template <size_t... N> void own_updates(std::index_sequence<N...>) { ((s_own[N] = ppu_lookup_function(OWN_UPDATE[N]), s_own[N] ? ppu_register_function(OWN_UPDATE[N], own_update<N>) : (void)wrong("no update at %X", OWN_UPDATE[N])), ...); }
/* And their drawing (+0x58): the car in Mr. Slam's bucket is put there once more after it. */
constexpr uint32_t OWN_DRAW[] = { 0x133208u, 0x186178u, 0x1970F8u, 0x1B15Cu, 0x163E40u, 0x1211C0u }; constexpr size_t DRAWS = sizeof OWN_DRAW / sizeof *OWN_DRAW; tm_ppu_fn s_drawn[DRAWS];
template <size_t N> void own_draw(ppu_context* ctx) { const uint32_t v = (uint32_t)ctx->gpr[3]; s_drawn[N](ctx); drain(ctx); lift_drawn(v); }
template <size_t... N> void own_draws(std::index_sequence<N...>) { ((s_drawn[N] = ppu_lookup_function(OWN_DRAW[N]), s_drawn[N] ? ppu_register_function(OWN_DRAW[N], own_draw<N>) : (void)wrong("no drawing at %X", OWN_DRAW[N])), ...); }
void on_draw(ppu_context* ctx)      /* vehicle +0x58 */
{
    const uint32_t v = (uint32_t)ctx->gpr[3]; s_draw(ctx); drain(ctx); Special* s = find(v); if (s_skulls_on) skull_drawn(v); if (s_five_on) show_five(); if (!s) { lift_drawn(v); return; }
    if (s->storm && s->storm->of == v && s->storm->ended < 0) { Took took; V3 p = eye(*s); p.z = s->wind.floor; storm_at(*s->storm, p, s->wind.lean, dt()); about(*s->storm, s->wind, dt()); show_storms(); }      /* where the car is after its physics */
    turn(*s); lift_drawn(v); if (const auto drawn = kind_of(*s).drawn) { Game f(ctx); drawn(f, *s); }
}
void on_touch(ppu_context* ctx)       /* 0x99980, a car's body touches something, r4 the engine's event: bodies +4 and +8, the point's properties +0x18. The held car does not push the one who holds him (it drove him off at 240 ft/s); the program itself lets a point count for nothing with the same bit */
{
    if (s_grips) { const uint32_t e = (uint32_t)ctx->gpr[4]; if (in_grip(rd(e + 4), rd(e + 8))) { if (const uint32_t p = rd(e + 0x18)) vm_write8(p + 0xF, (uint8_t)(vm_read8(p + 0xF) | 8)); return; } }
    if (s_ghosts) { const uint32_t e = (uint32_t)ctx->gpr[4]; if (ghosts_touch(rd(e + 4), rd(e + 8))) { if (const uint32_t p = rd(e + 0x18)) vm_write8(p + 0xF, (uint8_t)(vm_read8(p + 0xF) | 8)); return; } }
    s_touch(ctx); drain(ctx);
}
void on_hit(ppu_context* ctx)         /* vehicle +0x14: r3 car, r4 event */
{
    if (s_ghosts && ghost((uint32_t)ctx->gpr[3])) return;
    const uint32_t v = (uint32_t)ctx->gpr[3], e = (uint32_t)ctx->gpr[4], type = vm_read16(e + 0x50), from = rd(e + 8); const bool us = ours(type); const Lines n = us ? lines() : Lines{}; const float before = rf(v + V_HEALTH);
    const float points = type == T_STAKE ? STAKE_DMG : type == T_BOTTLE ? BOTTLE_DMG : 0; uint32_t was[2] = {};
    if (points > 0 && find(from)) {
        const float p = rf(e);
        if (p > 0 && p < 1000 && std::fabs(p - points) > .01f && std::fabs(p * 3 - points) > .01f /* car 918 behind the shield of its special takes a third */) { wrong("a hit of type %02X has %g points, ours is %g; put right", type, p, points); wf(e, points); }
        tell("player %u hurts player %u: type %02X, %.1f of health %.1f, his shield stands %.2f s", player(from), player(v), type, rf(e), before, rf(v + V_SHIELD)); }
    if (type == T_BOTTLE) for (uint32_t i = 0; i < 2; i++) { const uint32_t a = RECORDS + type * RECORD + 0x74 * i + 0x24; was[i] = rd(a); wf(a, points); }      /* for this hit only: the push is worked out from the share of the record's points that arrives */
    const DkiHold ice = dki_holds(v); s_hit(ctx); drain(ctx); dki_held(ice); if (type == T_BOTTLE) for (uint32_t i = 0; i < 2; i++) wr(RECORDS + type * RECORD + 0x74 * i + 0x24, was[i]);
    if (us) { Game f(ctx, 0x500); add_up(f, n, type, lim(rf(e), 0, before)); }
    if (type == T_BOTTLE && find(from)) {      /* it broke on a car: he burns, and no fire is left on the ground (the program shows none either) */
        Pool* b = nullptr; float l = 40; for (auto& q : s_pools) if (q.from == from && q.shot > 1 && len(q.at - place(v)) < l) l = len(q.at - place(v)), b = &q; if (b) b->shot = 0;
        if (alive(v) && rf(v + 0x4D4C) <= 0) { Game f(ctx); burn(f, v, from); } }
    Special* s = find(v); if (s && s->car == TWISTER && own(v) && link(s->st) && (rf(e) >= 20 || type == 0xB || type == 0xC || type == 0x1B || type == 0x47)) { Game f(ctx); done(f, *s, DOWN); }      /* a hard hit fells her */
}
void on_told(ppu_context* ctx)        /* message 0x28: what a hit of ours did on the victim's PC */
{
    const uint32_t p = rd((uint32_t)ctx->gpr[3] + 0x6354Cu), type = vm_read8(p + 1); const float points = rf(p + 4); const bool us = ours(type); const Lines n = us ? lines() : Lines{}; if (us) name(car_of(vm_read16(p + 2) & 31u), type);
    s_told(ctx); drain(ctx); if (us) { Game f(ctx, 0x500); add_up(f, n, type, points); }
}
/* A state that this car has: another one comes from a damaged packet or a changed program only, and would be looked up behind the end of a table (c8_tick: BURST_DMG). */
bool has(const Special& s, int st) { return st == IDLE || st == ARMED || st == PAUSE || kind_of(s).has(st); }
/* ---- which car a computer driver has ----
 * The state of a car (message 0x04) has five bits for it: row 36 says 4. Whose rows are the same in there as another car's (none of the six), of those the PC that drives them tells the whole row, in a free state of message 0x5B, again and
 * again: who comes later hears it, too. Persons' cars go by messages with enough bits. */
constexpr uint32_t RECORD_OF = 0x01695380u, WANTS = 0x124u; struct Heard { uint32_t row; double at, since; uint32_t bits; } s_heard[TM_DRIVERS];
bool a_row(uint32_t row) { return row < 25u || tm_newcar_known(900u + row); }
bool two(uint32_t row) { static const auto same = [] { struct { bool is[TM_ROWS]; } t = {}; for (uint32_t a = 0; a < TM_ROWS; a++) for (uint32_t b = a % 32u; b < TM_ROWS; b += 32u) t.is[a] |= a != b && a_row(a) && a_row(b); return t; }(); return row < TM_ROWS && same.is[row]; }
void say_cars(Game& f)
{
    static double next[TM_DRIVERS]; static uint32_t was[TM_DRIVERS]; if (!net() || f.go(0x2A4CECu, { ROOM }) != 9u) return;
    for (uint32_t i = 0; i < TM_DRIVERS; i++) {
        const uint32_t v = car_of(i), row = rd(RECORD_OF + 0x200u * i + WANTS) - 900u; if (!v || !own(v) || !bot(v) || !two(row)) continue;
        if (row != was[i]) was[i] = row, next[i] = 0;
        const double t = now(); if (t < next[i] && next[i] - t < 2) continue;
        if (!f.go(0x25D2CCu, { NET, 4, 0x5B })) return;      /* this packet is full */
        const uint32_t p = rd(NET + 0x63544u); wr(p, (rd(p) & 0xFF000000u) | i << 19 | row << 6 | (uint32_t)SAYS_CAR << 1); wr(NET + 0x63544u, p + 4); next[i] = t + (next[i] == 0 ? .2 : .7); }
}
void on_message(ppu_context* ctx)     /* message 0x5B: state and victim of a car */
{
    const uint32_t n = (uint32_t)ctx->gpr[3], p = rd(n + 0x6354Cu), w = rd(p);
    if (!(w & 0x40001u) && (w >> 1 & 31u) == SAYS_CAR) {
        const uint32_t i = w >> 19 & 31u, row = w >> 6 & 0xFFFu; wr(n + 0x6354Cu, p + 4); if (vm_read8(n + 0x64414u) || i >= TM_DRIVERS || row >= TM_ROWS) return;
        s_heard[i].row = row; s_heard[i].at = now(); const uint32_t player = RECORD_OF + 0x200u * i; if (!rd(player + 0x104u) || rd(player + WANTS) == 900u + row) return;
        Game f(ctx); if (f.go(0x2B8F20u, { player })) f.go(0x2B8168u, { player, 900u + row }); return; }
    Special* s = w & 0x40001u ? nullptr : find(car_of(w >> 19 & 31u));
    if (!s) { s_message(ctx); drain(ctx); return; }
    wr(n + 0x6354Cu, p + 4); if (vm_read8(n + 0x64414u) || !alive(s->veh) || own(s->veh)) return;
    const int st = (int)(w >> 1 & 31u); const uint32_t target = w >> 6 & 0xFFFu; const Kind& k = kind_of(*s); if (k.placed && st >= PLACE_X && st <= PLACE_Z && player(s->veh) == (w >> 19 & 31u)) { s->place[st - PLACE_X] = target; return; }
    if (st == s->st && target == (s->target & 0xFFFu)) return;      /* only said again */
    if (!has(*s, st) || player(s->veh) != (w >> 19 & 31u)) { static int said; if (said++ < 4) fprintf(stderr, "[newcars] a message about the special of player %u is wrong (state %02X): ignored\n", w >> 19 & 31u, st); return; }      /* the second: a number behind the last player finds any car */
    Game f(ctx); if (k.may && !k.may(f, *s, st, target)) return;
    enter(f, *s, st, target, true);
}

/* ---- what the program's tables need, once they are filled ---- */
/* A block of damage (0x74 bytes, as in the program's records): so many points, however and however near it hits. The rest from the type the block is copied from. */
void damage(uint32_t at, uint32_t from, float points)
{
    for (uint32_t i = 0; i < 0x74; i += 4) wr(at + i, rd(from + i));
    keep(at, 2); keep(at + 4, 1); keepf(at + 8, -1); keep(at + 0xC, 0); keepf(at + 0x10, 1); keepf(at + 0x14, -1); keepf(at + 0x24, points); keep(at + 0x54, 0);
}
void look_row(const Look& k)
{
    if (k.id - LOOK_OURS >= LOOK_ROWS) { fprintf(stderr, "[newcars] particle row %X is not ours: left alone\n", k.id); return; }
    const uint32_t def = look_def(k.id), curve = look_curve(k.id), em = look_em(k.id);
    for (uint32_t i = 0; i < 0x50; i += 4) wr(def + i, rd(look_def(k.from) + i));
    for (uint32_t i = 0; i < 0x120; i += 4) wr(curve + i, rd(look_curve(k.from) + i));
    for (uint32_t i = 0; i < 0x58; i += 4) wr(em + i, rd(look_em(k.from) + i));
    wf(def + 0x30, 200); wf(def + 0x34, 5000);      /* seen from as far as the big ones */
    const float row[] = { k.life[0], k.life[1], k.rate, 0, k.angle[0], k.angle[1] }; for (uint32_t i = 0; i < 6; i++) wf(em + 8 + 4 * i, row[i]);
    const float more[] = { k.speed[0], k.speed[1], k.follows, k.start[0], k.start[1], k.size[0], k.size[1] }; for (uint32_t i = 0; i < 7; i++) wf(em + 0x24 + 4 * i, more[i]);
    wr(em, 0); wr(em + 4, (uint32_t)k.lasts); wr(em + 0x40, 0x00022200u); if (!k.lasts) wr(em + 0x4C, 0);      /* the scale goes into speed, start and size; no delay; not all at once */
    for (uint32_t i = 0; i < 8; i++) {
        if (k.drag != KEEP) wf(curve + 4 + 4 * i, k.drag); if (k.grow != KEEP) wf(curve + 0x2C + 4 * i, k.grow); if (k.lift != KEEP) wf(curve + 0x9C + 4 * i, k.lift);
        wr(curve + 0xC4 + 8 * i, k.colour[i]); vm_write8(curve + 0xC8 + 8 * i, (uint8_t)(k.glow * (8 - i) / 8)); }
}
void looks() { for (const Look& k : LOOKS) look_row(k); }
void bolt(uint32_t at, uint32_t from, float width, float sway, uint32_t glow, uint32_t core)      /* glow and core: RGB; the eight colours are the life of a strand: a glimmer, the flash, the afterglow */
{
    constexpr uint8_t A[8] = { 0x40, 0x08, 0xFF, 0xA0, 0x80, 0x80, 0x10, 0x04 }; for (uint32_t i = 0; i < 0x68; i += 4) wr(at + i, rd(from + i));
    wf(at + 0x10, .25f * sway); wf(at + 0x14, sway); wf(at + 0x2C, width); for (uint32_t i = 0; i < 8; i++) wr(at + 0x38 + 4 * i, (i == 2 || i == 5 ? core : glow) << 8 | A[i]);
}
/* The table of weapons is filled by 0x1FE380: called for every new car and once a frame, does its work when our names are not in it. */
void prepare()
{
    if (rd(RECORDS + T_STAKE * RECORD + 0x1D8) == word(STINGERS) && rd(VT)) return;
    for (uint32_t i = 0; i < 49; i++) wr(VT + 4 * i, rd(PLAIN + 4 * i));
    uint32_t n = 0; for (const auto& s : SLOT) { wr(OPD + 8 * n, FN + 4 * n); wr(OPD + 8 * n + 4, TOC); wr(VT + (uint32_t)s.slot, OPD + 8 * n); n++; }
    for (int i = 0; i < (int)(sizeof WORDS / sizeof *WORDS); i++) { uint32_t a = word(i); const char* t = WORDS[i]; do vm_write16(a, (uint16_t)(uint8_t)*t), a += 2; while (*t++); }
    looks(); bolt(BOLT, 0xCDBC20u, 1, .08f, 0x6C60FF, 0xFFFFFF); bolt(BOLT_THICK, 0xCDBCF0u, 1.8f, .12f, 0xA040FF, 0xFFD0FF); wr(BOLT_THICK + 0x60, 0xC0A0FFC0u);      /* (this one has side branches: their share of the colour) */
    bolt(BOLT_RED, 0xCDBC20u, 1.3f, .1f, 0xFF4434, 0xFFE4DC); bolt(BOLT_WHIP, 0xCDBCF0u, 2.6f, .1f, 0xFF3020, 0xFFDCD0); wr(BOLT_WHIP + 0x60, 0xFF8070C0u);
    const uint32_t st = RECORDS + T_STAKE * RECORD, bo = RECORDS + T_BOTTLE * RECORD; wr(RECORDS + T_ARC * RECORD + 0x1D8, word(STATIC_FIELD)); wr(RECORDS + T_WIND * RECORD + 0x1D8, word(TORNADO)); keep(st + 0x1D8, word(STINGERS)); keep(bo + 0x1D8, word(MOLOTOV));
    keepf(st + 0x12C, 30); keepf(st + 0x1A0, 25); wr(st + 0x110, COMET); wr(st + 0x114, 0x26); wr(st + 0x118, 0x14);      /* at full speed at once, pushes 25 mph; a comet of fire with a thin trail of smoke, sparks at the end */
    keepf(bo + 0x12C, 0); keepf(bo + 0x1A0, 5); wr(bo + 0x110, COMET); wr(bo + 0x114, 0x2C); wr(bo + 0x118, 0x14); wr(bo + 0x11C, 0xC0); wf(bo + 0x180, 1); wf(bo + 0x184, 1); wr(bo + 0x208, rd(bo + 0x208) | 1);      /* keeps the thrown speed, burns like napalm, a flame with black smoke in the air (the gas can's own two are only smoke: nobody saw it fly), leaves sparks and a pool of fire */
    damage(POINT, RECORDS + T_ARC * RECORD, 1);
    for (uint32_t t : { T_STAKE, T_BOTTLE }) {      /* the whole record, for the shots that fly (dress) */
        const uint32_t o = own_record(t), from = RECORDS + t * RECORD; for (uint32_t i = 0; i < RECORD; i += 4) wr(o + i, rd(from + i));
        for (uint32_t b : { 0u, 0x74u /* for matches of several players */ }) damage(o + b, from + b, t == T_STAKE ? STAKE_DMG : BOTTLE_DMG); keepf(o + 0x138, t == T_STAKE ? STAKE_TURN : 0); if (t == T_STAKE) wf(o + 0x190, STAKE_SIZE), wf(o + 0x194, STAKE_SIZE); }
    for (int i = 0; i < NOISES_; i++) for (uint32_t k = 0; k < 2; k++) {      /* the program looks a sound up by its name when it is played for the first time */
        const auto& n = NOISE[i]; const uint32_t q = storm_sound(i) + 0x14 * k, at = storm_sound(i) + 0x28 + 0x28 * k; if (k && !n.pair) { for (uint32_t j = 0; j < 0x14; j += 4) wr(q + j, 0); break; }
        char name[40] = {}; snprintf(name, sizeof name, "%s%s", n.name, k ? "_r" : ""); for (uint32_t j = 0; j < 40; j++) vm_write8(at + j, (uint8_t)name[j]); wr(q, 0xCFB104u); wr(q + 4, at); wr(q + 8, 0); wr(q + 12, 0); wr(q + 16, n.bank << 16); }
    /* The program has no sounds for these two types (and writes a line for every shot): the stakes sound like the drivers' small rockets, but the salvo is one bang; the bottle like the gas can. */
    for (uint32_t i = 0; i < 0xE0; i += 4) { wr(shot_sounds(T_STAKE, i), rd(shot_sounds(7, i))); wr(shot_sounds(T_BOTTLE, i), rd(shot_sounds(0xA, i))); }
    for (uint32_t t : { T_STAKE, T_BOTTLE }) wr(shot_sounds(t, 0), rd(shot_sounds(t, 0)) & ~0x1FE00u);      /* how many fly */
    for (uint32_t i = 0; i < 0x28; i += 4) wr(shot_sounds(T_BOTTLE) + i, rd(IGNITE + i)); wr(shot_sounds(T_STAKE) + 4, 0); wr(shot_sounds(T_STAKE) + 0x18, 0);
}
}   // namespace

/* The five bits of message 0x04 for a computer driver of another PC -> his car; 0: nobody has said yet which of two it is, he keeps the one he has. */
uint32_t tm_newcar_heard(uint32_t record, uint32_t bits)
{
    const uint32_t i = (record - RECORD_OF) / 0x200u; if (i >= TM_DRIVERS) return 900u + bits;
    Heard& h = s_heard[i]; const double t = now(); if (h.at > 0 && h.row % 32u == bits && t - h.at >= 0 && t - h.at < 5) return 900u + h.row;
    uint32_t only = ~0u; for (uint32_t row = TM_ROWS - 32u + bits; row < TM_ROWS; row -= 32u) if (a_row(row)) only = row;      /* the first of them */
    if (only == ~0u || !two(only)) return 900u + (only == ~0u ? bits : only);
    if (h.bits != bits + 1u || t < h.since || t - h.since > 60) { h.bits = bits + 1u; h.since = t; }
    return t - h.since < 5 ? 0 : 900u + only;
}

void tm_newcar_special_start(void)
{
    const char* log = getenv("TM_NEWCAR_LOG"); s_log = log && *log && *log != '0'; const char* drivers = tm_test_env("TM_NEWCAR_DRIVERS"); s_drivers = !drivers || *drivers != '0'; const char* ready = tm_test_env("TM_NEWCAR_READY"); s_ready = ready && *ready == '1';
    const struct { uint32_t at; tm_ppu_fn* old; void (*fn)(ppu_context*); } HOOK[] = { { 0x5F410u, &s_update, on_update }, { 0x5FB30u, &s_draw, on_draw }, { 0x1C2E50u, &s_hit, on_hit }, { 0x27AB18u, &s_told, on_told }, { 0x285084u, &s_message, on_message }, { 0x110018u, &s_object, on_object }, { 0x99980u, &s_touch, on_touch } };
    for (const auto& h : HOOK) { *h.old = ppu_lookup_function(h.at); ppu_register_function(h.at, h.fn); }      /* all reached through pointers only */
    own_updates(std::make_index_sequence<OWNS>()); own_draws(std::make_index_sequence<DRAWS>()); for (auto& g : s_grip) g.part = -1; for (double& q : s_slam_had) q = -1e9;
    uint32_t n = 0; for (const auto& s : SLOT) ppu_register_function(FN + 4 * n++, s.fn);
}
void tm_newcar_special_frame(void)      /* the start of every frame, also while the game is paused: the storms stand still, but they are there */
{
    for (const Kind& k : KINDS) if (k.frame) k.frame();
    if (s_five_after > 0) s_five_after--; show_five();
}
int tm_newcar_special_begun(void) { const int b = s_begun; s_begun = 0; return b; }      /* 1: a person at this PC has just begun the first special of an added car, 2: the alternate one; once for each */
bool tm_newcar_ghost(uint32_t v) { return s_ghosts && ghost(v); }
bool tm_newcar_attacks(const TmNewCar* c) { return c && c->entry->special >= 0 && (KINDS[c->entry->special].ready || s_ready); }
/* 0x1BF3E8: the weapons of a car that is being put into the match (r3). A new car gets everything a normal car has, as Kamikaze, then its own special in the place of his. */
void func_001BF3E8(ppu_context* ctx)
{
    const uint32_t v = (uint32_t)ctx->gpr[3]; const TmNewCar* c = tm_newcar_of(v); if (!tm_newcar_attacks(c)) { func_001BF3E8_lifted(ctx); drain(ctx); return; } prepare();
    const uint32_t k = (uint32_t)c->entry->special, type = rd(v + V_TYPE), l = v + V_SPECIAL; const float recharge = tm_is_number(c->recharge) ? c->recharge : 32.f; wr(v + V_TYPE, 915); func_001BF3E8_lifted(ctx); drain(ctx); wr(v + V_TYPE, type);
    Special* s = nullptr; for (auto& q : s_all) if (q.veh == v) s = &q; if (!s) for (auto& q : s_all) if (!q.veh || rd(q.veh + V_SPECIAL) != VT) { s = &q; break; } if (!s) { fprintf(stderr, "[newcars] no room for a special\n"); return; }
    Game f(ctx); f.virt(l, 0); f.go(0x193AC0u, { l }); f.go(0x193B00u, { l, v + 0x2Cu }, { 45, 30, KINDS[k].reach });
    wr(l + 0xE4, v + V_LIST); wr(l, VT); wr(l + 0x140, IDLE); wf(v + V_REGAIN, recharge); vm_write8(v + 0x3D04u, vm_read8(v + 0x3D04u) & ~4u);
    forget(f, v); if (KINDS[k].prepare) KINDS[k].prepare();
    *s = Special{}; s->veh = v; s->l = l; s->car = (int)k; s_grip[slot_of(*s)] = Grip{}; s_grip[slot_of(*s)].part = -1; s->again = 1; s->recharge = recharge; for (uint32_t i = 0; i < 4; i++) wr(HAND + 16 * slot_of(*s) + 4 * i, 0);
    check(); tell("player %u has the special of car %u: back in %g s; %d of our words looked at, %d wrong so far", player(v), c->type, recharge, (int)s_words.size(), s_wrong);
}
/* 0x1C6C40 (r3 victim, r4 who rams, f1 damage x 8), on the PC of the victim. */
void func_001C6C40(ppu_context* ctx)
{
    const uint32_t v = (uint32_t)ctx->gpr[3], at = (uint32_t)ctx->gpr[4]; if (s_ghosts && (ghost(v) || ghost(at))) return; const bool out = stakes_out(at); if (out) { float more = rf(at + 0x3E3Cu) > 0 ? RAM_TURBO : RAM_DMG; if (s_drivers && bot(at)) { Game f(ctx); static double last[SLOTS]; double& l = last[slot_of(*find(at))]; if (std::fabs(now() - l) < 6) more = 0; /* a computer driver's stakes add to one ram in six seconds, not to three in a row against a parked car */ else { l = now(); more *= ram_share(f, at); } } tell("player %u rams player %u: %.1f, %.1f of it by the stakes", player(at), player(v), ctx->fpr[1] / 8 + more, more); ctx->fpr[1] += 8. * more; }
    const bool jet = turbine_on(at, v); if (jet) { float more = PUSH_DMG; if (s_drivers && bot(at)) { Game f(ctx); more *= ram_share(f, at); } tell("player %u rams player %u: %.1f, %.1f of it by the turbine", player(at), player(v), ctx->fpr[1] / 8 + more, more); ctx->fpr[1] += 8. * more; }
    if (dki_iced(v)) { const uint64_t r = ctx->gpr[3]; { Game f(ctx, 0x900); dki_rammed(f, v, at); } ctx->gpr[3] = r; ctx->gpr[4] = at; } if (dki_smashed(v)) return; const DkiHold ice = dki_holds(v);      /* a popsicle bursts; a push that is too slow for it does not thaw him either */
    func_001C6C40_lifted(ctx); drain(ctx); dki_held(ice); if (jet) { Game f(ctx); turbine_hit(f, at, v); } if (!out) return;
    Game f(ctx); move(f, v, speed(v) + unit(place(v) - place(at)) * RAM_PUSH + V3{ 0, 0, RAM_LIFT }, { 0, 0, 3 }); stakes_used(f, at);
}
/* 0x26D2D4 (r4 the player who rams, r5 the victim's): the same on the PC of the attacker when the victim is driven elsewhere. */
void func_0026D2D4(ppu_context* ctx)
{
    const uint32_t at = car_of((uint32_t)ctx->gpr[4] & 31u), v = car_of((uint32_t)ctx->gpr[5] & 31u); if (s_ghosts && (ghost(v) || ghost(at))) return; func_0026D2D4_lifted(ctx); drain(ctx); if (turbine_on(at, v)) { const uint64_t r = ctx->gpr[3]; { Game f(ctx); turbine_hit(f, at, v); } ctx->gpr[3] = r; } if (!stakes_out(at)) return;
    const uint64_t r = ctx->gpr[3]; { Game f(ctx); stakes_used(f, at); } ctx->gpr[3] = r;
}

/* The name over a car (tm_look.cpp, 1382B8). How much higher than the title wants it at this place of the world.
 *   The title takes its height from the row of the car's lender (1CACB0; the computer drivers' eyes go by it, too, so it stays as it is): in the middle of Dark Tooth's truck, on Minion's turret, before Mr. Slam's cab. It belongs over the top of what one sees.
 *   A car that hangs under a skull: over the horns, not before the face. */
float tm_newcars_name_up(float x, float y, float z)
{
    constexpr float HORNS = 11; float up = 0;
    each_car([&](uint32_t v) {
        const TmNewCar* c = tm_newcar_body(v); const int who = c ? c->entry->special : -1; const float top = who == DARKTOOTH ? 21.4f : who == MINION ? mn_height(7.7f) : who == SLAM ? 8.5f : 0; if (top <= 0 || !body(v)) return;      /* ft over his place, out of the finished cars; all others are lower than the lender's row says */
        const uint32_t row = rd(v + 0x68) - 900; if (row >= 25) return; const V3 p = place(v); const float lent = rf(0xF46BD8u + 0x10u * row);
        if (lent < top && std::fabs(p.x - x) < .05f && std::fabs(p.y - y) < .05f && std::fabs(p.z + lent - z) < .05f) up = top - lent; });
    if (s_holding) for (const auto& k : s_skulls) if (k.of && k.held && k.boom < 0 && k.over > 0) { const V3 p = place(k.held); if (std::fabs(p.x - x) < .2f && std::fabs(p.y - y) < .2f && z > p.z - 2 && z < p.z + 30) up = std::max(up, (k.at.z + HORNS - z) * k.over * k.over * (3 - 2 * k.over)); }
    return up;
}

/* A game that stands still (tm_standstill.cpp, from its own thread: only looked at): which specials go on, and the last states of all of them. */
void tm_newcars_standstill(void (*say)(const char*))
{
    for (const auto& s : s_all) if (s.veh && (s.st != IDLE || s.humming)) { char b[200]; snprintf(b, sizeof b, "  special: %s, place %d, state %02X for %.2f s, at %08X; taps %d, holds %d%s", kind_of(s).says, player(s.veh), s.st, s.t, s.target, s.taps, s.ngot, s.humming ? ", humming" : ""); say(b); }
    for (const auto& q : s_wwd_fold) if (q.v) { char b[120]; snprintf(b, sizeof b, "  White Widow of place %d: arms %.2f of the way in", player(q.v), q.in); say(b); }
    for (unsigned i = s_lately_n > 16 ? s_lately_n - 16 : 0; i < s_lately_n; i++) { const Lately& q = s_lately[i & 15u]; char b[160]; snprintf(b, sizeof b, "  %.2f s ago: %s, place %d, went to state %02X", now() - q.at, q.car >= 0 && q.car < KINDS_ ? KINDS[q.car].says : "?", q.who, q.st); say(b); }
}

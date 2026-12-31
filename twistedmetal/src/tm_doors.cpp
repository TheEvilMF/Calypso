// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Doors into the game's code: functions of the program (BCUS98106 1.06) that a later car, mode or repair may want to change. post_lift.py calls ours instead of the original; here every one only leads to the original.
 * To use one: take its line out of DOORS and write void func_X(ppu_context* ctx) in your own file, with func_X_lifted(ctx) for the original. That needs no new game code: no player has to build anything again.
 * The list, and what each function gets: our notes. A line here without its twin in tools/post_lift.py (group "cars") is a function with two bodies: the linker says so.
 */
#include "ppu_recomp.h"

#define DOORS(X) \
    X(0046CCA4) /* respawn menu: may this car stay */ \
    X(004534CC) /* game room: a car is taken */ \
    X(004BEE88) /* respawn page: the same */ \
    X(003D9C88) /* menu cars: every car is hidden or shown */ \
    X(003D8C08) /* menu cars: a driver takes another pose */ \
    X(003B6900) /* menu cars: class of an object */ \
    X(004CD938) /* menu cars: the objects of a world that was loaded */ \
    X(00272688) /* message 04 is read */ \
    X(00260150) /* message 04 is written */ \
    X(003D4F70) /* menu cars: an object of the menu world is one */ \
    X(000CA7F0) /* a job for the paint mixer */ \
    X(000CA928) /* the paint mixer works, in the menus */ \
    X(000CB110) /* the same, in a match */ \
    X(00274DC0) /* a message about a car */ \
    X(0027AFD8) /* the same */ \
    X(003D92D8) /* menu cars: which one is shown */ \
    X(003D96BC) /* menu cars: the driver and his side arm */ \
    X(005E19D4) /* a picture of a movie by its number */ \
    X(005E1CA8) /* a movie clip goes to a picture */ \
    X(005E2134) /* the same */ \
    X(00065818) /* own weapons */ \
    X(00067DC0) /* the same */ \
    X(001D48C8) /* the same */ \
    X(0052C080) /* a computer driver uses his special */ \
    X(00606AF0) /* a world is loaded: whose cars */ \
    X(00610130) /* sounds of a car */ \
    X(000945E0) /* handling */ \
    X(00061FF0) /* camera */ \
    X(002696D0) /* messages of the online match by car */ \
    X(00227B60) /* statistics by car */ \
    X(00054A98) /* the same */ \
    X(002C766C) /* an online computer driver gets a car and a name */ \
    X(002B258C) /* match rules: a car for a mode */ \
    X(0026D980) /* message 46, a kill: written */ \
    X(002800F8) /* the same: read */ \
    X(00545E9C) /* start places: big car or not, by the number */ \
    X(00218574) /* places in the race, by the number */ \
    X(00153F50) /* the last opponents, by the number */ \
    X(001D6C10) /* own weapons, turret, trailer */ \
    X(00332BA8) /* the same */ \
    X(00329300) /* the same */ \
    X(0032AE8C) /* the same */ \
    X(0015FD50) /* the same */ \
    X(001BE330) /* the same */ \
    X(00109964) /* the same */ \
    X(00065D30) /* the same */ \
    X(00065D9C) /* the same */ \
    X(001D2E60) /* the same */ \
    X(001F69D0) /* the same */ \
    X(001FDF98) /* the same */ \
    X(001D2A04) /* the same */ \
    X(001B36F0) /* paint pictures that are kept, by the number */ \
    X(001B4628) /* the same */ \
    X(001B4BE8) /* the same */

#define DOOR(a) void func_##a##_lifted(ppu_context* ctx); void func_##a(ppu_context* ctx) { func_##a##_lifted(ctx); }
DOORS(DOOR)

/* Two places inside the reader of message 04 (tools/post_lift.py, group "cars"). The message says only 5 bits of a car: its row modulo 32. */
uint32_t tm_newcar_heard(uint32_t record, uint32_t bits);
void tm_newcars_row_said(ppu_context* ctx) { if ((uint32_t)ctx->gpr[4] >= 900u && (uint32_t)ctx->gpr[4] < 2000u) ctx->gpr[3] &= 31u; }      /* r3 = what the sender says + 900 - the player's number (r4): 0 = it is the car we know. A driver nobody has heard of yet has the number -1: modulo 32 that is Twister's row, he would never get his car */
void tm_newcars_bot_row(ppu_context* ctx) { const uint32_t p = (uint32_t)ctx->gpr[3], is = tm_newcar_heard(p, (uint32_t)ctx->gpr[4] - 900u & 31u); ctx->gpr[4] = is ? is : vm_read32(p + 0x124u); }      /* r3 a computer driver's player, r4 = 900 + 0..31: the number he gets. Two cars with the same 5 bits: he keeps what he has until his PC has said which (message 0x5B, tm_newcars_special.cpp) */

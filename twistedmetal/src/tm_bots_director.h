// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Who tells the computer drivers of an online match what to do (tm_bots_director.cpp). BCUS98106 1.06. All on the game's thread, only on the PC that drives them. */
#include <cstdint>
#include "ppu_recomp.h"
void tm_bots_direct(ppu_context* ctx, uint32_t ai);      /* before a computer driver thinks (0x005129C0, tm_bots.cpp) */
void tm_bots_thought(uint32_t ai);                       /* after it */
bool tm_bots_ring();                                     /* ELECTRIC CAGE: there is an area now */
bool tm_bots_drives_in(uint32_t ai);                     /* ELECTRIC CAGE: he is outside and on his way into the area. false: he fights inside, by the same orders as in every other match */
/* How well they do it (tm_bots_head.cpp): flight, health, aim, driving, bots against bots. */
struct TmBot { uint32_t ai, v; int place; };
void tm_bots_head_before(ppu_context* ctx, uint32_t ai);  /* right around the thought */
void tm_bots_head_after(ppu_context* ctx, uint32_t ai);
void tm_bots_head_frame(ppu_context* ctx, const TmBot* bot, int n, float dt, int people);      /* once a frame, behind the orders */
int  tm_bots_head_hunters(int people, int bots);         /* so many after one person */
bool tm_bots_head_feud(int place);                       /* he is after another bot: no attacker of a person, and not to be sent gathering */
bool tm_bots_head_heals(int place);                      /* he fetches health: nobody sends him anywhere */
int  tm_bots_by_road(const TmBot& b, const float (*place)[4], int n, uint32_t not_by, float* most, uint32_t* by);
bool tm_bots_go(ppu_context* ctx, const TmBot& b, uint32_t point);
void tm_bots_head_taken(int place);                      /* tm_bots_director.cpp has another prey for him */
void tm_bots_head_new(), tm_bots_head_rest(), tm_bots_head_log();      /* another match | not ours: his orders are the title's | the line of TM_BOTS_LOG */

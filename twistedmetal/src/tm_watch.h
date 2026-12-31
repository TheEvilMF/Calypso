// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Who only watches a match (side packets 'W', np_vlan.h). On the bench: a person with a driver's place whose car is not on the map; on the title's seat 16: without a place. tm_watch.cpp; tm_watch*.cpp are sources by themselves. */
#include <cstdint>
#include "ppu_recomp.h"
bool     tm_watching(void);                                    /* this PC watches: in a room, bit 0x80 of the first player */
bool     tm_watch_view(void);                                  /* ... and the match runs and his own car is not on the map: only then cameras and pictures of ours exist. Also while the end of the match is said */
bool     tm_watch_bare(void);                                  /* his screen in a match, from its first to its last picture: no HUD of a player on it */
int      tm_watch_alone(void);                                 /* only bots drive, and somebody watches them: his place, -1. For "is the match over" he stands for a player (tm_bots.cpp), or it ends after ten seconds */
void     tm_watch_bots_cage(ppu_context* ctx, uint32_t ai);     /* the same moment, in ELECTRIC CAGE: whom he is after, with or without people. tm_watch_bots.cpp */
void     tm_watch_bots(ppu_context* ctx, uint32_t ai);          /* before a computer driver thinks (tm_bots.cpp, 0x005129C0): where only bots drive and somebody watches they hunt each other. tm_watch_bots.cpp */
bool     tm_watches(uint32_t place);                           /* does this place watch (0 to TM_DRIVERS) */
bool     tm_watches_pc(uint32_t number);                       /* ... the PC with this number (0 to TM_DRIVERS), also one without a place */
uint32_t tm_watchers(uint8_t number[4]);                       /* who sits on seat 16: numbers of their PCs */
uint32_t tm_watch_words(uint32_t id);                          /* the title asks for text `id` of the set "trans" (0x0035AE68, tm_newcars_menu.cpp): who watches gets TEAM 2 WINS! for OPPOSING TEAM WINS!. tm_watch_words.cpp */
void     tm_watch_words_hook(void);
void     tm_watch_hook(void);                                  /* tm_lobby_hook */
void     tm_watch_frame(ppu_context* ctx);                     /* once a frame of the title, beside tm_newcars_frame (hle_extra.cpp) */
void     tm_watch_camera(ppu_context* ctx);                    /* tm_look.cpp, 0x0004A78C */
/* choosing it */
void     tm_watch_ask(bool on);                                /* before EVERY try to join: he wants to watch. An old wish never stays, with it the title asks for seat 16 */
int      tm_watch_seats(uint32_t game);                        /* free seats for watchers of a game in the list (its +0x1CA), 0: none */
uint8_t  tm_watch_room(void);                                  /* what our own room says about them (R_WATCH): 0, or 0x80 and how many are free */
void     tm_watch_buttons(ppu_context* ctx, uint32_t page);    /* the page on top, before the title looks at its buttons: triangle in the room */
void     tm_watch_page(ppu_context* ctx, uint32_t page);       /* the page GAME ROOM, once a frame, after the title's: its foot, WATCHING in the list of people */
bool     tm_watch_swallow(ppu_context* ctx);                   /* message 0x14, a player's name (tm_name.cpp has the hook): true: the title does not get it */

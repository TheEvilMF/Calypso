// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* A player's name: chosen once in the game, kept by the server for his PC, and true wherever it is shown. tm_name.cpp. */
#include <cstdint>
#include "ppu_recomp.h"
void        tm_name_key(void);                                       /* hle_extra.cpp, before anything asks np_vlan_on(): the PC's own key (np_pcid.h, print 4) */
void        tm_name_hook(void);                                      /* tm_lobby_hook */
void        tm_name_frame(ppu_context* ctx, uint32_t type);          /* tm_online_frame, behind lost_players: the server's answers */
void        tm_name_check(ppu_context* ctx);                         /* 0x00295EB0 (player r3, name r4), before everything else there: may put another text into r4 */
/* in the list of games: he needs a name before he can play with others */
void        tm_name_lobby_open(ppu_context* ctx, uint32_t page);     /* it opens */
bool        tm_name_lobby(ppu_context* ctx, uint32_t page);          /* once a frame, after the title's. true: he has to choose first */
const char* tm_name_line(void);                                      /* the line of the empty list; nullptr: nothing to say */
bool        tm_name_needed(void);                                    /* JOIN: he has none, and is told so. true: he does not join */
bool        tm_name_page_up(void);                                   /* our page for it is up: other notices wait */

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* What tm_online.cpp knows and does for the other parts of online play. Everything here on the thread of tm_online_frame. */
#include <cstdint>
#include "ppu_recomp.h"
bool tm_net_host(uint8_t ip[4]);                       /* the host of our room now; false: nobody */
bool tm_net_own();                                     /* it is this player */
uint32_t tm_net_name(uint32_t client, char out[24]);     /* what the first player of the PC with this number is called: how many bytes, 0: not known yet */
bool tm_net_end(const uint8_t ip[4]);                  /* the library's connection to him ends with its next update, as if he had been silent too long. false: there is none */
bool leave_room(ppu_context* ctx, const char* why);    /* out of the room, back to the list of games, by the title's own way; why: for the log. false: neither the room's page nor RESULTS is up yet, ask again */
bool tm_ban_notice();                                  /* the server keeps this player out, and he is told so */
void tm_online_visit();                                /* a page of online play is open: say what stands in the way of it */

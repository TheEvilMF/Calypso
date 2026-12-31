// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Joining a room: what the title's library waits for, and one after the other at the host (side packets 'J', np_vlan.h). tm_join.cpp. */
#include <cstdint>
#include "ppu_recomp.h"
void     tm_join_hook(void);                                               /* tm_lobby_hook: the library's functions */
void     tm_join_frame(ppu_context* ctx, uint32_t type);                   /* tm_online_frame, behind the door: the line at the host */
bool     tm_join_box(ppu_context* ctx, uint32_t page, uint32_t step);      /* the box "Joining ...", once a frame, before the title's: true: it waits, the title does not get this frame */
void     tm_join_log(uint32_t was, uint32_t page);                         /* the same, after the title's; was: the step before it */
bool     tm_join_newcomer(uint32_t connection);                            /* we are the host, and he has no place in the room yet. 0x00740238 and lost_players() both ask, on two threads and with tm_online.cpp's lock */
uint32_t tm_join_silence(uint32_t connection);                             /* how many ms a connection of the library may be silent: the one place that knows. The same threads */

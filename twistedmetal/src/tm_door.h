// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The door of a room: its password, and whom the host has thrown out (side packets 'D', np_vlan.h; the server's part: np_vlan_kick). tm_door.cpp. */
#include <cstdint>
#include "ppu_recomp.h"
void tm_door_hook(void);                                               /* tm_lobby_hook */
void tm_door_frame(ppu_context* ctx, uint32_t type);                   /* tm_online_frame, right behind who_hosts: tm_net_host and tm_net_own say who the host is */
void tm_door_lobby(ppu_context* ctx, uint32_t page);                   /* the list of games, once a frame, after the title's and behind the names' */
bool tm_door_join(ppu_context* ctx, uint32_t page, uint32_t game);     /* JOIN on this game (address +0xA0, locked +0x54). true: the door asks first, the title does not join yet */
bool tm_door_locked(void);                                             /* our room has a password: what the list says about it (R_LOCKED) */
void tm_door_buttons(ppu_context* ctx, uint32_t page);                 /* any page on top, right before the title takes its buttons: the row PASSWORD and the page KICK PLAYER of a room can be chosen */
int  tm_door_says(uint32_t ip);                                          /* the line in front of our room asks about this address (10.77.x.y as one number): 0 he may come, and stays let in for a minute from now on, 1 he was thrown out, 2 he has not been let in */
void tm_door_kick(const uint8_t ip[4]);                                /* we are the host: out with him, and he does not come back */
void tm_door_pause(ppu_context* ctx, uint32_t page);                   /* the pause page of a match online, once a frame, after the title's (0x00467988, tm_hud.cpp) */

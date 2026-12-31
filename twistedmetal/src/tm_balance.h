// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The title's tuning numbers: tm_balance.cpp. */
#include <cstdint>
enum { TM_BALANCE_SHIPPED = 1, TM_BALANCE_OFFICIAL = 2 };
void  tm_balance_frame(uint32_t type, bool host);                        /* once a frame (tm_online_frame, behind who_hosts); type: 1 online, 0 offline */
void  tm_balance_match(void);                                            /* each frame of a match */
int   tm_balance_room(void);                                             /* the set of the room this player is in; 0: in none, or not known yet */
void  tm_balance_host(int set);                                          /* the host's choice in the room's SETTINGS; counts while nobody plays */
void  tm_balance_row(const char* v);                                     /* the row in PC SETTINGS: "console", "official", "shipped"; from the next match on */
float tm_balance_own(const char* name, float own, bool whole);           /* a number of our own cars, or a mod's for it */

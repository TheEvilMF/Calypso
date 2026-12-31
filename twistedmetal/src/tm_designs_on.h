// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The new paint shop in the game (tm_designs*.cpp, rsx_livery.c: players' own paint jobs, their own and the others' online). On; TM_DESIGNS=0 turns all of it off: every hook lets the game do its own.
 * What asks: tm_online_frame, the pause menu of an online match, the row on the page GAME, every hook. */
#include <cstdlib>
inline bool tm_designs_on() { static const bool on = [] { const char* e = getenv("TM_DESIGNS"); return e && *e ? *e != '0' : true; }(); return on; }

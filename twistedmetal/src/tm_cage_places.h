// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* ELECTRIC CAGE online, starts and returns (tm_cage_places.cpp): 18 places for each area, always those of the area that stands. */
#include <cstdint>
struct ppu_context;
void tm_cage_places_hook();                              /* once, before a level is loaded */
void tm_cage_places_tick(ppu_context* ctx);              /* once a picture of a cage's match, when the area is known */
uint32_t tm_cage_places_point(uint32_t k);               /* the driving point (0x017E73A0) of place k, 0 to 17, of the area that stands; 0: no area */
bool tm_cage_seen(float x, float y, float z);            /* a person who drives is near this point or looks at it */
bool tm_cage_places_put(ppu_context* ctx, uint32_t place);      /* this driver's car goes to a free place of the area, now, a bot's to one no person looks at, if there is one. false: no area, no car, or a helicopter */

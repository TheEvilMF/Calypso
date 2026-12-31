// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* ELECTRIC CAGE online: Death Match with the title's jumping electric wall (our notes). BCUS98106 1.06. All of it is called on the game's thread, only tm_cage_on() from anywhere.
 * tm_cage.cpp: the ring, its clocks, the loss of health, the voices, the wall. tm_cage_page.cpp: the room page and the bots. tm_cage_words.cpp: the list and the words. tm_cage_places.cpp: starts and returns. */
#include <cstdint>

bool tm_cage_on();                  /* the type of the room we are in, or of the one that is being set up, is ELECTRIC CAGE. Never reads bit 3 of u8[016519EC]: that bit is off for a moment in every picture */
void tm_cage_set(bool on);          /* the host's page, a room that was entered, another type chosen: writes the bit, too. The guest's side follows the room's rules by itself (tm_cage.cpp looks at the bit) */
bool tm_cage_map(uint32_t level);   /* the maps that have areas: 4 Metro Square, 7 Thrills and Spills Park, only whole (map variation u8[01651A0E] = 0: whoever sets the room up sees to that) */
/* The area that stands now: 0..9 on Metro, 0..7 on Thrills. -1: no cage in this match, or this PC joined late and has heard no clock yet (then: no wall, no loss, nobody is placed by an area).
 * From the loading of the level on it is 0 for everybody who begins with the match, before the first picture, too. box: x0 x1 y0 y1 in feet; left: seconds until it moves. Both may be null. */
int tm_cage_zone(float box[4], float* left);
int tm_cage_next();                 /* the area after this one; -1 as above. NEVER shown to a player, and nobody returns there before the ring moves */

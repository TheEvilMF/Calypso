// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
#include <cstdint>
struct ppu_context;
/* The beat of Thumper's Sound Wave (tm_newcars_beat.cpp): a sound of our own, mixed in beside the title's. All of these from the title's thread. */
void tm_beat_start(uint32_t vehicle, const float at[3]);        /* the first wave leaves: on every PC */
void tm_beat_frame(uint32_t vehicle, const float at[3]);        /* where the car is now */
void tm_beat_time(float d);                                     /* once a frame, d as the title counts it: 0 in its pause */

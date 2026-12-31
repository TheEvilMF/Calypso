// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The title's own falling snow with WEATHER SNOW on every map (tm_sky.h). Owner: the builder of "snow everywhere". 12-29: the door stands, nothing is done yet.
 * The title: 0x005AA208(most, least, period), READ d_0021.c:472; off: 0x005AA1B0. It starts it itself on level 4. */
#include "tm_guest.h"
#include "tm_sky.h"
void tm_sky_flakes_behind(ppu_context*, uint32_t, const rsx_weather&) {}

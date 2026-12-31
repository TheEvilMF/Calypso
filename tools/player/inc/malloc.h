// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped. */
#pragma once
#include <stdlib.h>
void* _aligned_malloc(size_t, size_t); void _aligned_free(void*);

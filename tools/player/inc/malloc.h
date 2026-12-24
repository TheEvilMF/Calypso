/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped. */
#pragma once
#include <stdlib.h>
void* _aligned_malloc(size_t, size_t); void _aligned_free(void*);

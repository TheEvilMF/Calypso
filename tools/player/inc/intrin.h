/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped. */
#pragma once
/* clang's own intrin.h does the work and only asks for Microsoft's, too */
void _ReadWriteBarrier(void);
#include <stdlib.h>

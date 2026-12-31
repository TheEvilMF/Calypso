// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* How long something has gone on, counted in what this program has seen of it and not by the clock on the wall: while the title loads or the PC is busy no frame comes, and the others' words lie there unread.
 * Whoever uses the clock gives somebody up in the first frame after it, for a time in which nobody looked. One look counts for 100 ms at most. tests/join. */
#include <algorithm>
#include <cstdint>
struct TmPatience {
    int64_t at = 0, sum = 0;
    void    begin(int64_t t) { at = t; sum = 0; }                                                                   /* it is all right now */
    int64_t look(int64_t t) { if (at) sum += std::clamp<int64_t>(t - at, 0, 100); at = t; return sum; }      /* once a frame, or once every 100 ms: so many ms since then */
};

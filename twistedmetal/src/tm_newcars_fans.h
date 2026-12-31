// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Fans that turn (White Widow's cooling pack; a tool of ours, notes our notes).
 * In her files every rotor hangs on a matrix of its own (node type 0xE) with a mark: 4331 the left fan, 4332 the right one, and 0x5746 on the car, 0x5747 on the wreck, 0x5748 on the block that flies off. Each car of a match, and each place of the
 * menus, has its file for itself in the memory, and the program works out the places of all parts anew for every picture. So it is enough to turn the matrix. No joint, no clip, nothing is sent. A file without such marks (an older one) stays as it is. */
#include <cmath>
#include <algorithm>
#include "tm_newcars.h"
struct TmFans {
    struct One { uint32_t at; bool right; float m[12]; } one[8]; int n = 0; float turn[2] = { 0, .31f } /* where they stand, in turns: left, right */, rate = 0 /* turns a second */;
    static bool is(uint32_t a) { const uint32_t w = vm_read32(a + 4u); return vm_read32(a) == 0x0E010000u && (w >> 16 == 4331u || w >> 16 == 4332u) && (w & 0xFFFFu) - 0x5746u < 3u; }
    int find(uint32_t lo, uint32_t hi)      /* the file lies from lo to hi */
    {
        n = 0; for (uint32_t a = (lo + 3u) & ~3u; a + 0x38u <= hi && n < 8; a += 4) if (vm_read8(a) == 0x0Eu && is(a)) { One& o = one[n++]; o.at = a; o.right = vm_read16(a + 4u) == 4332u; for (uint32_t i = 0; i < 12; i++) o.m[i] = tm_float(a + 8u + 4u * i); }
        return n;
    }
    bool there() const { for (int i = 0; i < n; i++) if (!is(one[i].at)) return false; return n > 0; }
    /* The two go against each other, as such pairs do, so that the one takes away the other's twist; the right one's blades are the mirror picture. The front edge of a blade lies inside, so both throw the air out behind her. Two motors are never quite alike: .97. */
    void go(float d)
    {
        const float step = std::fmin(rate * d, .45f / 9);      /* a hitch, or a PC that falls from 120 pictures to 40: a step of half a gap and more would look like standing or turning back */
        turn[0] += step; turn[1] += .97f * step; for (float& t : turn) t -= std::floor(t);
        for (int i = 0; i < n; i++) {
            const One& o = one[i]; const float a = 6.2831853f * (o.right ? -turn[1] : turn[0]), c = std::cos(a), s = std::sin(a);
            for (uint32_t k = 0; k < 3; k++) tm_float(o.at + 8u + 4u * k, c * o.m[k] + s * o.m[6 + k]), tm_float(o.at + 8u + 24u + 4u * k, c * o.m[6 + k] - s * o.m[k]); }
    }
    /* Nine blades: from one picture to the next never more than .4 of the gap between two, or they seem to stand or to run backwards (as the wheels in the menus, tm_newcars_show.cpp). pictures: a second, as they are seen. */
    static float most(float pictures) { return std::min(4.6f, .4f * pictures / 9); }
};

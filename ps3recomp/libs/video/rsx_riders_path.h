// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_riders_path.h: the way each of the four horsemen rides from the barrel to him he is shot at. For the rules (the game's side) and for the picture's tests alike; nothing but arithmetic.
 * Conquest swings out to the left, War to the right, Famine to the left, Death rides straight down the middle: so the one who shoots and the one who is hit see horse and rider slantwise, and none
 * hides the end of the one before him. They leave slowly (130 ft/s) and get faster and faster; they arrive when a shell of `speed` ft/s would.
 *   rsx_rider_lands(from, to, speed)                     seconds from the shot to the hit
 *   rsx_rider_way(which, s, from, to, at, way, up)       s 0..1 = rsx_rider_share(age / lands): where he is (on the straight line's height: put him on the ground there), where he is heading, how he leans
 * `to` may move while he rides (he follows a little): call it with the newest one each time; at s = 1 he is exactly there. */
#ifndef RSX_RIDERS_PATH_H
#define RSX_RIDERS_PATH_H
#include <math.h>
static float rsx_rider_lands(const float from[3], const float to[3], float speed) { const float x = to[0] - from[0], y = to[1] - from[1], z = to[2] - from[2], l = sqrtf(x * x + y * y + z * z); return l > 1 ? l / speed : 1 / speed; }
static float rsx_rider_share(float u) { return u <= 0 ? 0 : u >= 1 ? 1 : u * (.565f + .435f * u); }
static void rsx_rider_way(int which, float s, const float from[3], const float to[3], float at[3], float way[3], float up[3])
{
    static const float side[4] = { -1, 1, -1, 0 }; float d[3]; for (int i = 0; i < 3; i++) d[i] = to[i] - from[i]; const float l = sqrtf(d[0] * d[0] + d[1] * d[1]) + 1e-3f, r[2] = { d[1] / l, -d[0] / l };
    const float wide = (l * .15f < 17 ? l * .15f : 17.f) * side[which & 3], q = 1 - s, f = 6.75f * s * q * q, g = 6.75f * q * (1 - 3 * s), h = 6.75f * (6 * s - 4) / 27.f;      /* how far beside the line, how steeply away from it, how hard he turns */
    for (int i = 0; i < 3; i++) at[i] = from[i] + d[i] * s + (i < 2 ? r[i] * wide * f : 0); for (int i = 0; i < 3; i++) way[i] = d[i] + (i < 2 ? r[i] * (wide * g * 1.7f + (which == 3 ? .27f * l * (1 - s * s) : .24f * l * side[which & 3] * (s < .55f ? (1 - s / .55f) * (1 - s / .55f) * (1 + 2 * s / .55f) : 0))) : 0);      /* his body stands more across than his way goes: one sees his flank */ { const float n = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]) + 1e-3f; for (int i = 0; i < 3; i++) way[i] /= n; }
    const float lean = .40f * h * side[which & 3] * (l < 60 ? l / 60 : 1.f), c = cosf(lean), e = sinf(lean); up[0] = r[0] * e; up[1] = r[1] * e; up[2] = c;      /* into the turn; on a slope add this to the way up from the ground */
}
#endif

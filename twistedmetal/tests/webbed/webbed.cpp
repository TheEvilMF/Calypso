// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* White Widow's loops, without the game: webbed.py cuts them out of tm_newcars_widow.inc. Prints them for Minion, and compares all other boxes with the loops as they were until 12-30. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
struct V3 { float x = 0, y = 0, z = 0; }; struct Hull { V3 half, mid; }; enum { MINION = 5 };
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; } float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
struct rsx_five { int strands; }; struct Entry { int special; }; struct TmNewCar { const Entry* entry; }; static bool s_minion; static Hull s_hull; const TmNewCar* tm_newcar_body(uint32_t) { static const Entry e{ MINION }; static const TmNewCar c{ &e }; return s_minion ? &c : nullptr; }
Hull hull(uint32_t) { return s_hull; } V3 out_there(uint32_t, V3 p) { return p; } float dice(uint32_t s, int i) { uint32_t h = s * 2654435761u ^ (uint32_t)i * 2246822519u; h ^= h >> 15; h *= 3266489917u; h ^= h >> 13; return (float)(h & 0xFFFFFFu) / 16777216.f; }
struct Line { V3 a, b; float sag, thick, tight, torn, age; uint32_t seed; float glow; }; static Line s_line[64]; static int s_lines;
Line* wwd_line(rsx_five&, V3 a, V3 b, float sag, float thick, float tight, float torn, float age, uint32_t seed, float glow = 0) { s_line[s_lines] = { a, b, sag, thick, tight, torn, age, seed, glow }; return &s_line[s_lines++]; }
#include "webbed_now.h"
void old_wraps(rsx_five& o, uint32_t v, float how, float torn, float tight, float age, uint32_t seed, float thick, float glow, int loops)
{
    const Hull h = hull(v); const V3 e = h.half; for (int i = 0; i < 3 * loops; i++) {
        const float x = how * (float)(3 * loops) - (float)i; if (x <= 0) return; const int loop = i / 3, part = i % 3; const float y = e.y * (-.5f + .38f * (float)loop), lean = e.y * (.32f * dice(seed, loop) - .16f), s = loop & 1 ? -1.f : 1.f;
        const V3 q[4] = { { -s * e.x * 1.04f, y - lean, -.75f * e.z }, { -s * e.x * .86f, y - .4f * lean, .92f * e.z }, { s * e.x * .86f, y + .4f * lean, .92f * e.z }, { s * e.x * 1.04f, y + lean, -.75f * e.z } }; const V3 a = q[part], b = a + (q[part + 1] - a) * lim(x, 0, 1);
        if (!wwd_line(o, out_there(v, h.mid + a), out_there(v, h.mid + b), part == 1 ? -.35f : 0, thick, tight, torn, age, seed + 31u * (uint32_t)i, glow)) return; }
}
int main()
{
    rsx_five o{}; int n = 0, bad = 0; static Line was[64];
    for (uint32_t k = 0; k < 20000; k++) { const auto r = [&](int i, float a, float b) { return a + (b - a) * dice(k + 7, 900 + i); }; s_hull = { { r(0, 3, 7.5f), r(1, 4, 21), r(2, 1, 8) }, { 0, r(3, -2, 2), r(4, -1, 6) } }; const float how = r(5, -.1f, 1.3f); const int loops = 2 + (k & 1);
        s_lines = 0; old_wraps(o, 1, how, .2f, .5f, 3, k, .4f, .1f, loops); const int m = s_lines; std::copy(s_line, s_line + m, was); s_lines = 0; wwd_wraps(o, 1, how, .2f, .5f, 3, k, .4f, .1f, loops); n++; bool same = m == s_lines; for (int i = 0; same && i < m; i++) { const float *a = (const float*)&was[i], *b = (const float*)&s_line[i]; for (size_t j = 0; j < sizeof(Line) / 4; j++) same &= a[j] == b[j]; } bad += !same; }
    fprintf(stderr, "all other cars: %d boxes, %d loops not as before, to the bit\n", n, bad);
    s_minion = true; constexpr float low = mn_height(-2.2f), top = mn_height(5.9f); s_hull = { { 4.85f * MINION_BIG, 11.1f * MINION_BIG, .5f * (top - low) }, { 0, .9f * MINION_BIG, .5f * (top + low) } };
    for (uint32_t k = 1; k <= 400; k++) { s_lines = 0; wwd_wraps(o, 1, 1, 0, .5f, 3, k, .4f, 0, 3); for (int i = 0; i < s_lines; i++) printf("L %u %d %f %f %f %f %f %f %f\n", k, i, s_line[i].a.x, s_line[i].a.y, s_line[i].a.z, s_line[i].b.x, s_line[i].b.y, s_line[i].b.z, s_line[i].sag); for (int i = 0; i < 24; i++) { const V3 p = wwd_spot(1, k, i); printf("P %f %f %f\n", p.x, p.y, p.z); } }
    s_lines = 0; wwd_wraps(o, 1, .5f, 0, .5f, 3, 1, .4f, 0, 3); fprintf(stderr, "Minion: half of them there: %d pieces of 15\n", s_lines); return bad != 0;
}

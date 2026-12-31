// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* upm_world (rsx_upscale_motion.c): which of our numbers in the picture are the world's: those that stand for nothing of the title's, whatever they do. A camera drives and turns past 40 copies of one curb (one is hit and
 * slides away, one turns on its place), over a road drawn with the world's own origin, half a mile away; before it goes a car of the title's (number 5) with a wheel that spins and has a number of ours.
 *   clang -O2 -mavx2 -mfma tests/test_upscale_still.c libs/video/rsx_upscale_motion.c -o still && still */
#include "../libs/video/rsx_upscale_motion.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static void mul(double o[4][4], const double a[4][4], const double b[4][4]) { double r[4][4]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { r[i][j] = 0; for (int k = 0; k < 4; k++) r[i][j] += a[i][k] * b[k][j]; } memcpy(o, r, sizeof r); }
static void camera(double o[4][4], double x, double y, double turn)
{
    const double c = cos(turn), s = sin(turn), n = 1, f = 25000, t = 1.2; const double v[4][4] = { { c, 0, s, 0 }, { -s, 0, c, 0 }, { 0, 1, 0, 0 }, { -(x * c - y * s), -7, -(x * s + y * c), 1 } };      /* z up, y forward at 0 */
    const double p[4][4] = { { t, 0, 0, 0 }, { 0, t * 1.8, 0, 0 }, { 0, 0, (f + n) / (f - n), 1 }, { 0, 0, -2 * f * n / (f - n), 0 } }; mul(o, v, p);
}
int main(void)
{
    upm_state* s = upm_make(); static upm_motion mo; static upm_table t; upm_count c; double last[4][4][4]; int wrong = 0, ours = 0, saved = 0, moved = 0;
    for (int fr = 0; fr < 400; fr++) {
        double cam[4][4]; camera(cam, 2 * sin(fr * .01), fr * 1.4, .5 * sin(fr * .05)); for (int i = 0; i < 16; i++) cam[i >> 2][i & 3] = (float)cam[i >> 2][i & 3];
        memset(&t, 0, sizeof t); for (int n = 0; n < UPM_NUMBERS; n++) for (int i = 0; i < 4; i++) t.delta[n][i][i] = 1; t.views = 1; memcpy(t.v[0].now, cam, sizeof cam); upm_inverse(t.v[0].inv, (const double (*)[4])cam); if (!fr) memcpy(last[0], cam, sizeof cam);
        upm_begin(s, 1); int no[42]; char what[42];
        for (int k = 0; k < 42; k++) {
            double w[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { k & 1 ? 20 : -20, 40 + k * 15, 0, 1 } }; what[k] = 0; no[k] = -1;
            if (k == 40) { if (fr / 7 % 3 == 2) continue; w[3][0] = 1270; w[3][1] = -1175; }                                 /* the road: there and away */
            if (k == 41) { const double a = fr * .7; w[0][0] = w[2][2] = cos(a); w[0][2] = sin(a); w[2][0] = -sin(a); w[3][0] = 2 * sin(fr * .01) - 30 * sin(.5 * sin(fr * .05)); w[3][1] = fr * 1.4 + 30; what[k] = 1; }      /* the wheel */
            if (k == 13 && fr > 100) w[3][0] += (fr - 100) * 1.5;                                          /* it was hit */
            if (k == 14 && fr > 60) { const double a = fr * .1; w[0][0] = w[1][1] = cos(a); w[0][1] = sin(a); w[1][0] = -sin(a); }      /* it turns */
            double m[4][4]; mul(m, w, cam); if (k < 40 && (m[3][3] < 2 || fabs(m[3][0]) > m[3][3] * 1.1)) { continue; }                  /* not in view: not drawn */
            uint32_t b[16]; for (int i = 0; i < 16; i++) { const float f = (float)m[i >> 2][i & 3]; memcpy(&b[i], &f, 4); } no[k] = (int)upm_note(s, k < 40 ? 0x1234567 : 0x7654321 + (uint64_t)k * 77777, 0, k == 41 ? 5 : 0, b); if (no[k] == (k == 41 ? 5 : 0)) no[k] = -1;
        }
        uint32_t still[4]; upm_world(s, still);
        for (int k = 0; k < 42; k++) { if (no[k] <= 0) continue; const int up = still[no[k] >> 5] >> (no[k] & 31) & 1; ours++; saved += !what[k]; moved += what[k]; if (up == what[k]) { wrong++; if (wrong < 12) printf("frame %d copy %d (%s): number %d is taken for %s\n", fr, k, what[k] ? "a car's" : "the world's", no[k], up ? "the world" : "a thing"); } }
        const float hw[4] = { 1280 }, hh[4] = { 704 }; upm_solve(s, &mo, &t, (const double (*)[4][4])last, 0, 16, hw, hh, &c); memcpy(last[0], cam, sizeof cam);
    }
    printf("%d numbers of ours: %d the world's, %d the car's; %d wrong\n", ours, saved, moved, wrong); upm_drop(s); return wrong || !saved || !moved;
}

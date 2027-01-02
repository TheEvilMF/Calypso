// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_aura.h: the aura of a tournament's winner as the renderer gets it (lane aur, design section 6). Feet, z up, seconds. */
#ifndef RSX_AURA_H
#define RSX_AURA_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define RSX_AURAS 18
#define RSX_AURA_GHOSTS 7
typedef struct rsx_aura_ghost { float at[3], look[3]; float size /* ft, half a head */, open /* 0..1 mouth */, there /* 0..1 */, age; uint32_t seed; } rsx_aura_ghost;
typedef struct rsx_aura {
    float at[3], x[3], y[3], z[3];        /* the drawn car: place, side, front, up */
    float half[3], mid[3];                /* its box; mid: its middle from `at`, along x y z */
    float v[3], ground[3], up[3];         /* speed ft/s; the road under him and its way up; ground[2] < -1e5: none near */
    float path[16][3]; int n;             /* where his rear was, newest first, one each 1/15 s: the smoke lies along it */
    float there, gone, age;               /* 0..1 gathered; seconds since he was destroyed, 0 he lives; seconds since it is on */
    rsx_aura_ghost ghost[RSX_AURA_GHOSTS]; int ghosts;
    float flow[3];                        /* 0: so many feet of smoke have been laid behind him, without whole turns of 256: its folds stay where they were left */
    uint32_t seed; int kind, own /* 1 + the view that follows this car, else 0 */, menu;
} rsx_aura;
void rsx_live_draw_aura_prepare(void);
int  rsx_live_draw_aura(uint32_t frame, const rsx_aura* a, int n);      /* as rsx_live_draw_five: frame = 0x0194B524; empty ones until some frames after the last */
#ifdef __cplusplus
}
#endif
#endif

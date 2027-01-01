// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_wave.h: what Thumper's Sound Wave is made of (car 932): his two towers of speakers, and the two waves of one blast. This is what comes in; how it is drawn: rsx_wave_draw.h. Feet, z up, seconds.
 */
#ifndef RSX_WAVE_H
#define RSX_WAVE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define RSX_WAVE_ROWS 32                  /* the ground on its way, every 10 ft from where it began .. */
#define RSX_WAVE_COLS 7                   /* .. and from its left end to its right one */
typedef struct rsx_wave {
    float at[3], way[3];                  /* where it began, on the ground; which way it runs, level, length 1 */
    float front[2], strength[2], speed[2];/* of the first wave and of the second: so far its middle has run, feet (below 0: not yet); 0..1; feet a second */
    float half[2], run, high;             /* half its width where it began and after `run` feet; how high it stands */
    float age;
    float ground[RSX_WAVE_ROWS * RSX_WAVE_COLS];      /* how high the ground lies there over at[2], row by row, each from left to right */
    float reach[RSX_WAVE_COLS];           /* so far this part of it runs: a house stands there */
    uint32_t seed;
} rsx_wave;
typedef struct rsx_tower {                /* both towers of one car */
    float at[3], x[3], y[3], z[3];        /* his place, his right, front and up */
    float out;                            /* 0 in his trunk .. 1 they stand beside him */
    float pump, level, kick;              /* how far the cones stand out now, -1..1; 0..1 how loud: the lights; 1 the moment of a blast .. 0 */
    float dust;                           /* 0..1 how the dust and the stones round him dance */
    float ground, age; uint32_t seed;     /* the road under him, feet from at[2] */
} rsx_tower;
#define RSX_WAVES 4                       /* more Thumpers than that fire at the same time only by chance: the oldest go */
#define RSX_TOWERS 6
typedef struct rsx_waves { rsx_wave wave[RSX_WAVES]; int waves; rsx_tower tower[RSX_TOWERS]; int towers; } rsx_waves;
void rsx_live_draw_wave_prepare(void);                              /* one of them is in the match */
int  rsx_live_draw_wave(uint32_t frame, const rsx_waves* p);        /* all of the title's frame with that number; empty ones too, until some frames after the last. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
#ifdef __cplusplus
}
#endif
#endif

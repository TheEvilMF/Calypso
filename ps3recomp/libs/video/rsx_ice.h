// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_ice.h: what Dark Tooth's Popsicle is made of (car 929; our notes): the two ropes of black ice cream, the giant popsicle a car sits in, what bursts, what lies on the road. This is what comes in; how it is drawn: rsx_ice_draw.h.
 * Feet, z up, seconds.
 */
#ifndef RSX_ICE_H
#define RSX_ICE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct rsx_cream {                /* both ropes of one spray */
    float p[2][4][3];                     /* of each: where it comes out, two points that bend it, where it lands */
    float tail, head;                     /* 0..1 of the way: the part of it that is there */
    float r, age;                         /* half its width; since it began */
    float vel[3];                         /* of the car it comes from */
    uint32_t seed;
} rsx_cream;
typedef struct rsx_bar {                  /* a car in its popsicle */
    float at[3], x[3], y[3], z[3];        /* the middle of the slab; its own right, front and up */
    float half[3];
    float grown, frozen, crack;           /* 0..1: the cream has climbed over him, it has turned to ice, it is about to break by itself */
    float bite[2];                        /* +1 or -1 to the right and to the front: the corner that is missing */
    float from[3];                        /* where the cream came from, length 1 */
    float vel[3], age; uint32_t seed;
} rsx_bar;
typedef struct rsx_burst {                /* kind 0: cream splashes over a car, 1: the popsicle cracks by itself, 2: somebody rams it to pieces */
    float at[3], x[3], y[3], z[3], half[3];       /* the slab that is gone (0: the car's box) */
    float push[3];                        /* the way of whoever rammed, feet a second */
    float road[3], up[3];                 /* a point of the road under it and its normal */
    float vel[3], age; int kind; uint32_t seed;
} rsx_burst;
typedef struct rsx_heap { float at[3], up[3]; float r, age, left; uint32_t seed; } rsx_heap;      /* ice cream that met nobody: a heap on the road; left: 1 fresh .. 0 molten */
#define RSX_CREAMS 8
#define RSX_BARS 12
#define RSX_BURSTS 12
#define RSX_HEAPS 8
typedef struct rsx_ice {
    rsx_cream cream[RSX_CREAMS]; int creams;
    rsx_bar bar[RSX_BARS];       int bars;
    rsx_burst burst[RSX_BURSTS]; int bursts;
    rsx_heap heap[RSX_HEAPS];    int heaps;
} rsx_ice;
#define RSX_BURST_LASTS 3.6f
void rsx_live_draw_ice_prepare(void);                             /* one of them is in the match */
int  rsx_live_draw_ice(uint32_t frame, const rsx_ice* p);         /* all of the title's frame with that number; empty ones too, until some frames after the last. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
#ifdef __cplusplus
}
#endif
#endif

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_pizza.h: what Pizza Boy's two specials are made of (car 930; our notes 4): his two saws, their cuts in a car, the pizza, its slices, what bursts. This is what comes in; how it is drawn: rsx_pizza_draw.h.
 * Feet, z up, seconds. The glowing cuts in the road and the strings of cheese are forms of rsx_five.h.
 */
#ifndef RSX_PIZZA_H
#define RSX_PIZZA_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define RSX_SAW_WAY 12
typedef struct rsx_saw {
    float at[3], axle[3], vel[3];         /* its middle, its axle (length 1), feet a second */
    float r, heat, age;                   /* half its width with the teeth; 0..1 how hot its rim is; since it left */
    float grind;                          /* 0..1 how hard it cuts the road */
    float way[RSX_SAW_WAY][4]; int ways;  /* where it touched the ground, the newest first; the fourth: how long ago */
    uint32_t seed;
} rsx_saw;
typedef struct rsx_slash {                /* a cut in a car: where the plane of the saw went through it, in that car's own feet */
    float at[3], x[3], y[3], z[3];        /* the middle of his box, his side, front and up now */
    float half[3];                        /* half the size of his box */
    float p[3], n[3], way[3];             /* a point of the plane, its normal, the way the saw went: all of them right, ahead, up from the box's middle */
    float age; uint32_t seed;
} rsx_slash;
#define RSX_PIE_GRID 13
typedef struct rsx_pie {
    float at[3], x[3], y[3], z[3];        /* the middle of its underside; its own right, front and up */
    float r, turn;                        /* half its width; how far it has turned, radians */
    float baked, fire, age;               /* 0 dough .. 1 a pizza; 0..1 how it burns; since it began */
    float vel[3];                         /* of the pizza, for its flames and the cheese that flies behind it */
    float drape;                          /* 0 it flies, 1 it hangs over a car */
    float high[RSX_PIE_GRID * RSX_PIE_GRID];      /* how high the car is under it, from its middle, over a square of 1.25 r to each side: rows from back to front, in a row from left to right */
    float swell[6];                       /* 0..1 how far each pepperoni has swollen */
    float burnt;                          /* 0..1 how black its middle is */
    unsigned slices;                      /* the slices that are left, a bit for each of six */
    uint32_t seed;
    float wide;                           /* so many feet to each side the 13 columns of `high` reach (a car is narrow, its roof's edge has to be exact); 0: 1.25 r as the rows */
} rsx_pie;
typedef struct rsx_splat { float at[3], up[3], vel[3]; float size, age; int kind; uint32_t seed; } rsx_splat;      /* kind 0: a pepperoni bursts (sauce, cheese, embers), 1: a saw goes through metal, 2: the pizza slaps on a roof, 3: a saw hits a wall or comes home */
#define RSX_SAWS 16                       /* 18 cars: eight uses of each special at the same time */
#define RSX_SLASHES 16
#define RSX_PIES 16                       /* slices that fly off are pies too */
#define RSX_SPLATS 20
typedef struct rsx_pizza {
    rsx_saw saw[RSX_SAWS];       int saws;
    rsx_slash slash[RSX_SLASHES]; int slashes;
    rsx_pie pie[RSX_PIES];       int pies;
    rsx_splat splat[RSX_SPLATS]; int splats;
} rsx_pizza;
void rsx_live_draw_pizza_prepare(void);                             /* one of them is in the match */
int  rsx_live_draw_pizza(uint32_t frame, const rsx_pizza* p);       /* all of the title's frame with that number; empty ones too, until some frames after the last. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
#ifdef __cplusplus
}
#endif
#endif

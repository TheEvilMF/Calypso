// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_five.h: the forms that the special attacks of cars 929 to 933 are made of (Dark Tooth, Pizza Boy, Spectre, Thumper, White Widow; our notes). This is what comes in; how it is drawn: rsx_five_draw.h.
 * Feet, z up, seconds, as everywhere here. Included by rsx_live_draw.h.
 */
#ifndef RSX_FIVE_H
#define RSX_FIVE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* A ring that runs out over the ground: Thumper's beats, the ring of fire where he lands, the ghost's star of frost. */
typedef struct rsx_ring {
    float at[3], up[3];                   /* the ground in its middle, the way up from the ground there */
    float radius, width, high;            /* where its front is now, how broad it is, how high it stands over the ground */
    float strength, age;                  /* 0..1; since it began */
    float rgb[3];                         /* its light */
    uint32_t seed;                        /* one for its whole life */
    int kind;                             /* 0 a beat that runs through the road and breaks it (Thumper), 1 a ring of fire (he lands), 2 a star of frost (the ghost's end), 3 a ring of fire in the colour of rgb (Dark Tooth's small ones: pink), 4 the cracks a beat leaves in the road, glowing for 1.5 s (Thumper; radius: where the front of the beat is now, it runs on and never stands still; width: so far out from the middle they go; age and seed: the beat's; high: no meaning). `high` is how high the road is thrown (fire: how high it burns); 0: as usual for its kind. width under 2: a line of light on the road that throws nothing up. 5 an aim: a calm line of fire in the colour of rgb round the ground that will be hit, nothing over the road; high: how surely somebody is in it, 0..1 (it turns to orange, teeth grow inwards); width: no meaning */
    int one;                              /* 0: in every view; else 1 + the number of the only view that shows it (split screen: an aim is its driver's own affair) */
} rsx_ring;
/* A line on the ground that a thing leaves behind it: the glowing cut of a saw, the ghost's track of frost. */
typedef struct rsx_cut { float path[24][3]; int n; float width, age; int kind; uint32_t seed; } rsx_cut;      /* the newest point first, n of them; age: of the newest; kind 0 molten cut (it cools from white to dark red in about 2 s, and backwards along the path, which is thought to be made with 90 ft a second), 1 track of frost. No path point above the road: the line is looked for within 2 ft of it */
/* A rope between two points: White Widow's silk, the cheese of the pizza. */
typedef struct rsx_strand {
    float a[3], b[3];                     /* its ends */
    float sag, thick, tight, torn, age;   /* how far its middle hangs, ft; ft; 0 loose .. 1 about to tear; 0 whole .. 1 gone; since it was there */
    int kind; uint32_t seed;              /* 0 silk, 1 cheese */
    float glow, whip;                     /* 0: as usual. glow 0..1: light of its own (silk: the gleam that runs along it all the time gets bright and cold; cheese: molten, orange; usual is hot in its first 2 s). whip 0..1, while it is torn: 0 its halves sink, 1 they lash back to their ends in a wave */
} rsx_strand;
/* Spectre's ghost, the shape of his car: a place and the car's side, front and up (length 1). */
typedef struct rsx_ghost {
    float at[3], x[3], y[3], z[3];
    float there, torn, age;               /* 0..1 how much of it is to be seen, how much of it has come apart; since it began */
    int inside; uint32_t seed;            /* it sits in somebody's car: it is seen through him. at: as the car's own place (the wheels stand 3.5 ft under it) */
} rsx_ghost;
/* White Widow's brood, 24 spiders: on the road from the egg to a car, then on that car. */
typedef struct rsx_swarm {
    float at[3], egg[3];                  /* their middle on the road; where the egg burst (its middle, 1.9 ft over the ground). Each spider sets itself down on what is seen there, within 1.6 ft above and 2.5 ft under at[2] */
    float car[3], x[3], y[3], half[3];    /* whom they climb: the middle of his box, his side and front, half its size (half[0] 0: nobody yet) */
    float climbed, left, age;             /* 0..1 how many of them are on the car, how many are still alive; since the egg burst */
    int state; uint32_t seed;             /* 0 the egg flies or twitches, 1 they run, 2 they are on him, 3 the last ones burst */
    float big, glow;                      /* 0: as usual. big: the size of egg and spiders (usual is 1; they never get smaller on the screen than one can see, that needs no word). glow 0..1: more red light in the egg and on their marks (the last moment before it bursts; a bite), and round the car they sit on: from afar he stands before a red glow */
    float burst;                          /* 0: not yet. Seconds since the last burst at the end: shreds of silk and a red flash fly from car[] (keep the swarm in the list for 1.2 s, left may be 0) */
} rsx_swarm;
/* A column that stands on the ground and reaches into the air: seen from everywhere in the arena. */
typedef struct rsx_column {
    float at[3];                          /* its foot */
    float radius, high;                   /* 2 .. 8 ft, 10 .. 120 ft: say where it is now, let it shoot up and grow thin by yourself */
    float strength, age;                  /* 0..1; since it began */
    float rgb[3];                         /* its light: cold (.6, 1, 1.6), a fire (2.6, 1.1, .3); steam: 1, 1, 1 */
    uint32_t seed; int kind;              /* 0 light with ice (or sparks) that streams up in it, 1 steam: white, lit by the day; 2 FIRE: red flames that tear upwards, black smoke at their edge (seen before a bright sky, too), 3 the same in the colour of rgb. These two are torn to pieces as strength falls */
} rsx_column;
/* Something that lies on a car's own skin: frost, or a web. It sticks to him however he moves. */
typedef struct rsx_coat {
    float at[3], x[3], y[3], half[3];     /* as in rsx_swarm: the middle of his box, his side and front (length 1), half its size */
    float much, age;                      /* 0..1 how much of him is covered (it grows from the edges and from above; let it fall again to thaw); since it began */
    uint32_t seed; int kind;              /* 0 frost, 1 silk threads all over him */
    float glow;                           /* only silk. 0: as usual; 0..1: a red light shines out from under the threads (White Widow's brood before it bursts: let it beat) */
} rsx_coat;
/* room for 8 uses of everything at the same time (18 cars); what is not there costs nothing */
#define RSX_FIVE_RINGS 24
#define RSX_FIVE_CUTS 32
#define RSX_FIVE_STRANDS 192
#define RSX_FIVE_GHOSTS 8
#define RSX_FIVE_SWARMS 8
#define RSX_FIVE_COLUMNS 16
#define RSX_FIVE_COATS 16
#define RSX_FIVE_SPIDERS 24               /* in a swarm */
typedef struct rsx_five {      /* all there is in one frame of the title */
    rsx_ring   ring[RSX_FIVE_RINGS];     int rings;
    rsx_cut    cut[RSX_FIVE_CUTS];       int cuts;
    rsx_strand strand[RSX_FIVE_STRANDS]; int strands;
    rsx_ghost  ghost[RSX_FIVE_GHOSTS];   int ghosts;
    rsx_swarm  swarm[RSX_FIVE_SWARMS];   int swarms;
#ifdef __cplusplus
    rsx_column column[RSX_FIVE_COLUMNS]; int columns = 0;      /* 0 by themselves: who sets the other five counts to 0 by hand need not know of these */
    rsx_coat   coat[RSX_FIVE_COATS];     int coats = 0;
#else
    rsx_column column[RSX_FIVE_COLUMNS]; int columns;
    rsx_coat   coat[RSX_FIVE_COATS];     int coats;
#endif
} rsx_five;
void rsx_live_draw_five_prepare(void);                              /* one of the five is in the match: patterns and pipelines are made on a thread of their own */
int  rsx_live_draw_five(uint32_t frame, const rsx_five* f);         /* all of the title's frame with that number (0x0194B524 while it is worked out); called again for the same frame it takes the place of what was said before; empty ones too, until some frames after the last. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
#ifdef __cplusplus
}
#endif
#endif

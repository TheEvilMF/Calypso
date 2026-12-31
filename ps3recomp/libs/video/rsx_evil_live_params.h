// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_live_params.h: what the shaders of rsx_evil_live.hlsl are given, and how large their pools are. */
#ifndef RSX_EVIL_LIVE_PARAMS_H
#define RSX_EVIL_LIVE_PARAMS_H
#include <stdint.h>

enum { EVW_VIEWS = 4, EVW_MOVERS = 16, EVW_BLASTS = 16, EVW_LIGHTS = 16, EVW_WHIRLS = 6, EVW_SOURCES = 64 };
/* The pools: made once, for four players, and never larger. One player uses a quarter of the litter, the ground and the glow. */
enum { EVW_SPARKS = 49152, EVW_SIDE = 128, EVW_LITTER = EVW_SIDE * EVW_SIDE * 2, EVW_GROUND = 512, EVW_GLOW = 192 };
enum { EVW_SPARK_BYTES = 48, EVW_LITTER_BYTES = 80, EVW_GROUND_BYTES = 16, EVW_LIST = (EVW_SPARKS + EVW_LITTER * 2) * EVW_VIEWS, EVW_ARGS = 16 * EVW_VIEWS };
/* The pictures and buffers the shaders read (t0..) and write (u0..). */
enum { EVW_T_DEPTH, EVW_T_CLASS, EVW_T_SHADE, EVW_T_SCENE, EVW_T_SPARKS, EVW_T_LITTER, EVW_T_LIST, EVW_T_GLOW, EVW_T_ALBEDO, EVW_TS };
enum { EVW_U_SPARKS, EVW_U_LITTER, EVW_U_GROUND, EVW_U_LIST, EVW_U_ARGS, EVW_U_SUM, EVW_U_GLOW, EVW_US };
enum { EVW_HAS_CLASS = 1, EVW_HAS_SHADE = 2, EVW_ANEW = 4 };

typedef struct { float eye[4], r0[4], rx[4], ry[4], view[4], vp[16], last[16], jit[4]; } evw_view;      /* one player's camera: the eye and the far distance, the rays through his part of the picture, that part (left, top, right, bottom), world to clip now and in the last picture; jit: the upscaler's shift in pixels, exposure, - */
typedef struct {      /* the cbuffer A; feet, z up, seconds */
    evw_view v[EVW_VIEWS]; float pic[4], sun[4], sunc[4], up[4], dn[4];
    float time[4];                     /* this step; since the start; the number of the picture; how long the shutter is open */
    float wind[4];                     /* the breeze, x y; how much lies there; for tests: how much whiter the ground is taken */
    float fine[4], coarse[4], coarse2[4];      /* the place's mix (evw_place) */
    uint32_t n[4];                     /* cars, blasts, lights, whirls */
    uint32_t born[4];                  /* new sparks of this step, their first place in the ring, EVW_HAS_..., sources */
    uint32_t more[4];                  /* players */
    uint32_t world[4];                 /* which of our numbers are the world's (ups_world) */
    float mover[EVW_MOVERS][3][4];     /* its middle, half its length | speed, half its width | which way it looks, half its height */
    float blast[EVW_BLASTS][2][4];     /* where, seconds ago | how far, how hard (feet a second), how hot, its number */
    float light[EVW_LIGHTS][2][4];     /* where, how far | colour, - */
    float whirl[EVW_WHIRLS][2][4];     /* foot, radius | height, turns a second, how much of it stands, - */
    float source[EVW_SOURCES][4][4];   /* where, the first of its sparks | which way, how wide (0 a line .. 1 a ball) | speed from, to, life from, to | kind, heat, size, how far around */
} evw_params;
#endif

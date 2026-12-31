// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale_motion.h: where everything was in the frame before, for the temporal upscalers (rsx_upscale.c): the part without D3D.
 *
 * Every pixel of the depth buffer carries a number (stencil >> 1): 0 and 1 the world, from 2 up an object the title moves (a car, a
 * driver), from 127 down one of ours. For each number there is one matrix from this frame's clip space to the last one's, and with the
 * depth that is the motion of the pixel.
 *   1. the title's view table: the cameras of a frame, and how each of its objects moved
 *   2. numbers of our own for what the title has none for: wheels, guns, shots, debris, props that were hit, windows of moving cars
 *
 * Row vectors, as the title has them: clip = v * M, clip z from -w to w, stored depth = (z / w + 1) / 2, 0 near, 1 far. */
#ifndef RSX_UPSCALE_MOTION_H
#define RSX_UPSCALE_MOTION_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { UPM_VIEWS = 4, UPM_NUMBERS = 128, UPM_NOTES = 2048 };

/* ---- 1. the title's view table ---- */
typedef struct {                          /* one player's camera */
    double now[4][4], inv[4][4];          /* world -> clip and back */
    float eye[3], axes[3][3];
    float x, y, w, h;                     /* its part of the title's 1280x704 picture */
    float fovy, znear, zfar;              /* fovy in degrees, up and down */
    int cut;                              /* the title says: nothing to do with the frame before */
} upm_view;
typedef struct {
    uint32_t frame; int views; upm_view v[UPM_VIEWS];
    float delta[UPM_NUMBERS][4][4];       /* world now -> world in the frame before, by number */
    uint8_t used[UPM_NUMBERS];            /* its delta is one, and not the identity */
    int top, moved;                       /* the highest number that moves; there is one */
} upm_table;
/* The table of that frame out of the title's memory. 1: there; 0: not there; -1: being written, or nonsense in it. */
int upm_table_read(upm_table* t, const uint8_t* mem, uint32_t frame);
/* The world stands still (pause): the title leaves the last running frame's deltas in place. */
int upm_table_rest(const upm_table* t, const upm_table* before);

/* ---- 2. the matrices, and numbers of our own ---- */
typedef struct {
    double clip[UPM_VIEWS][UPM_NUMBERS][4][4];      /* clip now -> clip in the last frame */
    uint8_t of[UPM_NUMBERS];                        /* the title's number this one stands for (its own for the title's) */
    uint8_t own[UPM_NUMBERS];                       /* one of ours, 1: with a motion of its own; 2: spinning, it goes the way of its middle */
} upm_motion;
typedef struct {                                    /* of the last upm_solve */
    int notes, numbers, moving, fresh, refused, clash;   /* draws noted; our numbers written; draws with a motion of their own; draws without a partner; no number left; two motions for one number */
    float worst_px;                                 /* the largest way a draw went away from its object */
} upm_count;
typedef struct upm_state upm_state;
upm_state* upm_make(void);
void upm_drop(upm_state* s);
void upm_forget(upm_state* s);                      /* the notes there are belong to nothing any more */
/* A scene begins. keep_free: the title's highest number, ours stay 16 above it. */
void upm_begin(upm_state* s, int keep_free);
/* A draw of the title with a number of its own, whatever its place comes from. The highest one of the scene in hand. */
void upm_title(upm_state* s, uint32_t number);
int  upm_seen(const upm_state* s);
/* A draw into the depth buffer whose place comes from the one matrix m (object -> clip, 16 floats). mesh: its vertex program and position
 * stream. Returns the number it has to write: the title's, or one of ours. */
uint32_t upm_note(upm_state* s, uint64_t mesh, int view, uint32_t number, const uint32_t m[16]);
/* How many numbers of ours the scene being drawn has (the last ones, up to 127), and which of the title's each stands for. */
int upm_taken(const upm_state* s, uint8_t of[UPM_NUMBERS]);
/* Which of them (bit n) stand for nothing of the title's (its number 0): the level, props, shots, debris. What asks the picture "is this a thing or the ground?" takes those for the world, as it does when no
 * upscaler runs and they have no number at all. Every road and wall is drawn with one matrix and shares one of our numbers: what looks at whether that one moved is wrong for a frame now and then, for the whole street. */
int  upm_world(const upm_state* s, uint32_t world[UPM_NUMBERS / 32]);
/* The scene is complete. last: world -> clip of the last frame shown, by view. half_w, half_h: of a view, in pixels. reach: how far a
 * thing can have gone, in feet. Works out o, and which meshes get numbers in the next frame. */
void upm_solve(upm_state* s, upm_motion* o, const upm_table* t, const double last[UPM_VIEWS][4][4], int rest, float reach,
               const float half_w[UPM_VIEWS], const float half_h[UPM_VIEWS], upm_count* count);

int  upm_inverse(double o[4][4], const double a[4][4]);
void upm_mul(double o[4][4], const double a[4][4], const double b[4][4]);

#ifdef __cplusplus
}
#endif
#endif

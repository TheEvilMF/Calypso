// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - what the renderer (rsx_live_draw.c) asks about players' own paint jobs. The render thread only; the title's side is rsx_livery.h, the work is in rsx_livery.c,
 * what needs the renderer's own tables is in rsx_livery_calls.h.
 */
#ifndef PS3RECOMP_RSX_LIVERY_DRAW_H
#define PS3RECOMP_RSX_LIVERY_DRAW_H
#include <d3d12.h>
#include "ps3emu/ps3types.h"
#include "rsx_dispatch.h"

enum {
    LIVERY_PLACES = 24,                          /* designs on the card at once */
    LIVERY_VIEWS = 3,                            /* descriptors of a design: +0 the colour sheets as an array, +1 the first colour sheet alone (for the title's own programs), +2 the finish sheets as an array */
    LIVERY_SLOTS = LIVERY_PLACES * LIVERY_VIEWS + 1,      /* and one behind them for the room that the garage cars mirror */
    LIVERY_TEST_MARK = 64                        /* LD_LIVERY_TEST: a car's picture without a number */
};
typedef D3D12_CPU_DESCRIPTOR_HANDLE (*livery_slot_fn)(u32 slot);      /* where descriptor 0 .. LIVERY_SLOTS - 1 is written */

void rsx_livery_open(ID3D12Device* dev, ID3D12Fence* fence, livery_slot_fn slot);      /* once the renderer stands. fence: the one every submit of a frame signals */
void rsx_livery_close(void);                     /* the card has run everything */
void rsx_livery_frame(u64 next_fence);           /* at a present, before its submit: designs that have come in or gone take effect with the next frame. next_fence: what that submit signals */

/* These three on any thread (the pack's thread hashes textures, too). The number in a texture, if it is a car's own picture (DXT5, 1024 or 512, all levels); 0 = none */
u32  rsx_livery_number(const rsx_dsp_texture* t, const u8* src, u32 bytes);
/* A texture about to be hashed: is there a number in it? Then 1, and the hash it has without the number */
int  rsx_livery_hash(const rsx_dsp_texture* t, const u8* src, u32 bytes, u64* hash);
/* A texture about to be uploaded: what stood in its 2x2 and 1x1 levels before the number. 0: no number there */
int  rsx_livery_tail(const rsx_dsp_texture* t, const u8* src, u32 bytes, u8 tail[32]);

void rsx_livery_say_queue(void);                 /* the copy queue of the designs, for the log of a card that went away */

extern int rsx_livery_live;                      /* how many numbers show a design. 0: nothing to ask at a draw */
extern int rsx_livery_test;                      /* LD_LIVERY_TEST: every car's picture shows the one test design */
int  rsx_livery_place(u32 number);               /* which place of the card shows for that number; -1 = the factory paint */
const float* rsx_livery_params(u32 place);       /* lv[4] of livery_block.hlsl */
int  rsx_livery_room(void);                       /* the room that the menus' cars mirror is there: descriptor LIVERY_SLOTS - 1 */
#endif

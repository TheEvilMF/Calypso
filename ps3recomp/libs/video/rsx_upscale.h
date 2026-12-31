// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale.h: temporal upscaling for Twisted Metal: what the libraries need from the renderer, and the tests that say whether it is right.
 *
 *   jitter   the whole scene (not the shadow maps, not the HUD) is drawn a part of a pixel aside, another one each frame, with finer textures
 *   motion   where every pixel was in the last frame: depth + the number in the stencil + the title's own cameras and objects of the SAME frame
 *            (rsx_upscale_motion.h), with numbers of our own for wheels, shots and debris
 *   cover    how much of a pixel is smoke or fire, which has neither depth nor motion
 *
 * Off: one test of g_ups_on for each draw, no picture, no pipeline. The libraries: rsx_upscale_lib.h (NVIDIA DLSS, AMD FSR, Intel XeSS). UPS_TEST
 * is the way through without one: the picture is put back in its place (or the mean of all frames of a standing view is shown).
 *
 * RESOLUTION (LD_SCALE) stays the size of the finished picture. With a smaller quality step the scene alone is drawn smaller (ups_scene_q).
 *
 * DLSS is a switch of its own (rsx_upscale_dlss) and no choice of UPSCALING: ON is the best picture, what it takes for that stands in ONE table
 * (g_dlss in rsx_upscale.c). While it is off nothing of NVIDIA is loaded; where it cannot run, UPSCALING's choice goes on as if it were not there. */
#ifndef RSX_UPSCALE_H
#define RSX_UPSCALE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { UPS_OFF, UPS_DLSS, UPS_FSR, UPS_XESS, UPS_TEST };
enum { UPS_NATIVE, UPS_QUALITY, UPS_BALANCED, UPS_PERFORMANCE };

/* Any thread; taken up at the next frame border. LD_UPSCALER=<off|dlss|fsr|xess|test> at the start. */
void rsx_upscale_set(int kind, int quality);
/* The switch DLSS. Any thread; LD_DLSS=1 at the start. */
void rsx_upscale_dlss(int on);
/* 1 can, 2 starting, 0 cannot: *why = the reason, for the menu's row: one sentence. */
int  rsx_upscale_state(int kind, int quality, const char** why);
/* The size of the scene in quarters of the title's 1280x704, for a finished picture of q quarters; 0: there is no such step at this size. */
int  rsx_upscale_step(int quality, int q);
/* For the performance display: what runs, and how many ms of the card. "" when nothing does. */
void rsx_upscale_now(char* text, int n, float* ms);
/* cellGcmSys.c: the title's wait before the last part of a frame; its argument is the frame's number less one. */
void rsx_upscale_frame_number(uint32_t argument);
uint32_t rsx_upscale_frame(void);                           /* the number of that frame */
/* The title's triangle sorter (tm_edge_cull.c): the size of the scene in quarters (0: as at the start) and how many places a pixel is
 * sampled at (0: its centre). */
extern volatile int g_ups_edge_q, g_ups_edge_phases;

#ifdef __d3d12_h__
/* ---- for rsx_live_draw.c only ---- */
#include "rsx_dispatch.h"
typedef struct {
    ID3D12Device* dev; const uint8_t* mem;                  /* the title's memory */
    void (*unbind)(void);                                   /* our pass bound its own things: the next draw sets all of its own again */
    void (*mark)(uint32_t tag);                             /* the card's clock (LD_GPU_PASSES) */
    void (*retire)(ID3D12Resource* r);                      /* released when no frame in flight uses it */
    void (*drain)(void);                                    /* before a view in use is written again */
    ID3D12CommandQueue* queue;
    void (*call)(void (*f)(ID3D12GraphicsCommandList* l, const void* data), const void* data, uint32_t bytes);      /* f with the REAL command list and a copy of data, in its turn */
    D3D12_GPU_VIRTUAL_ADDRESS (*numbers)(const void* p, uint32_t n);      /* n numbers of a pass for the list being recorded: where the card finds them; 0: nowhere, it is left out (rsx_numbers.h) */
    void (*numbers_at)(D3D12_ROOT_PARAMETER* p, uint32_t reg, uint32_t n, D3D12_SHADER_VISIBILITY who);      /* their place in a root signature */
    ID3D12PipelineState* (*cover)(void);                    /* makes the pass that lays the particles over the scene and gives out their cover; our own thread */
} ups_host_t;

extern int g_ups_on;                                        /* 0: nothing below is called, but ups_present */
extern int g_ups_bias;                                      /* of the draw in hand: which mip bias its samplers take (0: none) */
extern int g_ups_fade;                                      /* of the draw in hand: which way round the 2x2 pixels of a thing that fades are counted (bit 0: x, bit 1: y), 0: as the title says */
extern int g_ups_sun;                                       /* the draw in hand overwrites the stencil: ups_numbers first */
float ups_bias(int index);
float ups_sharpen(void);                                    /* a library has made the picture that is being presented: SHARPENING is at least this (0..1) */
void ups_present(const ups_host_t* h, uint32_t frame, uint32_t q, int ready);       /* the frame border. q: of the finished picture, quarters of the title's (above bit 8 what a wide picture has more across: LD_SA in rsx_live_draw.c), 0: there is no place for a library now; ready: the finishing chain is there (until then a library is only opened) */
uint32_t ups_scene_q(void);                                 /* the size of the next frame's scene in quarters, 0: the same as the picture's */
extern int g_ups_scene;                                     /* the scene is being drawn: from its first draw with a depth test to ups_picture */
void ups_live(const char* text);                            /* the test keys of the live-settings file */
void ups_draw_begins(const rsx_dispatch* r);
void ups_jitter(float xf[8], float w, float h);             /* w, h: of the target, in the title's pixels */
void ups_offset(float* x, float* y);                        /* the jitter of this frame's scene, in the title's pixels */
void ups_shift(float* x, float* y);                         /* the same, in pixels of the scene: how far to the right and down */
/* The stencil value of the draw in hand. reads: the constants its vertex program reads (512 bits), NULL if that is not known. */
uint32_t ups_number(const rsx_dispatch* r, uint32_t ref, uint64_t program, const uint64_t* reads);
int ups_world(uint32_t world[4]);                                                          /* which of our numbers are the world's (upm_world); 0: none, or no upscaler */
void ups_numbers(ID3D12GraphicsCommandList* l, ID3D12Resource* depth);                 /* keeps the numbers of the stencil; depth in DEPTH_WRITE */
void ups_blur_matrices(uint8_t* table, const uint8_t* titles);                         /* the title's motion blur (a matrix by number; titles: its own table, big-endian): a number of ours blurs like the object it was taken from */
ID3D12PipelineState* ups_cover(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE* second);      /* the pass that also gives out the cover, and where to; NULL: the usual one */
void ups_cover_done(ID3D12GraphicsCommandList* l);
/* Before ups_picture, for this frame: what the renderer has drawn into the scene by itself. f puts the motion of it (RG16F: where it was less where it is, in pixels of the scene, no jitter) and
 * its cover (R8, 1: nothing of the last pictures counts here; blend MAX) over what is there; both are render targets then, and the depth can be read by a pixel shader. */
void ups_more(void (*f)(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE motion, D3D12_CPU_DESCRIPTOR_HANDLE cover));
void ups_opaque(ID3D12GraphicsCommandList* l, ID3D12Resource* scene);                  /* the scene before motion blur and particles, for the tests; readable by a pixel shader */
void ups_exposure(float e);                                 /* the title's, before ups_picture: what brings the light to the range of the screen */
int  ups_smooth(void);                                      /* a library has made the picture that is being presented: no FXAA over it */
/* The scene is complete: motion, library, tests. light: linear light with the particles in it, before exposure, glow and tone curve; depth: the depth
 * buffer with its stencil; both readable by a pixel shader. Returns the picture to go on with, NULL: the one that went in. */
ID3D12Resource* ups_picture(ID3D12GraphicsCommandList* l, ID3D12Resource* light, ID3D12Resource* depth);
void ups_picture_done(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t w, uint32_t h);        /* behind the tone curve: the test views */
void ups_scene_over(void);                                  /* the copy-back is through, with a picture of ours or without */
#endif

#ifdef __cplusplus
}
#endif
#endif

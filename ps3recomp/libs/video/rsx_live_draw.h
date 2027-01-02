/*
 * ps3recomp - Track B live NV4097 draw path (LAYER 2 -> live backend)
 *
 * The offline capture-replay harness (libs/video/tests/replay_main.c) proved a
 * full NV4097 -> D3D12 draw pipeline: the rsx_dispatch register-file model
 * feeds an NV40 VP/FP -> HLSL decompiler and a PSO/sampler/texture engine that
 * renders real geometry into a color surface. This module lifts that engine out
 * of the harness so the LIVE FIFO consumer (yakuza/import_overrides.cpp
 * yz_rsx_method) can drive it with the game's own method stream, rendering into
 * a D3D12 present surface.
 *
 * Data flow (live):
 *   game (t1) writes NV methods to the FIFO ring
 *     -> yz_rsx_method(method, arg)                         [existing hook]
 *        -> rsx_live_draw_method(method, arg)               [this module]
 *           -> rsx_dispatch_method(...)  (register file + BEGIN/END/DRAW/FLIP)
 *              -> sink callbacks -> D3D12 PSO + draw into the flip surface
 *   flip method (0xE944) -> rsx_live_draw_present(buffer_id) -> Present()
 *
 * The whole path is gated by the RSX_DRAW env flag (see docs/FLAGS.md): when
 * unset/"0" the live draw engine is inert and the runtime keeps its existing
 * (null / clear-color) present, so this is a pure add-on with a kill switch.
 *
 * Clean-room: method numbers/semantics from envytools rnndb + Mesa nv30 +
 * psdevwiki; RPCS3 consulted only as a read-only fact oracle. No GPL code.
 *
 * Windows/D3D12 only; a no-op stub compiles elsewhere.
 */

#ifndef PS3RECOMP_RSX_LIVE_DRAW_H
#define PS3RECOMP_RSX_LIVE_DRAW_H

#include "rsx_weather.h"
#include "ps3emu/ps3types.h"
#include "rsx_screen_hdr.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Guest-memory resolver: given an RSX location (0 = RSX local VRAM,
 * 1 = main/IO memory) and a byte offset, return a host pointer to at least
 * `min_bytes` of readable guest memory, or NULL if the region is invalid.
 * The runtime supplies this (it owns the vm_base map + the gcm local carve).
 * The replay harness supplies its own arena-backed version. */
typedef const u8* (*rsx_live_guest_ptr_fn)(void* user, u32 location, u32 offset,
                                           u32 min_bytes);

/* Whether the live draw path is enabled this run (reads RSX_DRAW once).
 * Cheap; safe to call from the hot method hook. */
int  rsx_live_draw_enabled(void);

/* Bring up the D3D12 device + swap chain bound to an existing HWND (the
 * runtime already opens the present window). Returns 0 on success. Safe to
 * call when disabled (returns 0 and stays inert). `hwnd` is an HWND cast to
 * void* to keep this header windows.h-free. */
int  rsx_live_draw_init(void* hwnd, u32 width, u32 height,
                        rsx_live_guest_ptr_fn guest_ptr, void* guest_user);

/* Seed the dispatcher's register file / transform program from a captured or
 * live initial context (optional; the live path can also just stream). */
void rsx_live_draw_seed_registers(const u32* regs, u32 count);
void rsx_live_draw_seed_transform_program(const u32* words, u32 count);
void rsx_live_draw_seed_transform_constants(const u32* words, u32 count);

/* Register a scanout buffer from sys_rsx_context_attribute(0x104). A flip's
 * argument indexes this table; it is not necessarily the current render
 * target when the frame is submitted. */
void rsx_live_draw_set_display_buffer(u32 buffer_id, u32 location, u32 offset,
                                      u32 pitch, u32 width, u32 height);

/* Feed one NV method write. No-op when disabled or uninitialized. */
void rsx_live_draw_method(u32 method, u32 arg);

/* Publish the FIFO bounds associated with the next flip method.  The live
 * consumer calls this only for driver-queue methods; ordinary method traffic
 * pays no extra synchronization cost. */
void rsx_live_draw_set_fifo_position(u32 get, u32 put);

/* Record an NV308A inline-to-memory write that overlaps a registered color
 * surface.  Guest memory changes are deliberately tracked separately from
 * actual D3D render-target mutations. */
void rsx_live_draw_note_inline_transfer(u32 dma, u32 offset, u32 value);
/* 1:1 NV3089 blit whose source is a live GPU surface: copy it on the GPU.
 * Addresses are location-relative byte offsets of the rect's top-left.
 * Returns 1 when handled (the guest-memory copy still runs regardless). */
int  rsx_live_draw_blit(u32 src_loc, u32 src_abs, u32 src_pitch,
                        u32 dst_loc, u32 dst_abs, u32 dst_pitch, u32 w, u32 h);
/* NV3089 copies with one end in main memory (LD_NV3089_GUEST, default on),
 * called around the guest-memory copy. Rectangles are in 32-bit transfer
 * pixels; `offset` is the location-relative byte of the top-left one.
 * guest_read, before the copy: a local source that is a live colour surface
 * or a written zeta is read back into guest memory in the guest's layout.
 * `dst_location` is where the copy goes; only local -> main does anything.
 * guest_wrote, after the copy: a local destination that is a live surface is
 * uploaded from guest memory. `src_location` is where the copy came from;
 * only main -> local does anything. */
void rsx_live_draw_guest_read(u32 location, u32 offset, u32 pitch, u32 w, u32 h,
                              u32 dst_location);
void rsx_live_draw_guest_wrote(u32 location, u32 offset, u32 pitch, u32 w, u32 h,
                               u32 src_location);
/* A block of local memory is copied to another place in it without gaps
 * (guest addresses): before the first byte, and after the last. */
void rsx_live_draw_block_copy(u32 from, u32 to, u32 bytes);
void rsx_live_draw_block_copied(void);
/* Scaled NV3089 blit from a live surface onto a display buffer's origin: the
 * flip presents that surface when the buffer has none of its own. */
void rsx_live_draw_note_resolve(u32 src_loc, u32 src_abs, u32 dst_loc, u32 dst_abs);
/* Scaled NV3089 resolve from a live surface into a display buffer, copied on
 * the GPU (1:1 in host pixels). Returns 1 when copied. */
int rsx_live_draw_resolve_blit(u32 src_loc, u32 src_abs, u32 src_pitch, u32 ds, u32 dt,
                               u32 dst_loc, u32 dst_abs, u32 dst_pitch,
                               u32 out_x, u32 out_y, u32 out_w, u32 out_h);

/* Block until the GPU finishes all queued draws (RSX SET_REFERENCE / sync
 * fence). Mirrors RPCS3 nv406e::set_reference's sync() so REF advances only
 * after the GPU has really caught up. */
void rsx_live_draw_flush(void);
/* The title, in every frame of a running match: fewer shader-making threads then, at a lower priority. */
void rsx_live_draw_playing(void);
/* The title, in every frame: the menus with their cars are there. */
void rsx_live_draw_front_end(int there);
/* The title, in every frame: the hour and the weather of the match: rsx_live_draw_weather, rsx_weather.h. */
/* The same for each player's view, 0..1: how much of the title's motion blur Evil HD gives back (it takes a part of it away; with turbo all of it is there). */
void rsx_live_draw_rush(int view, float how);

/* Present the given display buffer id (called from the flip path). */
void rsx_live_draw_present(u32 buffer_id);

/* Pictures of the program's own over the game's frame, from the next Present on: premultiplied BGRA, copied, any thread; NULL
 * takes one away. rsx_live_draw_overlay: the page, stretched over the window. rsx_live_draw_layer: one to one at x, y in the
 * window's pixels (rsx_layers.h; RSX_LAYER_PAGE is the page in its own size); 0 = no memory. */
enum { RSX_LAYER_PAGE, RSX_LAYER_VOICE /* who speaks (tm_voice.cpp) */, RSX_LAYER_PLATE /* a won trophy */, RSX_LAYER_SONG /* what the player's own music plays */, RSX_LAYER_DIALOG, RSX_LAYER_QUESTION, /* here the performance display */ RSX_LAYER_START,
       RSX_LAYER_BOARD, RSX_LAYER_CLOCK, RSX_LAYER_FEED, RSX_LAYER_FOLLOW, RSX_LAYER_WATCH_HINT, /* somebody watches (tm_watch_draw.cpp): these lie under all the others */
       RSX_LAYER_MAP /* his map: the lowest, his names and marks lie on it */, RSX_LAYERS };
int  rsx_live_draw_layer(int layer, const void* bgra, u32 w, u32 h, int x, int y);
void rsx_live_draw_overlay(const void* bgra, u32 w, u32 h);
/* The page in its own size, its upper left corner at x, y of the window (one picture at a time, this or the other). */
void rsx_live_draw_overlay_at(const void* bgra, u32 w, u32 h, u32 x, u32 y);
/* 1: the picture that is set is not to be seen, for more than a second and a half now (no memory on the card; it is tried
 * again all the while). A page that takes the player's input closes then. */
int  rsx_live_draw_overlay_fails(void);
int  rsx_live_draw_overlay_serial(void);             /* the number of the page handed over last */
int  rsx_live_draw_overlay_shown(void);              /* ... and of the one in the frame presented last: 0 = none, -1 = there can be none */
void rsx_live_draw_window_size(u32* w, u32* h);
double rsx_live_draw_target_fps(void);               /* the frame rate the settings allow: the frame cap, or what the screen can show */

/* The performance display (rsx_perf.h), made by a helper thread of the program (tm_perf.cpp). */
typedef struct { u32 xy, wh, uv, rgba; } rsx_perf_quad;      /* in the window's pixels: x | y << 16, width | height << 16; place in the picture of letters; 0xAABBGGRR */
#define RSX_PERF_QUADS 128
#define RSX_PERF_COLS  512
#define RSX_PERF_PLAIN 0xFFFFFFFFu                   /* uv: an area of that colour */
#define RSX_PERF_GRAPH 0xFFFFFFFEu                   /* uv: the graph: cols * colw wide, graph_h high and a rim of graph_rim above and below */
typedef struct {
    rsx_perf_quad q[RSX_PERF_QUADS]; u32 n;
    u32 letters, w, h;                               /* the letters' number and the window it was made for: with others it is not drawn */
    u32 cols, colw, graph_h, graph_rim;
    float k, target_ms, top_ms, late_ms;             /* pixels in a unit; the graph's line, its upper edge, from where on a frame is late */
} rsx_perf_page;
typedef struct {
    double target, refresh;                          /* frames a second: allowed; shown at most (0: every one, a variable refresh rate) */
    u32 w, h, scene_w, scene_h;                      /* the window; the size the scene is drawn at */
    unsigned long long adapter;                      /* the graphics card's LUID */
    int lost;                                        /* the letters did not get to the card or are gone from it: they are to be handed over again */
} rsx_perf_facts;
void rsx_live_draw_perf_on(int on);                  /* any thread */
int  rsx_live_draw_perf_open(void);                  /* makes the pipeline for the window as it is now, SDR or HDR (nothing to do: at once): takes 0.1 s, never on a thread of the title. 0 = no renderer, or it failed */
int  rsx_live_draw_perf_facts(rsx_perf_facts* f);    /* 0 = no renderer yet */
u32  rsx_live_draw_perf_ring(const u32** ring);      /* the last 65,536 frames: microseconds since the one before | pictures shown << 24; how many so far */
int  rsx_live_draw_perf_letters(const unsigned char* rg, u32 w, u32 h, u32 number);      /* 2 bytes a texel: letter, letter or edge. 0 = no memory */
void rsx_live_draw_perf_page(const rsx_perf_page* p);
/* Names and bars of health over the cars, for somebody who watches a match (rsx_tags.h; tm_watch_draw.cpp). */
typedef struct { float x0, y0, x1, y1, u0, v0, u1, v1, r, g, b, a; } rsx_tag_quad;      /* in the window's pixels; the place in the picture of letters, 0..1 (u0 below 0: a plain area, or one of these); its colour */
#define RSX_TAG_QUADS 384
/* u0 of a shape in the middle of its corners, with a dark rim (v0: its turn, 0 up, clockwise; u1: how thick it is or, the first two, its rim, in pixels). A line runs from corner to corner, v0 1: from the lower left one. */
#define RSX_TAG_ARROW -2.0f
#define RSX_TAG_CROSS -3.0f
#define RSX_TAG_RING  -4.0f
#define RSX_TAG_LINE  -5.0f
void rsx_live_draw_tags(u32 frame, const rsx_tag_quad* q, int n, u32 letters);      /* the title's thread, for its frame of that number (0x0194B524), made with the letters of that number */
int  rsx_live_draw_tags_letters(const unsigned char* rg, u32 w, u32 h, u32 number);  /* 2 bytes a texel: letter, letter or edge. A helper thread; 0 = no memory */
int  rsx_live_draw_tags_lost(void);                  /* the letters are gone from the card: hand them over again */
int  rsx_live_draw_tags_open(void);                  /* makes the pipeline (0.1 s, never on a thread of the title; nothing to do: at once) */
/* Settings that change while the game runs: Evil HD (with its pack's folder), the shadow map's scale (1..4), sharpening (0..1). */
void rsx_live_draw_live_settings(int evil_hd, const char* pack, u32 shadow, float sharpen);
/* The same for the finished picture: FSR 1 upscaling, FXAA. */
void rsx_live_draw_live_picture(int fsr, int fxaa);      /* fxaa: 2 = automatic, smoothed when the window shows few pixels of the picture in one of its own */
void rsx_live_draw_live_soft(int on);                    /* the title's blur in the distance */
/* The title's own effects: texture filtering (0 = the title's own, 2..16), ambient occlusion, motion blur, glow (1 = the title's own). */
void rsx_live_draw_live_effects(int aniso, int ao, int mblur, float glow);
/* A tornado as a body of dust in the title's scene (rsx_storm.h), worked out by the title's hooks for each of its frames. Feet, z up, seconds. */
typedef struct rsx_storm {
    float foot[3], seed;                /* the middle of its foot, on the ground; 0..1: its own pattern */
    float high, narrow, wide, skirt;    /* its height; its radius at the foot, on top, and of the dust on the ground */
    float lean[2], wind, turn;          /* how far off its top is; how far its middle winds; turns a second */
    float age, up, gone, thick;         /* since it began; 0..1: how much of it stands, how much of it has come apart; how dense */
    float speed[2], burst, ended;       /* over the ground, a second; 1 -> 0: it has just caught or thrown somebody; since it ended (its pieces come down) */
    float flash[2][4];                  /* lightning inside: where, how bright (0 none) */
    float bolt[2];                      /* a number for the way of each flash, a new one for a new flash */
    float path[16][4];                  /* where it went, the newest first: a place, how fresh 1 -> 0 */
    float hill[2];                      /* how steeply the ground rises under it, feet a foot, in x and in y */
    float lit[2];                       /* 0..1: how much of the sunlight reaches it between the houses, its foot and its top */
    float car[3];                       /* the middle of the car it belongs to: whoever drives that one sees it through the dust, and the funnel before him */
} rsx_storm;
#define RSX_STORMS 6
void rsx_live_draw_storms_prepare(void);             /* one may come: its pipelines are made on a thread of their own */
int  rsx_live_draw_storms(uint32_t frame, const rsx_storm* s, int n);      /* all storms of the title's frame with that number (0x0194B524 while it is worked out). 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
/* rsx_hd.h: a thread reads the large pictures for these textures in the card's memory, which will be wanted soon. who: a number of the one who asks; n = 0: what of his nobody fetched is thrown away */
typedef struct { uint32_t offset, format, mipmaps, width, height; } rsx_ahead_texture;
void rsx_live_draw_textures_ahead(uint32_t who, const rsx_ahead_texture* t, int n);
int  rsx_live_draw_ahead_busy(uint32_t who);
/* The skull with two horns that the Dragula shoots, its lightning, whom it holds, its end; and the jet of the car's turbine (rsx_skull.h). Feet, z up, seconds. */
typedef struct rsx_skull {
    float at[3], way[3], turn;            /* its middle; the way it flies (length 1); its turn round the upright axis, radians */
    float age, there;                     /* since the shot; 0..1 how much of it is there (it grows out of the front) */
    float jaw;                            /* 0 shut .. 1 wide open */
    float whip[3], whip_on;               /* the far end of the lightning; 0..1 its strength */
    float held[3], held_size, pull;       /* the caught car's middle and size (0 = nobody); 0 = just touched .. 1 = hangs under the skull */
    float boom;                           /* since the explosion, below 0 = not yet */
    uint32_t seed;                        /* one for its whole life */
    float floor, hill[2], held_floor;     /* z of the ground under it; how steeply the ground rises there, feet a foot, in x and in y; z of the ground under the held car */
    float lit;                            /* how much of the sunlight reaches it between the houses, 0..1 */
} rsx_skull;
typedef struct rsx_jet { float at[3], way[3], length, heat, age; uint32_t seed; float clean; } rsx_jet;      /* the turbine: the middle of its lens, the way of the fire, how long the jet is, heat 0..1; clean 1: no smoke behind it (a car that falls after its own flame has that smoke between itself and its driver) */
#define RSX_SKULLS 8
#define RSX_JETS 8
void rsx_live_draw_skulls_prepare(void);             /* one may come: its file and pipelines are read and made on a thread of their own */
int  rsx_live_draw_skulls(uint32_t frame, const rsx_skull* s, int n, const rsx_jet* j, int m);      /* all of the title's frame with that number. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
/* The road that Mr. Slam breaks (rsx_quake.h): a blow of his bucket, a star of cracks with a crown of slabs, dust, sparks and stones; and the crack that tears along the road. Feet, z up, seconds. */
typedef struct rsx_blow {
    float at[3], up[3], way[3];           /* where it hits the ground, the way up from the ground there, the way he looks */
    float strength, age;                  /* .3 an empty bucket .. 1; since it hit: from 0 until it is 14, then it is gone */
    uint32_t seed;                        /* one for its whole life */
    float shade;                          /* 0 the sun gets there .. 1 it stands in the shade of a house */
    int   ground;                         /* as rsx_crack */
} rsx_blow;
typedef struct rsx_crack {
    float path[17][3], up[17][3];         /* points on the ground, one every 7.5 ft, the way it tears; the way up from the ground at each */
    float width, reach, age, gone;        /* ft (10 to 14); how far its front has torn, ft; since it began; 0..1 the slabs sink back, 1..2 the crack itself fades; left at 1 it fades by its age, from 12.5 to 16.8 s */
    int   ground;                         /* 0 road, 1 earth, 2 sand, 3 grass, 4 stone floor */
    uint32_t seed;                        /* one for its whole life */
    float shade[17];                      /* as rsx_blow, at each point */
} rsx_crack;
#define RSX_BLOWS 12      /* of more the youngest are taken */
#define RSX_CRACKS 6
void rsx_live_draw_quakes_prepare(void);             /* one may come: patterns and pipelines are made on a thread of their own */
int  rsx_live_draw_quakes(uint32_t frame, const rsx_blow* b, int n, const rsx_crack* c, int m);   /* all of the title's frame with that number. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
/* Minion's first special, the four horsemen (rsx_riders.h), and his second one, the Mark of the Beast (rsx_mark.h). Feet, z up, seconds. How to feed them: our notes. which: 0 white, 1 red, 2 black, 3 death. */
typedef struct rsx_rider {
    float at[3], way[3], up[3];           /* the ground under the middle of the horse; the way he rides; the way up from the ground there */
    float size, stride, age, gone;        /* 0: his own (1, the last one 1.5); how many strides he has done, 0: worked out from his age; since he left the barrel; 0..1 he bursts */
    int which; uint32_t seed;             /* one for his whole life, another for each shot */
} rsx_rider;
typedef struct rsx_muzzle { float at[3], way[3]; float strength, age; int which; uint32_t seed; float tank[3]; } rsx_muzzle;      /* the mouth of the barrel, the way it points; .7 the first three, 1 the last; since the shot, to 1.9; the ground under the tank's middle (all 0: no dust there) */
typedef struct rsx_hit { float at[3], up[3]; float strength, age; int which; uint32_t seed; } rsx_hit;      /* the ground where he bursts; since then, to 4.5 */
typedef struct rsx_hoof { float at[3], up[3], way[3]; float age; int which; } rsx_hoof;      /* prints of the hoofs, to 3 s; none given: they are worked out here from the strides */
typedef struct rsx_mark {
    float at[3], up[3], heading, radius;  /* the ground in its middle, the way up from the ground there, the way one point of the star shows (radians), 18 */
    float shell, drawn, suck, burst, cool;/* since the shot; 0..1 how much of the star is drawn (.7 to 1.7 s); 0..1 how much is sucked in (1.7 to 1.9); since hell opened (at 1.9 s), below 0: not yet; 0..1 how far the crack has cooled (2.9 to 9 s) */
    float roof; int ground; uint32_t seed;/* how high a ceiling is over it, 0: none; as rsx_crack; one for its whole life */
    float from[3];                        /* the mouth of the barrel, where the shell's trail begins (all 0: none) */
} rsx_mark;
typedef struct rsx_followed { float eye[3], car[3]; } rsx_followed;      /* one player's view: the camera's eye; the ground (or the middle) of the car it follows */
void rsx_live_draw_followed(uint32_t frame, const rsx_followed* f, int n);      /* the views of the title's frame with that number, at most 4, in any order (each is known by its eye): so that whoever is hit sees his own car before the fire. Every frame in which a mark or a hit is there; not said: the car is taken to stand in the fire's middle */
void rsx_live_draw_riders_prepare(void);             /* one of the two may come: patterns and pipelines are made on a thread of their own (either call makes both) */
void rsx_live_draw_marks_prepare(void);
int  rsx_live_draw_riders(uint32_t frame, const rsx_rider* r, int n, const rsx_muzzle* z, int m, const rsx_hit* h, int k, const rsx_hoof* f, int nf);      /* all of the title's frame with that number, with none left too until 3 s after the last (the prints). At most 12 of each. 1: they are drawn; 0: they cannot be, the hooks draw them with particles */
int  rsx_live_draw_marks(uint32_t frame, const rsx_mark* m, int n);      /* the same; at most 4 */
#include "rsx_five.h"      /* the forms of cars 929 to 933, and their two calls */
#include "rsx_wave.h"      /* Thumper's Sound Wave, and its two calls */
#include "rsx_pizza.h"     /* Pizza Boy's saws and pizza, and their two calls */
#include "rsx_ice.h"       /* Dark Tooth's Popsicle, and its two calls */
#include "rsx_aura.h"      /* the aura of a tournament's winner, and its two calls */
#include "rsx_names.h"     /* names of players that burn, freeze, drip, and their call */
int  rsx_live_draw_tm_gpufx(void);                   /* the title's finishing pass runs on the graphics card (LD_TM_GPUFX): without it the last three do nothing */
void rsx_live_draw_live_fps_limit(int fps);          /* 0 = off, -1 = as many as the screen shows */
void rsx_live_draw_present_mode(int mode);           /* 0 at once, 1 V-Sync, 2 every second step of the screen, 3 a variable refresh rate */
void rsx_live_draw_screen_changed(void);             /* another screen, or another rate: what depends on it is worked out anew */
double rsx_live_draw_fps_limit(void);                /* the limit in use: 0 = none, below 0 = not looked up yet */
/* The title's view is this shape now (height / width; 0.5625 = its own 16:9): frames with a finished 3D view are shown in
 * it, and what is drawn over that view keeps the shape it has in 16:9. */
void rsx_live_draw_wide(float shape);
int  rsx_live_draw_across(void);                     /* how many pixels across the title's 1280 stand for in that shape: 1280 up to 16:9 and in split screen, 2560 at 32:9 (times the scale) */
void rsx_live_draw_wide_menus(int on);              /* no match is loaded (every frame) */
void rsx_live_draw_wide_arrows(float further);      /* how far out the arrows to the opponents go with the HUD: units of a picture 1280 wide, 0 = the title's place */
/* HDR (rsx_hdr.h). The window is HDR only while Windows shows its screen in HDR; that and these values may change while the title runs. */
typedef struct {
    int output;                  /* 0 off, 1 HDR10, 2 scRGB */
    float white, peak;           /* nits; peak 0: what the screen says */
    float dark, middle;          /* DARK PARTS -5..5; MIDDLE TONES -5..5, in fifths of a stop ... */
    int middle_auto;             /* ... or by itself: the scene follows white half as far */
    float highlights, color;     /* 1 = as it is */
} rsx_hdr_values;
void rsx_live_draw_hdr_set(const rsx_hdr_values* v);
int  rsx_live_draw_hdr(void);                        /* what the window really is: 0 SDR, 1 HDR10, 2 scRGB */
int  rsx_live_draw_screen_hdr(rsx_screen_hdr* s);    /* about the screen the window is on; some milliseconds */
/* A part of the overlay (fractions of the window) that is not shown as a page at white. 1: as a part of the title's scene, with DARK
 * PARTS and the rest. 2: opaque pixels at peak, clear ones at 10,000 nits, which the screen cuts to its brightest: at its own
 * peak what is drawn there vanishes. 0: none. */
void rsx_live_draw_hdr_field(int kind, float x0, float y0, float x1, float y1);
/* The title's picture by itself, as its finishing pass made it: without its HUD, its pause menu and our page (rsx_scene_window.h).
 * Shown in a rectangle of the window (fractions of it), under the overlay, from the next frame on; NULL: no more. */
typedef struct {
    float x0, y0, x1, y1;
    float sdr;                   /* HDR: left of this column (a fraction of the window's width) as it would be without HDR */
    int demo;                    /* HDR: a picture of our own instead, for where no match runs behind the page */
} rsx_scene_window;
void rsx_live_draw_scene(const rsx_scene_window* w);
int  rsx_live_draw_in_match(void);                   /* there is such a picture: a finishing pass within the last frames */
/* A small picture (540 lines) of what the title shows, HUD and all, for the program's own use (rsx_small_picture.h). Any thread; nothing waits.
 * The first: keep the next one. forget: what was taken so far. get: the newest that has arrived, rows of R G B A from the top, free() it; NULL: none. */
void rsx_live_draw_small_picture(void);
void rsx_live_draw_small_picture_not(void);
void rsx_live_draw_small_picture_forget(void);
unsigned char* rsx_live_draw_small_picture_get(unsigned* w, unsigned* h);
/* Low latency (rsx_reflex.h): the title's thread at the start of its frame, before it reads the controller; the runtime
 * when the title hands a frame over; the options page's choice (0 off, 1 on, 2 with boost). */
void rsx_reflex_frame_begin(void);
void rsx_reflex_flip_request(u32 buffer);
void rsx_reflex_set(int mode);
/* Pictures a program draws on before they are shown (DXT5 sheets, by content hash; hash 0 ends the list). state() says what is to
 * be drawn: another number for another controller or other keys, 0 = nothing. paint() gets the picture as RGBA8 at four times the
 * size, a big one at the pack's or its own (the Evil HD pack's or the game's) and that number, on a thread of its own (rsx_sheets.h), and answers 0 when it has nothing
 * to draw. After rsx_live_draw_sheets_changed() the state is asked for again. */
typedef struct rsx_sheet { unsigned long long hash; u32 w, h; } rsx_sheet;
extern const rsx_sheet* rsx_sheets;
extern unsigned (*rsx_sheet_state)(void);
extern int (*rsx_sheet_paint)(unsigned long long hash, unsigned state, unsigned char* rgba, u32 w, u32 h);
void rsx_live_draw_sheets_changed(void);
/* Split screen: the state for the first view when it is another player's kind of buttons there, 0 = every view has rsx_sheet_state's. The HUD's sheets then have a second version
 * for what belongs to the first view: the program says so in its commands with RSX_SHEET_VIEW (view + 1, 0 = nobody's), else the rectangle 0x0A00 does. After a change: rsx_live_draw_sheets_changed(). */
extern volatile unsigned rsx_sheet_state_first;
#define RSX_SHEET_VIEW 0x0140u      /* a method of the 3D class for performance tools: no title sends it, and here it does nothing else */
/* Present interval chosen by the host (1 = vsync, 0 = immediate), used unless
 * LD_PRESENT_INTERVAL is set. Call before the first present. */
void rsx_live_draw_set_present_interval(int interval);
/* Flip snapshots: the FIFO walker records a copy of the flipped display
 * buffer at each flip (no wait); the host presents the newest one. See
 * cellGcm_set_present_snapshot. present_snapshot returns 1 when it presented. */
void rsx_live_draw_flip_snapshot(u32 buffer_id);
int  rsx_live_draw_present_snapshot(void);

/* Movie playback: while on, the guest method stream is ignored so a host-decoded
 * movie can own the window without the guest's draws racing g.list. */
void rsx_live_draw_set_movie_mode(int on);

/* Present a host-decoded RGBA8 frame (w*h*4, row pitch w*4) straight to the
 * swap-chain backbuffer. Call from one thread with movie mode on. */
void rsx_live_draw_present_rgba(const uint8_t* rgba, u32 w, u32 h);

/* Count of REAL game frames the live-draw engine has presented (the game's own
 * 0xE944 flips carrying accumulated draws) -- distinct from the null backend's
 * per-vblank "flips" present count, which keeps ticking even when t1 has stalled
 * and stopped producing. Cheap; safe to poll from the title path. */
u32  rsx_live_draw_get_frames(void);

/* Profile-only access to the host thread that consumes the live FIFO and
 * presents game frames. Returns NULL outside the instrumented sampler build.
 * The opaque handle keeps windows.h out of this public header. */
void* rsx_live_draw_get_present_thread_handle(void);

/* Draws in the last completed frame (title-bar telemetry). */
u32  rsx_live_draw_get_last_draws(void);

/* Informational rolling presented FPS for the window title. The benchmark
 * recomputes its selected interval from the preserved raw QPC samples. */
double rsx_live_draw_get_present_fps(void);

/* End-only persistence hook used by the window-close path. Safe to call more
 * than once; it writes the fixed QPC ring at most once per renderer run. */
void rsx_live_draw_dump_present_samples(void);

/* Bounded live AUTH diagnostic. The null-backend window starts it from a
 * private WM_APP message immediately before New Game is confirmed. */
#define RSX_LIVE_DRAW_WM_A010_PROBE (0x8000u + 0x2A0u)
void rsx_live_draw_a010_probe_begin(void);

/* Supply/clear a010's reconstructed view-projection matrix. The live backend
 * uses it only when a draw's c108..c111 rows are NaNs, preserving finite
 * constant uploads and all rendering outside the scoped AUTH repair. */
void rsx_live_draw_set_a010_camera_matrix(const float* matrix16);
int  rsx_live_draw_a010_probe_active(void);
/* Becomes true after the first real orphanage character mesh has reached the
 * live draw sink. AUTH playback uses this to avoid outrunning asynchronous
 * model submission while the scene is still visually empty. */
int  rsx_live_draw_a010_world_ready(void);

/* Offline differential-test hook.  Dumps one tracked render surface without
 * changing its state/lifetime contract.  The production title never calls
 * this; capture replay uses it to compare the live backend against the
 * independent replay renderer at the same guest surface boundary. */
int  rsx_live_draw_debug_dump_surface(u32 location, u32 offset,
                                      const char* path);

/* Release all D3D12 resources. */
void rsx_live_draw_shutdown(void);
/* Instead of rsx_live_draw_init, in a program that makes everything the title is going to draw with and ends (rsx_prepare.h; the hooks list and programs of
 * rsx_start_hooks.h say what). say: how far it is, about four times a second. 0 all there; 1 some could not be made; 2 files of the title are missing or damaged;
 * 3 no usable graphics card; 4 made, but it cannot be kept on this disk. */
int rsx_live_draw_prepare(void (*say)(const char* phase, unsigned done, unsigned all, double share));

#ifdef __cplusplus
}
#endif
#endif /* PS3RECOMP_RSX_LIVE_DRAW_H */

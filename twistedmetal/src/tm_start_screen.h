// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The start picture: what the player sees from the window's first moment until the game's first screen to read (its health warning).
 *
 * A thread of its own draws it at the monitor's rate, with a small Direct3D 11 device of its own, on a layer that DirectComposition keeps over the window. The
 * renderer's device, queue and swap chain have no part in it: whatever the game does under the layer (present, resize, wait, nothing yet) neither shows nor
 * disturbs, and at the end the desktop itself fades the layer out over the game's picture. For the moments before the layer is there, and where it cannot be
 * made at all (never under Wine), the window paints a still of the same picture with the words on it. TM_START_SCREEN=0: none of it, a black window; =2: words on black, no Direct3D 11
 *
 * How it is used (any thread, at any time; without a picture every call does nothing):
 *   tm_start_open()            first thing in main(). The window comes later; rsx_null_backend.c hands it over through g_rsx_start (rsx_start_hooks.h).
 *   tm_start_step(TM_START_x)  this step begins, those before it are done. TITLE = the game's first pictures, black, then its logo with a clock; comes by itself. The bar
 *                              gives each step its usual time: what the last starts on this PC took (start_note.txt beside the shaders), else the table in tm_start_screen.cpp.
 *   tm_start_share(0..1)       how much of the running step is done, where that is known. The bar then goes by the rate seen, not by the usual time.
 *   tm_start_count(done, all)  the same, and the numbers show: "11,846 of 18,509".
 *   tm_start_text(head, line)  UTF-8. head NULL = "STARTING"; line NULL = none, else one short line under the bar. Head, line and numbers come up only when the
 *                              step takes more than about a second, or is going to: a normal start keeps the plain "STARTING".
 *   tm_start_key("PRESS %s TO PLAY NOW")      offers to go on at once, until NULL; %s: "ENTER", with a controller connected "ENTER OR A" (CROSS, B).
 *                              tm_start_key_pressed(): 1 once after a press of Enter or Space, or of a controller's lower button or Start, in the game's window.
 *   tm_start_end()             the bar runs full, the picture fades out over what the game shows, the thread gives everything back and ends. Called when the health
 *                              warning comes up (hle_extra.cpp) or a dialog asks something; should neither happen, 20 s after the logo.
 *   tm_start_fail(head, line)  the start cannot go on: says so in plain words (line may have two lines), waits until the player closes the window, ends the
 *                              program with 1, or the code given. Comes back at once when there is no picture.
 *
 * The bar never goes back, never jumps and never stops: its speed is always the one that would bring it to 100 % when the start is going to be over. A start that hangs
 * says after a minute what the player can do.
 * Closing the window during all this ends the program at once.
 */
#ifndef TM_START_SCREEN_H
#define TM_START_SCREEN_H
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { TM_START_OPENING, TM_START_SHADERS, TM_START_GAME, TM_START_TITLE, TM_START_STEPS } tm_start_step_id;
void tm_start_open(void);
int  tm_start_on(void);                    /* 1 from tm_start_open until the picture has gone */
void tm_start_device_wait(unsigned ms);    /* until the picture has its Direct3D 11 device, or cannot have one (tm_wrapper.cpp: before others look at who makes devices) */
void tm_start_step(tm_start_step_id step);
void tm_start_share(double done);
void tm_start_count(unsigned done, unsigned all);
void tm_start_text(const char* head, const char* line);
void tm_start_key(const char* ask);
int  tm_start_key_pressed(void);
void tm_start_end(void);
#ifdef __cplusplus
void tm_start_fail(const char* head, const char* line, int code = 1);
#endif
#ifdef __cplusplus
}
#endif
#endif

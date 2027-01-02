// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What a PC adds to a PS3 pad, called from cellPad.c. Nothing in here knows a device or the poll lock: every function
 * gets what it needs to know (tests/test_pad_more.c).
 */
#ifndef PAD_MORE_H
#define PAD_MORE_H
#include "ps3emu/ps3types.h"

#define PAD_PORTS 4      /* PAD_MAX_HOST_PORTS */

/* ---- the turbo dash ----
 * On the console: a flick of the whole controller forward. The title sees it in the motion value Z, which falls fast and
 * comes back. Here one press of a key (DASH), a real flick or a double push of the stick plays that once. */
void pad_dash_start(u32 port);
/* Z for this packet; goes_out: the title gets it (len > 0), so the next one is the next value. 512: at rest. */
u16  pad_dash_z(u32 port, int goes_out);
/* For controllers without motion sensors, with every packet: the left stick straight forward, back, and forward again, all
 * within 0.4 s. 1 = now. */
int  pad_dash_stick(u32 port, u8 x, u8 y, unsigned long long ms);

/* ---- one input: a button, a trigger, a direction of a stick, a key ----
 * pressed once, twice quickly, or held while another goes down. With every sweep of the devices pad_in_step for each input that has such a job, then the pairs, then the rest. */
#define PAD_TWICE_MS 400      /* from the first press to the second (the launcher's page waits as long: ui/pad_jobs.js) */
#define PAD_NEAR_MS  80       /* two pressed together: the wrong one may be first by this much */
typedef struct { unsigned long long at, before; u8 down, twice /* this press is the second of two */, eaten /* it belongs to a pair, until it is let go */, other /* pressed where it means something else */; } pad_in;
void pad_in_step(pad_in* s, int down, int mine, unsigned long long ms);      /* mine: the jobs count now; what is held already goes on when they do not */
int  pad_in_pair(pad_in* first, pad_in* second);                             /* 1 = first is held and second went down after it, as long as both are held */
int  pad_in_twice(const pad_in* s);
/* A direction of a stick (part: how far it is pushed that way, 0..1; from: the end of the player's dead zone): is it down now? It comes back a good way before it can count again. Each axis for
 * itself: back and to the side at once is both. */
int  pad_in_tilt(int was, float part, float from);

/* ---- who plays what ---- */
/* Which controller (its number + 1, 0 none) has which port. One keeps its port as long as it is connected, a new one takes the lowest
 * free one. takes: this one goes to port 0 when that has none (-1: nobody). */
void pad_ports_give(const u8* there, const u8* hands, int controllers, int* of_port, int ports, int takes);
/* Port 0 has the keyboard with the mouse, too: 1 = they play, 0 = the controller. What was used last plays: key / button = one went
 * down just now (a moved mouse or stick is none); at most one change a second. As long as nothing was used: the controller. */
int  pad_keys_play(int controller, int key, int button, unsigned long long ms);
/* One controller seen twice: a PlayStation pad read directly, and the copy of it that Steam or DS4Windows makes. With every sweep, the buttons of the two:
 * they are one when three presses in a row came on both within an eighth of a second, and until they are of two minds for half a second. */
typedef struct { u16 same; u8 n, one, apart; unsigned long long at; } pad_twin;
int  pad_twins(pad_twin* t, u16 a, u16 b, unsigned long long ms);

/* ---- a controller that is gone in the middle of a match ----
 * The title pauses only when somebody presses START, so its port stays for some more packets, with START in the first of them. */
void pad_bye_start(u32 port, unsigned long long ms);
int  pad_bye(u32 port, unsigned long long ms);      /* 1 = the port still has to look connected */
u16  pad_bye_start_button(u32 port, int goes_out);  /* START or 0 for this packet */

/* ---- Windows' keyboard ---- */
/* The default letters are places: the key where an American keyboard has this letter (French: Z Q S D for W A S D). A keyboard that has
 * something else than letters there (Dvorak) keeps the letters. */
int  pad_key_place(int vk);
/* With every sweep: the shortcuts of Sticky, Filter and Toggle Keys (five times Shift opens Windows' question over the game, and Shift is
 * turbo) are off while our window is in front. Somebody who uses such a help keeps it as it is. front 0: as they were. */
void pad_key_helpers(int front);

#endif

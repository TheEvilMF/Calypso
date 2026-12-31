// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The added cars' models in the menus: each is read when a player looks at the car (tm_newcars_show.cpp). */
#include "tm_newcars.h"

uint32_t tm_show_row(uint32_t k);                      /* the row of the menus' 3D world this car stands in. He gets one at once; until his model is in and painted nothing stands there, never another car */
uint32_t tm_show_car(uint32_t row);                    /* whose row that is: k, or ~0 */
bool tm_show_waits(uint32_t k);                        /* he has a model for the menus and it can still come: his paint is ordered when it is there */
void tm_show_asked(uint32_t which, uint32_t car);      /* the pages have asked for this car (his row, 0..127): which = 4 the one model of a whole picture (3D95DC), 0..3 that part of a split screen (3D9B9C) */
void tm_show_pad(uint32_t k, uint32_t pad);            /* whose paint he wears */

bool tm_show_begin(ppu_context* ctx);                  /* the files of the menus' own world are read: the room is made, and the car that is looked at is asked for. true: wait for him */
bool tm_show_begun(void);                              /* he is in, or does not come */
void tm_show_frame(ppu_context* ctx);                  /* every frame of the menus, before the pages */
void tm_show_places(void);                             /* the game has filled its tables of places anew: ours again */

/* tm_newcars_menu.cpp */
void tm_show_stand(uint32_t k, uint32_t row, bool he_is_there);      /* the tables of a row: where car and driver stand, where from they are seen. Without the car the driver is not seen either */
uint32_t tm_show_beside(uint32_t car, int steps);      /* the car that many steps further on the pages (rows, both) */
/* tm_newcars_paint.cpp */
void tm_newcars_menu_order(ppu_context* ctx, uint32_t k, uint32_t pad);      /* his model has just come: his paint, before all others that wait */
bool tm_newcars_menu_forget(uint32_t k);               /* his model goes: no order for him is left. false: the mixer works on it right now */

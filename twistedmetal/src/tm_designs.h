// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Players' own paint jobs: who wears which design. BCUS98106 1.06. How it all fits together: our notes 1 and 5.
 *
 * A design has one number everywhere (this file, the mark in the car's picture, the renderer): 0 = factory paint, 1.. = the player's own
 * (file `designs`), TM_COATS.. = a ready coat of pearl or colour shift, 0x80000001.. = other players' (tm_designs.cpp). A number stands for ONE finished picture: changed and put on again = a new number. */
#include <cstdint>
#include <string>
#include "ppu_recomp.h"

constexpr uint32_t TM_DESIGN_TEXT_ONLINE = 0x00EEF200u;      /* ..EEF5FF memory of the program that nobody uses: texts of tm_designs.cpp */
constexpr uint32_t TM_DESIGN_TEXT_MENU = 0x00EEF600u;        /* ..EEFBFF texts and rows of tm_designs_menu.cpp */

/* Ready coats: eight mixtures of colour shift, eight of pearl, for every car whose two paint files are here. Nobody has to open the launcher's Paint Shop for them. */
constexpr unsigned TM_DESIGN_CARS = 128u;      /* 900 + row, row 0..127 (tm_newcars.h) */
constexpr int TM_COATS = 990000000;      /* + 100 * (car - 900) + which one; the launcher knows the number, too (PaintStore.cs) */

struct TmDesign { int number; uint32_t car; char name[25]; uint8_t k1[3], skin, k2[3], wheel[3], look[16]; std::string colour, finish, cdz; };      /* k1, skin, k2, wheel: the factory look beneath it; look: bytes 8 to 23 of the .cdz; the three files with their whole paths */

/* ---- the store of the player's own designs: tm_designs_store.cpp. Any thread. Looks at the files again at most once a second ---- */
bool        tm_design_get(int design, TmDesign* out);                    /* false: there is none with this number (or its files are gone) */
int         tm_design_for(int seat, uint32_t veh);                       /* what this pad (0-3) wears on this car, 0 = factory paint */
void        tm_design_choose(int seat, uint32_t veh, int design);        /* remembers it and writes the file `chosen` */
int         tm_design_next(uint32_t veh, int design, int step);          /* the ring of this car: factory paint (0), then its designs, newest first, then the ready coats; step 1 or -1 */
bool        tm_designs_any(void);                                        /* there is something to choose besides factory paint: he has a design, for whatever car, and its pictures are here, or ready coats can be made */
/* the ready coats: tm_designs_coats.cpp. Any thread */
int         tm_coats_of(uint32_t veh);                                   /* how many there are for this car: 16, or 0 if its paint files are not here */
bool        tm_coats_any(void);
bool        tm_coat(int number, TmDesign* out);                          /* false: no number of a coat, or this car cannot have it. out may be null */
int         tm_design_ready(int design);                                 /* 1: its pictures are here (a design of his: always). 0: a ready coat that is being made now, half a second; ask again. Below 0: it cannot be made */
bool        tm_design_make(const TmDesign& d);                           /* the two pictures out of the .cdz, for one that has only that (a paint job out of the Showcase). Half a second; only the store's thread */
std::string tm_design_file(int design);                                  /* its file for others (.cdz), or empty */
bool        tm_design_chose(int seat, uint32_t veh);                     /* he has decided about this car himself: there is a line in `chosen` for it, also one with 0. For the guests of a split screen, who else get the first player's paint */
void        tm_designs_last(uint32_t veh);                               /* the car of the first player in a match: file `last`, the paint shop opens with it */
uint32_t    tm_designs_changed(void);                                    /* another value than last time: list or choice is another one (launcher or game) */

/* ---- onto the car: tm_designs_car.cpp. The game's thread ---- */
bool        tm_design_put_on(ppu_context* ctx, int seat, uint32_t veh);  /* the car in the menus shows now what tm_design_for says. false: not possible in this frame, ask again in the next one */
void        tm_design_request(ppu_context* ctx);                         /* after 26CF3C (the request to the host): the design's factory look goes into the packet. r3-r7 as 26CF3C got them */

void        tm_designs_own_frame(ppu_context* ctx);                      /* once a frame, offline too (tm_online_frame, right after tm_notice_frame): list or choice has changed while the game runs -> the player's own cars follow */

/* ---- other players' designs: tm_designs.cpp ---- */
uint32_t    tm_design_of(uint32_t player, uint32_t veh);                 /* what the car of this player shows, 0 = factory paint, not here yet or switched off. Any thread, never waits */
void        tm_designs_show(bool all);                                   /* the setting "other players' designs". Any thread */
void        tm_designs_frame(ppu_context* ctx, uint32_t type);           /* once a frame from tm_online_frame; type: 1 = LAN (our online play), 0 = offline */

/* ---- elsewhere ---- */
bool        tm_designs_page_building(void);                              /* tm_designs_menu.cpp: the vehicle page makes its list (5F10B0: 5 places instead of 4) */
int         tm_tongue(void);                                             /* tm_prompts.cpp: the language of the game's texts: 0 French, 1 Spanish, -1 English */
std::string tm_root(void);                                               /* tm_pc_options_ui.cpp: the game's folder, ends with a backslash */
bool        tm_net_host(uint8_t ip[4]);                                  /* tm_online.cpp (lobby's; until the merge tm_designs_dev.cpp): the host of our room now. false: nobody. Only the thread of tm_online_frame */
bool        tm_newcar_there(uint32_t type);                              /* tm_newcars.h (cars'; until the merge tm_designs_dev.cpp): a car from 925 on whose files are on this PC. Any thread */

/* The renderer's numbers of a design (lv[4], render.md 5.1), the same for own and others' */
static inline void tm_design_params(const uint8_t b[16], float p[16])
{ for (int i = 0; i < 16; i++) p[i] = 0;
  if (b[9] == 1 || b[9] == 2) { p[9] = b[9]; static const uint8_t at[6] = { 12, 13, 14, 10, 11, 15 }; for (int i = 0; i < 6; i++) p[at[i]] = b[10 + i] / 255.0f; }      /* pearl and colour shift: the second and the third colour */
  p[0] = b[0] / 128.0f; p[1] = b[1] / 255.0f; p[2] = b[2] * 4.0f; p[3] = b[3] / 128.0f; for (int i = 4; i < 9; i++) p[i] = b[i] / 255.0f; }

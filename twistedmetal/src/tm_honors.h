// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// tm_honors.h: what the server gave to players by name: a ghost aura, a name that glows. Only the server says it (HONORS 0xAE, np_vlan_honors); nothing of it is ever believed from another game.
#pragma once
#include <cstdint>
struct ppu_context;
struct TmHonor { uint8_t aura, effect, speed, rgb[3][3]; };
bool tm_honor_of(const char* name, TmHonor* out);      // by a name that came from the server
int  tm_honors_aura(uint32_t place, uint32_t car);     // 0, else the kind: the driver at this place (0..17) of a match or a room, in this car (900..). Online, offline, tests: all in here
int  tm_honors_own(uint32_t car);                      // the same for the first player at this PC, for the vehicle page
void tm_honors_frame(ppu_context* ctx, bool menus);    // once a frame, from tm_online_frame, offline too
void tm_honors_page(ppu_context* ctx, uint32_t page, uint32_t pad, uint32_t car);      // end of follow() in tm_designs_menu.cpp; car 0: none is shown
extern struct TmAuraShown { uint32_t page, car, frame; int kind; } tm_aura_shown;      // what the vehicle page shows just now, for tm_aura.cpp; frame (0x0194B524): old = nothing

bool tm_honors_at(uint32_t place, TmHonor* out);        // the driver at this place of a match or a room: the server knows him, and he has something
bool tm_honors_have();                                 // the first player at this PC has an aura, on whatever car
bool tm_honors_wears(uint32_t car);                    // .. and wears it on this one
void tm_honors_wear(uint32_t car, bool on);            // his choice, kept and told to the server

// tm_honors_menu.cpp: names in the menus' films
void tm_honors_mark(ppu_context* ctx, uint32_t movie, const char* path, const TmHonor* h);      // behind the title's filling of the text field at `path` (without .DynText), each time it may have changed: this honor stands there now; nullptr: nobody's. Nothing at all happens to a field that never had one
bool tm_honors_any();                                  // somebody has a name that glows: without it nobody has to look
void tm_honors_marks_frame(ppu_context* ctx, bool menus);      // from tm_honors_frame

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The match HUD at the player's size and distances (PC SETTINGS, page HUD). The game draws it; the hooks in tm_hud.cpp give every part another place and size,
// worked out by tm_hud_layout. Design: our notes 2-4, the parts and their code: our notes.
#pragma once
#include <cstdint>
#include "tm_hud_layout.h"

struct ppu_context;
void tm_hud_start(void);                                        // takes the kept values, before the first frame
void tm_hud_set(int size, int sides, int topbottom);            // any thread; holds from the next frame on. Percent, tmhud::EDGE; what cannot be = the game's own
void tm_hud_frame(ppu_context* ctx);                            // the start of every frame
void tm_hud_preview(bool on);                                   // the page HUD lies over a match (true): the HUD is drawn although the match is paused
bool tm_hud_over_match(void);                                   // the pause page of a match is open. Any thread
double tm_hud_further(void);                                    // how far the sides of the HUD stand out from the game's own places, canvas units (LEFT AND RIGHT, only beside a wide picture's middle). From the title's drawing
tmhud::Scene tm_hud_picture(void);                              // players and shape of the game's picture just now. Any thread
// For parts of a match that another file draws (view: the player's): what is flat between the two goes with that corner of the HUD.
void tm_hud_group_begin(ppu_context* ctx, int view, tmhud::Group g);
void tm_hud_group_end(ppu_context* ctx);

// What the performance display has to know to keep clear of the HUD.
struct TmHudNow {
    uint32_t serial = 0;                                        // changes only when something below does
    tmhud::Scene scene; tmhud::Set set;                         // players, parts seen in this match, shape of the game's picture; the player's values
    unsigned shown = 0;                                         // views whose HUD is on the screen, one bit each
    int gone = -1;                                              // a view nobody plays in
    unsigned map = 0; double shape[4] = { 1, 1, 1, 1 };         // views with the big map up, width / height of the arena
    unsigned window[4] = {};                                    // small camera pictures of the game that are open: bits 1 << tmhud::Window, by view
    bool board = false;                                         // the page HUD lies over the match
};
void tm_hud_now(TmHudNow& now);                                 // any thread

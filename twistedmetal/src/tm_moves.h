// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The moves that take two buttons, or a flick, on the console, on one button of a controller or one key (input.cfg: TURBO, REVTURBO, LIGHTS ...): tm_moves.cpp. port = the controller. */
#include <cstdint>
struct ppu_context;
int  tm_mouse_layout(uint32_t port);                            /* tm_mouse.cpp: 0 classic, 1 right stick gas, 2 race; the helicopter has classic's weapons */
void tm_moves_look(uint32_t port, uint32_t look);               /* tm_rate.cpp, after every look at a pad: its amounts, +1 the first button */
bool tm_moves_twice(uint32_t port, uint32_t button);            /* the same: does this button count as tapped twice, because somebody holds the button for turbo? */
bool tm_moves_back(uint32_t port);                              /* he drives backwards: turbo is the reverse turbo then */
void tm_moves_hook(void);                                       /* once, when the loader has registered the game's functions */
void tm_moves_log(uint32_t port, uint32_t vehicle);             /* TM_POS_LOG=3: what the title was told, whenever it changes */

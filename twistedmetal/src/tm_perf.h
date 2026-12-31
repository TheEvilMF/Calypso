// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The performance display (PC SETTINGS, page HUD): frames a second, the slowest hundredth, a graph, load and memory in a corner of the window.
// Look, numbers and places: our notes 5. The renderer draws it (rsx_perf.h); a thread that is there only while it is on makes everything else.
#pragma once
#include <cstdint>
#include <string>
#include "tm_hud_layout.h"

void tm_perf_start(void);                                       // takes the kept values, before the window's first message
void tm_perf_set(const std::string& mode, const std::string& corner, const std::string& key);      // any thread, at once. As in Calypso.json: "fps", "top right", "F10"; what cannot be = off, top right, F10
bool tm_perf_on(void);
bool tm_perf_key(int vk);                                       // a key went down. true: it is the display's, and has switched it
bool tm_perf_key_free(int vk);                                  // the player's key map and the program leave it alone
const char* tm_perf_key_name(void);                             // the chosen one, "" = none
void tm_perf_wake(void);                                        // where it may stand has changed (tm_hud_now)
uint32_t tm_perf_plate(int view, tmhud::Box& plate);            // what it covers, in units of that player's view: texts of the moment step aside. A number that changes with it, 0 = it is not there

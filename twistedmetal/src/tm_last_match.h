// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The small file about the last match for the launcher (tm_last_match.cpp). */
struct ppu_context;
void tm_last_match_world(const char* next);         /* the title begins to load "match", "menus" or "film" */
void tm_last_match_frame(ppu_context* ctx);         /* every frame of a running match */

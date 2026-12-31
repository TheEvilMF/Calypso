// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* ELECTRIC CAGE on the pages: the room's settings (tm_cage_page.cpp), the texts and the list of games (tm_cage_words.cpp). The ring itself: tm_cage.h. */
#include <cstdint>
struct ppu_context;

/* The page GAME ROOM; called from tm_bots.cpp, which has the page's functions. */
void tm_cage_page_built(uint32_t page);                      /* behind 00433E50: the 8th GAME TYPE, on CREATE GAME and in SETTINGS */
void tm_cage_page_before(ppu_context* ctx, uint32_t page);   /* before the title looks at the rows: the maps of the type */
void tm_cage_page_as_dm(uint32_t page);                      /* from here on the title sees DEATH MATCH ... */
void tm_cage_page_back(ppu_context* ctx, uint32_t page);                    /* ... to here */
bool tm_cage_page_chosen(uint32_t page);                     /* the row says ELECTRIC CAGE */
void tm_cage_page_filled(ppu_context* ctx, uint32_t page, uint32_t from);   /* behind 0043B900, called from there: the rows have the room's settings */
void tm_cage_page_taken(ppu_context* ctx, uint32_t page, bool cage);           /* behind 0044D0A4: the room has the rows' settings */
void tm_cage_page_head(uint32_t page);                       /* once a frame: the head of the page names the type anew when it has changed */
void tm_cage_page_host();                                    /* the host in his room, a few times a second: only a whole map with areas */

/* The texts. */
enum { TM_CAGE_NAME, TM_CAGE_BEGIN, TM_CAGE_HINT, TM_CAGE_TEXTS };
uint32_t tm_cage_word(int which);                            /* UTF-16 in the title's memory, stays there */
uint32_t tm_cage_text(uint32_t from, uint32_t id);           /* the title asks (from: where) for text `id` of "trans": ours, or 0 */
bool tm_cage_game(uint32_t entry);                           /* a game in the online list is one */
uint32_t tm_text_own(const char16_t* text);                  /* tm_newcars_menu.cpp: a text of ours without a number, stays for good */

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The two rows TIME OF DAY and WEATHER on the pages where a match is made ready (tm_sky.h): GAME SETUP for one, two and four players (tm_sky_rows.cpp), the settings of a room (tm_bots.cpp). BCUS98106 1.06. */
#include <cstdint>
#include <vector>
#include "tm_sky.h"

enum { TM_SKY_HOUR_ROW, TM_SKY_KIND_ROW, TM_SKY_ROWS };
constexpr int TM_SKY_VALUES[TM_SKY_ROWS] = { WX_NIGHT + 1, WX_KINDS };
constexpr uint8_t tm_sky_chosen(int hour, int kind) { return tm_sky_byte(hour >= 0 && hour < TM_SKY_VALUES[0] ? hour : 0, kind >= 0 && kind < WX_KINDS ? TM_SKY_KIND_ORDER[kind] : 0); }      /* from the places in the two rows */
constexpr int tm_sky_place(int row, uint8_t b) { if (!tm_sky_known(b)) return 0; if (row == TM_SKY_HOUR_ROW) return tm_sky_hour(b); for (int i = 0; i < WX_KINDS; i++) if (TM_SKY_KIND_ORDER[i] == tm_sky_kind(b)) return i; return 0; }
/* Words in the title's memory. */
uint32_t tm_sky_label(int row);
uint32_t tm_sky_value(int row, int place);
uint32_t tm_sky_hint(int row);
constexpr int TM_SKY_HEAD = 126, TM_SKY_LIST = 133;      /* the room of the map's name in the head of the page GAME ROOM and in the list of games */
void     tm_sky_behind(uint32_t at, uint32_t name, uint8_t b, int most);      /* at (96 letters): the map's name on one line, and under it Night, Rain: the fields have room for two lines */

/* The film ui.gfx: a clip for each new row. _movie changes it and says for which pages it could; _lines: this film is the one the title gets. */
unsigned tm_sky_rows_movie(std::vector<uint8_t>& movie);
void     tm_sky_rows_lines(unsigned pages);
bool     tm_sky_rows_room();                                /* the settings of a room have a clip for a 52nd row */
/* While the title makes a page GAME SETUP. _more (005F10B0, by who asks): so many places more in its list; _here / _build (0035AE68, by who asks): all its rows are there. */
uint32_t tm_sky_rows_more(ppu_context* ctx);
constexpr bool tm_sky_rows_here(uint32_t from) { return from == 0x003EDF68u || from == 0x003F2CC8u || from == 0x003F93B8u; }
void     tm_sky_rows_build(ppu_context* ctx);

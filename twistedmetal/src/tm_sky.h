// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* TIME OF DAY and WEATHER of a match (our notes). Looks and sound only. BCUS98106 1.06.
 * tm_sky.cpp: the choice, the room, the clock. tm_sky_light.cpp: light, sky, haze, lamps, the cars' mirror picture. tm_sky_snow.cpp: the snow of Metro Square that goes. tm_sky_sound.cpp: the sounds.
 * tm_sky_rows.cpp, tm_bots.cpp, tm_lobby.cpp: the rows in the menus and the words in the room list. The renderer reads rsx_weather.h.
 *
 * The choice is ONE BYTE: the lowest two bits the time of day (0 as made, 1 day, 2 night), the upper half the weather (0 as made, 1 clear, 2 rain, 3 fog, 4 snow). 0 = as made = nothing is touched.
 * In the match's rules (record 0x0B) the two bits between them belong to others (0x08: the host locks vehicle and sidearm). */
#include <cstddef>
#include <cstdint>
#include "rsx_weather.h"
struct ppu_context;

constexpr uint8_t tm_sky_byte(int hour, int kind) { return (uint8_t)(hour | kind << 4); }
constexpr int tm_sky_hour(uint8_t b) { return b & 3; }
constexpr int tm_sky_kind(uint8_t b) { return b >> 4; }
constexpr bool tm_sky_known(uint8_t b) { return !(b & 12) && tm_sky_hour(b) <= WX_NIGHT && tm_sky_kind(b) < WX_KINDS; }      /* anything else counts as 0 */
constexpr uint8_t tm_sky_heard(uint8_t b) { return tm_sky_kind(b) == 5 ? (uint8_t)((b & 15) | WX_RAIN << 4) : b; }      /* 5 was STORM: from whoever still says it, it is RAIN */
const char* tm_sky_hour_word(int hour);      /* "AS MADE", "DAY", "NIGHT" */
const char* tm_sky_kind_word(int kind);      /* "AS MADE", "CLEAR", "RAIN", "FOG", "SNOW" */
/* Behind a map's name in a list: "NIGHT, RAIN", "DAY", "SNOW"; empty for 0. Returns `out`. */
const char* tm_sky_words(uint8_t b, char* out, size_t cap);
constexpr int TM_SKY_KIND_ORDER[WX_KINDS] = { WX_AS_MADE, WX_CLEAR, WX_RAIN, WX_FOG, WX_SNOW };      /* the order in the row WEATHER */

/* The pages for one, two and four players at one PC: what they show and what the next match there will have. The page's DEFAULT sets 0. */
uint8_t tm_sky_row();
void    tm_sky_row(uint8_t b);
/* An online room. tm_sky_room: what its rows show, for the host (his newest choice) and for guests (the host's). tm_sky_host: the host has chosen; it goes to everybody with the match's rules (record 0x0B, tm_eighteen_net.cpp),
 * but only while he is in the room (a match that runs keeps its own). A new host goes on with it. A new room begins with AS MADE. For the room list (byte 0x5D of the room's info): tm_sky_room(). */
uint8_t tm_sky_room();
void    tm_sky_host(uint8_t b);
bool    tm_sky_level(uint32_t level);        /* may this level be played by another hour? Not the training (0), the bosses (10, 13) */

/* What is in force now, for any thread: as g_wx in the renderer (rsx_weather.h). */
rsx_weather tm_sky_now(); rsx_weather tm_sky_next();      /* next: what the level will be that is loaded now or next; its first files are read before it is there */


/* tm_eighteen_net.cpp: the byte in the record of the rules, out and in. */
uint8_t tm_sky_record();
void    tm_sky_record(uint8_t b);
void tm_sky_install();                       /* hle_extra.cpp, once: the hooks */
void tm_sky_frame(ppu_context* ctx);         /* hle_extra.cpp, at the beginning of every frame of the title, behind tm_online_frame */

/* The parts, all on the title's thread. w: what is in force. before / behind: around the title's own start of a level (0x00210980), where it sets its lights, reads the sky, the .ltn file and starts the falling snow; `object` is its argument.
 * They are called for EVERY level, also with hour 0 and kind 0 (then: put back what the title does not set itself, and touch nothing else). frame: in every frame while a level is there. end: the level is gone, or its loading was broken off. */
void tm_sky_light_install();
void tm_sky_light_before(ppu_context* ctx, uint32_t object, const rsx_weather& w);
void tm_sky_light_behind(ppu_context* ctx, uint32_t object, const rsx_weather& w);
void tm_sky_light_frame(ppu_context* ctx, const rsx_weather& w);
void tm_sky_light_end(ppu_context* ctx);
void tm_sky_light_live(rsx_weather& w);      /* our own tests: hour and weather changed in the running match */
void tm_sky_snow_before(ppu_context* ctx, uint32_t object, const rsx_weather& w);      /* w.no_snow: Metro Square and Museum Massacre without their own snow */
void tm_sky_snow_behind(ppu_context* ctx, uint32_t object, const rsx_weather& w);
void tm_sky_snow_frame(ppu_context* ctx, const rsx_weather& w);
void tm_sky_snow_end(ppu_context* ctx);
void tm_sky_flakes_behind(ppu_context* ctx, uint32_t object, const rsx_weather& w);    /* tm_sky_flakes.cpp: the title's own falling snow (0x005AA208) with WEATHER SNOW on every map */

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* LOCK VEHICLE & SIDEARM, a rule of the host of an online room: with it on, the vehicle and the sidearm somebody starts his first life of a match with stay his until this match is over. Off unless the host turns it on. tm_lock.cpp. */
#include <cstdint>
#include <vector>
struct ppu_context;

constexpr uint8_t TM_LOCK_BIT = 0x08u;      /* in the byte with time of day and weather (tm_sky.h leaves it free): record 0x0B +3, a room's line in the online list 0x5D */
bool    tm_lock_room();                     /* what the room says, for its pages: the host's choice */
void    tm_lock_host(bool on);              /* the host chose; the room has it while nobody plays */
uint8_t tm_lock_record();                   /* the bit for record 0x0B and the list */
void    tm_lock_record(uint8_t b);          /* a guest hears the host's byte */
void    tm_lock_frame(ppu_context* ctx);    /* once a frame, in menus too; behind tm_online_frame (who is the host) */

enum { TM_LOCK_LABEL, TM_LOCK_OFF, TM_LOCK_ON, TM_LOCK_HINT, TM_LOCK_HEAD, TM_LOCK_PICK, TM_LOCK_WORDS };
uint32_t tm_lock_word(int which);           /* words in the title's memory */
void     tm_lock_head(ppu_context* ctx, uint32_t page);      /* once a frame: the page GAME ROOM */
void     tm_lock_movie(std::vector<uint8_t>& movie);         /* the film ui.gfx: a text in the strip of that page */

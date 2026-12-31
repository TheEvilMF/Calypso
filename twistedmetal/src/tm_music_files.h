// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The player's own music on Linux. The game is a Windows program there and Wine knows no music players; the desktop does (MPRIS),
 * and the launcher, a Linux program that stays while the game runs, asks it. Between the two lie two small files in cache\music:
 *
 *   now.txt   the launcher writes it: what plays. The game reads it four times a second.
 *   do.txt    the game writes it: whether it wants to know, how loud the player shall be, and the last things asked for, each with
 *             a number, so that nothing is lost and nothing done twice.
 *
 * Both begin with "calypso 1" and the number of this run of the game, are lines of one word, a blank and the rest, UTF-8, and are
 * put in place whole (written beside, then renamed). The launcher's side: launcher\Linux\Players.cs. Titles come from strangers:
 * tm_music.cpp cleans them like those of Windows, and no path is ever made of them.
 */
#include <cstdint>
#include <string>

bool tm_music_by_files(void);                     /* under Wine; tests: TM_MUSIC_FILES=<folder> */

struct TmMusicHanded {
    enum Side { WAITS, NOBODY_THERE, NO_DESKTOP, HERE } side = WAITS;      /* no answer yet; no launcher; the launcher finds no way to the desktop's players; all well */
    unsigned player = 0;                          /* another number with every other player, 0: none */
    bool plays = false, loud = true;
    std::string id, name, title, artist;
    unsigned picture = 0;                         /* cache\music\picture_<n>, 0: none */
    unsigned opened = 0; char how = 0;            /* the number of the last "open" that is through: o(k), n(o app), f(ailed) */
};
const TmMusicHanded& tm_music_handed(void);       /* reads it; the music's thread only, as all below */
unsigned tm_music_hand(const std::string& what);  /* "play", "pause", "next", "back", "open", "open playlist:..."; its number */
void tm_music_hand_loud(int percent);             /* stays so until something else is said; the launcher fades */
void tm_music_hand_off(void);                     /* the game does not want to know any more: the player gets his volume back */
std::string tm_music_handed_picture(unsigned n);  /* the file */

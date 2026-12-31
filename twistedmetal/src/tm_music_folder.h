// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The player's own songs from a folder on this PC (tm_music_folder.cpp): the game plays them itself, with Windows' own decoders, into
 * the title's sound. tm_music.cpp steers it exactly as it steers Spotify; nothing of it leaves this PC.
 */
#include <string>
#include "tm_music.h"

/* CANNOT: this Windows has no Media Foundation. LOOKING: goes through the folder. GONE: it is not there (a stick that was pulled out).
 * EMPTY: no songs in it. BROKEN: none of its songs could be played so far. In the last three it goes on looking. */
enum TmFolderSide { TM_FOLDER_OFF, TM_FOLDER_CANNOT, TM_FOLDER_LOOKING, TM_FOLDER_GONE, TM_FOLDER_EMPTY, TM_FOLDER_BROKEN, TM_FOLDER_READY };
struct TmFolderNow {
    TmFolderSide side = TM_FOLDER_OFF; bool plays = false;
    unsigned song = 0;                            /* another number with every song that begins */
    std::wstring title, artist; TmMusicFile picture;
};

bool tm_folder_offered(void);                     /* not under Wine */
bool tm_folder_can(void);                         /* Windows' decoders are there */
std::wstring tm_folder_path(void);                /* the folder the player has chosen; without one Windows' own music folder; "" = there is none */
bool tm_folder_chosen(void);                      /* he has chosen one himself */
bool tm_folder_keep(const std::wstring& folder);  /* that one from now on (Calypso.json). false: it could not be written */

void tm_folder_play(const std::wstring& folder, bool shuffle);      /* begins, or takes another folder or order while it runs. At once back, as all here */
void tm_folder_stop(void);
void tm_folder_again(void);                       /* he has chosen it once more: maybe there are new songs in it */
void tm_folder_leave(void);                       /* the game ends: the song and its place are kept */
TmFolderNow tm_folder_now(void);
void tm_folder_run(bool on);                      /* false: paused */
void tm_folder_step(TmMusicDo what);              /* next, back: plays, even when it was paused */
void tm_folder_loud(float share);                 /* 0..1, goes there smoothly */

/* Windows' window for choosing a folder, over the game's own. done: on a thread of its own, with "" when he has closed it. false: one is open already. */
bool tm_folder_choose(void (*done)(const std::wstring& folder));

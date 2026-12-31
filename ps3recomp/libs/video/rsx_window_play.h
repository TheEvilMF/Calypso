// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the window while playing (rsx_window_play.c): the game goes on while Windows holds the window's thread, and a
 * borderless window keeps to its screen.
 *
 * Two calls, both on the thread that owns the window:
 *   window procedure, first line:        if (rsx_window_play(hwnd, msg, wp, lp)) return 0;
 *   instead of the PeekMessage loop:     if (rsx_window_pump() != 0) return -1;        (-1: WM_QUIT came)
 */
#ifndef PS3RECOMP_RSX_WINDOW_PLAY_H
#define PS3RECOMP_RSX_WINDOW_PLAY_H
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
int rsx_window_play(HWND w, UINT msg, WPARAM wp, LPARAM lp);
int rsx_window_pump(void);
#ifdef __cplusplus
}
#endif
#endif
#endif

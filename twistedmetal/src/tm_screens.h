// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The screens of this PC, the rate one of them runs at, and the note that says which rate is ours. Shared by the game
 * (tm_display.cpp) and by calypso_pc.exe, which puts the screen right when the game could not.
 *
 * A rate of ours is never written into Windows' settings (no CDS_UPDATEREGISTRY) and the size is never touched: the way back
 * is "no mode of ours", and after a power cut there is nothing to put right.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>

struct TmScreen {
    std::string id;           /* this monitor at this socket, the same after a restart (\\.\DISPLAY2 is not) */
    std::string name;         /* as Windows calls it, UTF-8; "(1)", "(2)" from left to right when several have the same name */
    std::wstring device;      /* \\.\DISPLAY1 */
    int x = 0, y = 0, w = 0, h = 0, hz = 0, windows_hz = 0;      /* place, size, the rate it runs at, the rate in Windows' settings */
    bool primary = false;
    std::vector<int> rates;   /* what it can do at this size, highest first */
};
std::vector<TmScreen> tm_screens(void);

/* These take no memory and no lock: also for a program's last moments. */
int  tm_screen_hz(const wchar_t* device, bool in_windows);      /* now, or in Windows' settings; 0 = no such screen */
bool tm_screen_at(const wchar_t* device, int hz);               /* it runs at this rate now: a television's 60 may be Windows' 59 */
bool tm_screen_can(const wchar_t* device, int hz);              /* asks Windows; nothing changes */
bool tm_screen_change(const wchar_t* device, int hz);           /* 0 = as in Windows' settings. true: it runs at this rate now */

/* The note: %LOCALAPPDATA%\Calypso\screen_<pid>.txt, "device rate". It is there as long as the game <pid> has a rate of its own. */
bool tm_note_write(DWORD pid, const wchar_t* device, int hz);
void tm_note_remove(DWORD pid);
void tm_note_settle(DWORD pid);      /* that game is gone: back to Windows' rate when the screen still runs at the noted one, and the note goes */
int  tm_notes_settle(void);          /* the same for every game that is gone; how many there were */

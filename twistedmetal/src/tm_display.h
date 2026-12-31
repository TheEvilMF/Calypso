// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The screen the game is on and the rate it runs at while the game covers it: changes, the question KEEP IT?, the way back
 * (tm_display.cpp). The functions only say what is wanted; everything that makes a screen go dark for a moment happens in a
 * thread of its own.
 */
#include "tm_screens.h"

std::vector<TmScreen> tm_display_screens(void);      /* the main one first; asked once, and again when Windows says that something has changed */
bool tm_display_here(TmScreen& s);                   /* the one the game is on */

int  tm_display_rate(void);                          /* the rate chosen for this screen, also while it is being tried; 0 = as in Windows */
void tm_display_want(int hz);                        /* tries it a second after the last call, then asks; a yes is kept in Calypso.json */
std::string tm_display_rate_off(void);               /* why it cannot be changed now; "" = it can */
std::string tm_display_screen(void);                 /* the chosen screen's id, "" = the main one */
void tm_display_go(const std::string& id);           /* moves the game there, then asks */
void tm_display_pulled(int w, int h);                /* the window has got this size by hand: kept for the next start */

bool tm_display_asks(int& seconds, float& left, std::wstring& now_line, std::wstring& back_line);      /* the question, for the page that shows it: seconds left, the part of them, its two sentences */
void tm_display_shown(int overlay);                  /* the number of the first picture that shows it: the ten seconds begin with the frame it is in */
void tm_display_answer(bool keep);

void tm_display_msg(HWND w, UINT msg, WPARAM wp);    /* the window's thread, for every message */
void tm_display_back(void);                          /* Windows' own rate again: the end of the program, also a crash. No lock, no memory, any number of times */

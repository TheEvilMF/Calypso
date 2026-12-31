// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* The mouse as a pointer on the program's own pages (tm_pointer.cpp) and in the game's menus (tm_menu_pointer.cpp). */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
struct ppu_context;
struct TmDid { enum What { MOVED, LEFT, RIGHT, WHEEL } what; float x, y; int notches; ULONGLONG at; };      /* something the mouse did. notches: up is positive */
bool tm_pointer_msg(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT* answer);      /* every message of the game's window, on its thread; true: dealt with, *answer goes back to Windows */
bool tm_pointer_menu(TmDid* d);      /* once a frame from a page of the game's that takes the mouse, and again until it says no: the next thing the mouse did there, in units of the stage (1280x720) */
bool tm_pointer_ours(void);          /* something of ours is on the screen */
#define TM_QUESTION_POINTER 1
bool tm_question_pointer(ppu_context* ctx, uint32_t page);      /* tm_menu_pointer.cpp: once a frame with the page on top (5DD434); true: it is a question or a box, and has had the mouse */
bool tm_match_halted(void);          /* the match stands still */
bool tm_match_menu(void);            /* a menu lies over the match, the title's or ours */
bool tm_pointer_held(ULONGLONG at);      /* was the left button down then: for a move that pulls something */
void tm_pointer_press(uint16_t button, bool as_long);      /* a button of the first pad, B_ as in tm_page.h. as_long: as long as the mouse's button is down */
void tm_pointer_tick(bool up);      /* with every report of the first pad and while a dialog waits, the pages' lock held. up: something of ours is on the screen */

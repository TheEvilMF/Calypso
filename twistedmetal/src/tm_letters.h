// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* A line of text and the letters to write it with: for a controller, the mouse and the keyboard alike. What stands around it (the head, a line that says something, the box) is the page's that has it: tm_ask.cpp, tm_name.cpp.
 * It knows no lock and no thread: whoever has it does. */
#include "tm_page.h"

struct TmLetters {
    enum Is { NOTHING, MOVED /* to be drawn anew */, CHANGED /* the text, too */, DONE, BACK };
    enum { MOST = 32 };
    void open(uint32_t most, bool a_name, bool hidden, const wchar_t* begin = L"");      /* a_name: letters, digits, - and _ only, large and small; else large ones, some signs and SPACE, and whatever the keyboard writes. hidden: dots */
    void clear();                                                                         /* the text, also where it lay */
    Is pad(uint16_t hit);
    Is key(unsigned c, bool again);
    Is point(float x, float y, bool click);
    void draw(Pen& p, float y) const;                                                     /* the field at y, the letters from y + 86 on, so that a line of the owner's has room at y + 60 */
    float height() const { return name ? 264.0f : 308.0f; }                              /* down to the end of the letters */
    void hints(Pen& p, const Names& n, float y) const;                                    /* the last line, centred */
    wchar_t text[MOST + 1] = {}; uint32_t n = 0;
private:
    Is add(wchar_t c); Is take(); Is press();
    uint32_t limit = MOST; bool name = false, secret = false, lows = false; int at = 0; mutable float top = 0;      /* at: the chosen one of the letters; top: where they were drawn */
};
/* A question with two answers beside each other; the first one is on the left. */
void tm_two_answers(Pen& p, const wchar_t* left, const wchar_t* right, bool is_left, float y);
int  tm_answer_at(float x, float y, float at_y);      /* 0 the left one, 1 the right one, -1 none */

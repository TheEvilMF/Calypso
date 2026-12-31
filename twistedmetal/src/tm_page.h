// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * The pages of PC SETTINGS: what a page is made of, for the files that fill one (tm_rows_*.cpp) or lay a page of their own over
 * it. tm_pc_options_ui.cpp draws them, takes the presses and keeps the files; tm_page_draw.h has the letters, strokes and keys.
 *
 * A file adds its rows by itself, nothing else has to know it:
 *     static const TmPageRows rows(TM_PAGE_EFFECTS, 0, [](Tab& t) { t.rows.push_back({ false, "glow", L"GLOW", ... }); });
 * Everything given to a page (apply, off, tag, look, side ...) is called with the pages' lock held; the lock is one thread's own, so
 * every function here may be called from there. Never wait there for the window's thread or the renderer's.
 */
#include "tm_page_draw.h"

enum TmPage { TM_PAGE_DISPLAY, TM_PAGE_HDR, TM_PAGE_GRAPHICS, TM_PAGE_EFFECTS, TM_PAGE_HUD, TM_PAGE_CONTROLLER, TM_PAGE_KEYS, TM_PAGE_MUSIC, TM_PAGE_VOICE, TM_PAGE_GAME, TM_PAGES };      /* from left to right; a page without rows is not shown. At most 8 rows */

struct Choice { std::string val; std::wstring text, help = L""; };      /* val: as it stands in the file ("\"auto\"", "true", "2"); help: instead of the row's */
struct Row {
    bool cfg;                                         /* kept in input.cfg; else in Calypso.json */
    std::string key;                                  /* its name there; "" = kept nowhere (a preset, a row that opens something) */
    std::wstring label;
    std::vector<Choice> c;
    int def;                                          /* the default's place in c; -1 = DEFAULTS leaves the row as it is */
    std::wstring help;
    bool live;                                        /* works at once; else the row says NEXT START when it is not what the game runs with */
    std::function<void(const Row&)> apply = nullptr;            /* after a change; the value is in the file already */
    std::function<std::wstring(const Row&)> off = nullptr;      /* why it cannot be changed now, "" = it can: the row is grey, can be chosen, and the help line says this */
    std::function<std::wstring(const Row&)> tag = nullptr;      /* a small word at the right: BEST FOR THIS PC */
    std::function<void()> act = nullptr; std::wstring verb = L"OPEN";      /* the row opens something: CROSS does it, and is called verb in the last line */
    std::function<void(uint16_t)> turn = nullptr;               /* the row steers something: left, right and CROSS (B_...) go to it, and verb says what they do */
    std::function<void(Row&)> look = nullptr;                   /* before it is drawn and before it is changed: brings c and cur up to date with the world */
    int cur = -1; std::string start = "";                       /* cur: the chosen one of c, -1 = what the file says; start: what the game runs with */
    bool pale = false;                                          /* of no effect just now, but free to change: dim until it is chosen */
};
struct TmDraw { Pen& p; const Names& names; const Row& row; bool covered; };      /* row: the chosen one; covered: a dialog stands over the page */
struct Tab {
    std::wstring name; std::vector<Row> rows;
    float right = 927;                                          /* where the stroke behind the chosen row ends; 700 leaves room for something at x 742 */
    std::function<void(const TmDraw&)> side = nullptr;          /* what the page draws besides its rows */
    std::function<void(bool)> shown = nullptr;                  /* it comes up (true), it goes (false: another page, a page over it, closed) */
    std::function<bool(const TmDraw&)> whole = nullptr;         /* asked first: true = it has drawn itself and nothing else is drawn, not even the cover over the game */
};
struct TmPageRows { TmPageRows(TmPage page, int place, void (*add)(Tab&)); };     /* place: the order when several files have rows on one page */

Row* tm_row(const char* key);                                  /* the row with this key, on whichever page; nullptr when there is none */
std::string tm_row_val(const char* key);                       /* its value */
bool tm_row_set(const char* key, const std::string& val);      /* as if the player had chosen it: kept and applied. false: no such row or value */

/* A page that covers all of PC SETTINGS (CALIBRATE, CHANGE KEYS, MOVE THE HUD): opened by a row's act, closed with tm_page_over(nullptr). */
struct TmOver {
    virtual ~TmOver() {}
    virtual void draw(Pen& p, const Names& names) = 0;         /* everything; the picture is empty (the game shows through) */
    virtual void pad(uint16_t hit, uint16_t held) = 0;         /* pressed just now (arrows repeat; the left stick counts as arrows), and what is down; B_... below */
    virtual void tick() {}                                     /* with every report of the first pad, about once a frame; call tm_page_redraw when something has changed */
    virtual void closed() {}                                   /* it goes, for whatever reason */
    virtual void point(float x, float y, bool click) {}        /* the mouse moved to x, y (units of the page), or clicked there; the words of the last line (tm_page_hints) are dealt with already */
    /* only for one that tm_question gives, or that lies there alone */
    virtual bool types() { return false; }                     /* the keyboard writes: its keys are no buttons while this says so */
    virtual bool text(unsigned c, bool again) { return false; }      /* a letter of the keyboard, 8, 13 and 27 too; again: the key is held down. Any thread, under the pages' lock. true: taken */
};
void tm_page_over(TmOver* o);
bool tm_page_alone(TmOver* o, int port = -1);      /* the same over the title's menus, without PC SETTINGS under it (MODS): only this player moves it, tm_page_over(nullptr) ends it. false: something of ours is up */
bool tm_page_is_alone(void);
bool tm_page_covered(void);      /* a dialog, a text field or the question stands over the page: nothing may shine through it that the page's own picture does not have (the HDR steps' field) */
TmOver* tm_question(void);       /* the page that stands over everything, also when PC SETTINGS is closed: the question after a change of the screen (tm_rows_display.cpp), a text field or a question of ours (tm_ask.cpp), the player's name (tm_name.cpp). nullptr = none; asked with every report of the first pad */
enum : uint16_t { B_SELECT = 1 << 0, B_START = 1 << 3, B_UP = 1 << 4, B_RIGHT = 1 << 5, B_DOWN = 1 << 6, B_LEFT = 1 << 7, B_L2 = 1 << 8, B_R2 = 1 << 9, B_L1 = 1 << 10, B_R1 = 1 << 11, B_TRI = 1 << 12, B_O = 1 << 13, B_X = 1 << 14, B_SQ = 1 << 15 };

void tm_page_redraw(void);       /* any thread: draws what is up anew, when something changes by itself (seconds, a text) */
void tm_page_rebuild(void);      /* any thread: fills the pages anew, the same row stays chosen (another screen, HDR switched in Windows) */
bool tm_page_place(float x, float y, float w, float h, float out[4]);      /* a rectangle of the page in the window: left, top, right, bottom as fractions of it. false: no window */
void tm_page_backdrop(Pen& p, float left = 0.97f, float middle = 0.93f, float right = 0.55f);      /* the dark cover over the game, over the whole window */
void tm_page_head(Pen& p, const Names& n, const std::wstring& title, const std::vector<std::wstring>& tabs, int on, float size = 24, float gap = 34);      /* title and tabs */

/* What lies where on the page as it was drawn last, in its units: for the mouse. index: the page or row; BUTTON 0 = yes, OK, 1 = no; PRESS: what a click on a hint of the last line presses. */
struct TmSpot { enum Kind { TAB, ROW, LEFT, RIGHT, VALUE, BUTTON, PRESS } kind; int index; float x0, y0, x1, y1; };
const std::vector<TmSpot>& tm_page_spots(void);
void tm_page_unspot(void);       /* what has been drawn up to here cannot be reached: something of the page's own lies over it */
void tm_page_spot(TmSpot::Kind kind, int index, float x0, float y0, float x1, float y1);      /* for a page that draws rows of its own (Tab::whole) */
void tm_page_go(int tab, int row);          /* chooses a page (index of a spot) and a row; -1 = as it is */
void tm_page_press(uint16_t buttons);       /* as if they were pressed on the pad */
void tm_page_point(float x, float y, bool click);      /* the mouse on what is up (tm_pointer.cpp): over a row it chooses it, a click does what stands there */
void tm_page_hints(Pen& p, const std::vector<std::pair<Pen::Hint, uint16_t>>& l, float x = 110, float y = 661);      /* the last line; with each hint what a click on it presses, 0 = nothing */

/* The files. val as it stands in the file; "" = not there. */
std::string tm_setting(const char* key);                       /* Calypso.json */
bool tm_setting_set(const char* key, const std::string& val);
std::string tm_input_cfg(void);                                /* the whole of input.cfg ... */
bool tm_input_cfg_held(void);                                  /* it was not, that time: another program holds the file. A write is refused then */
bool tm_input_cfg_write(const std::string& text);              /* ... kept, and the game takes it over at once */
std::string tm_cfg_get(const std::string& text, const std::string& key);
void tm_cfg_set(std::string& text, const std::string& key, const std::string& val);
std::string tm_root(void);                                     /* the program's folder, with \ at the end */

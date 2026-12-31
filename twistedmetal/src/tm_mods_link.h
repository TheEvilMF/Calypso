#pragma once
/*
 * The page MODS: the game's side of the two files in mods\_hand. The game asks nobody on the internet, loads nothing and unpacks nothing: Calypso's launcher does (ModsHand.cs), or, when it is
 * closed, the same program without a window, started from here. do.txt says what was pressed, now.txt what there is. Whatever takes time (files, pictures, drawing the page) is done by a thread of its
 * own, never by the game's.
 */
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/* A mod that brings its own program: what it is (dll, game: it is played by itself; tool: it makes a mod's files, else a mod as all others; empty: no program), the Calypso it is made for when that is another one, how much of that has to be loaded for it. own: 1 it has a save of its own, 2 the same, and it starts as a copy of his. file, no: the file he is asked about, and yes counts for this one alone (one that is here: the newer one).
   hand: an older copy lies in Calypso's own folder, put in by hand. how: where it is in the game, or what comes first, in our own words. buttons: its other programs; first: the one of them to press before PLAY, as long as it was not used; needs: a match of his own game comes before that. */
struct TmModProgram { std::string kind; std::wstring made; int64_t load = 0; int own = 0, file = 0, no = 0; bool hand = false, needs = false; std::wstring how, first; std::vector<std::wstring> buttons; bool alone() const { return kind == "dll" || kind == "game"; } };
struct TmModWay { int file, no; int64_t size; std::wstring name, version, text; };      /* one of several files, or of several mods in one file */
struct TmModRow {      /* one of GameBanana's */
    int n, can /* 0 not looked at yet, 1 yes, 2 no: why */, have /* 1 it is here, 2 and on */, likes, files, textures; int64_t size; bool flashing, picture, balance; std::string why; std::wstring name, author, version, licence, same, text; std::vector<TmModWay> ways; TmModProgram program;
};
struct TmModMine {     /* one that is here */
    int n, files, textures; int64_t up_size, taken; bool on, up, ours /* from GameBanana */, gone, picture, balance; std::wstring folder, name, author, version, licence, same, text; TmModProgram program;
};
struct TmModJob { int n; std::string step /* wait load again check unpack calypso cars code house done failed */, why; int64_t done, total, need; std::wstring name; int64_t speed /* bytes in a second; 0 not known */; };
struct TmModsNow {
    enum { WAITS, HERE, NOBODY } side = WAITS;      /* NOBODY: no launcher there, and none that could be started */
    bool known = false;                             /* there has been an answer: what is on is known */
    std::string view = "newest", say = "ok"; bool busy = false, more = false; std::wstring words; int back = 0; unsigned done = 0;
    std::vector<TmModRow> rows; std::vector<TmModMine> mine; std::vector<TmModJob> jobs;
};
void tm_mods_link(bool open);                                 /* the page comes, it goes. What is being loaded then goes on, and a notice says how it ended */
std::shared_ptr<const TmModsNow> tm_mods_now(void);           /* never nullptr */
unsigned tm_mods_do(const std::string& what);                 /* "get 764765": its number; done >= that number: it was taken */
void tm_mods_restart(bool all_off);                           /* RESTART NOW: the launcher is told, then the game ends as with QUIT GAME (a save is written to its end). all_off: every mod off before */
void tm_mods_play(int n, const std::string& what);            /* PLAY on a mod with a program of its own ("" ), or another of its buttons (what stands on it): the launcher is told, then this game ends in the same way, and the launcher starts that one */
bool tm_mods_restarting(void);
void tm_mods_draw_soon(void);                                 /* the page is drawn anew by that thread */
/* The changes that are only there after a restart: other mods on than those this game began with, others first, or one of them renewed. */
bool tm_mods_changed(void);
bool tm_mods_began_with(const std::wstring& folder);
bool tm_mods_newer(const TmModMine& m);                       /* it was put in place after this game began: what runs is the one before */
/* One of a mod's pictures w x h pixels large, premultiplied BGRA; empty: not there (yet, then the page is drawn anew when it is). whole: all of it, else its middle. */
struct TmModPicture { int w = 0, h = 0; std::vector<uint8_t> px; };
std::shared_ptr<const TmModPicture> tm_mods_picture(int n, int w, int h, bool whole);

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Where every part of the match HUD stands for a size and two distances, and where the performance display finds its place among them.
// Rule and numbers: our notes (the drawings and the test over all settings use it). A change goes there first, then here; test: our notes.
// Lengths are canvas units: 720 = the height of a 16:9 window. Nothing in here touches the game.
#pragma once
#include <vector>

namespace tmhud {

struct Box { double x0, y0, x1, y1; };
struct Move { double s = 1, x = 0, y = 0; };      // X' = s * X + x, Y' = s * Y + y
inline Box moved(const Move& m, const Box& b) { return { m.s * b.x0 + m.x, m.s * b.y0 + m.y, m.s * b.x1 + m.x, m.s * b.y1 + m.y }; }
inline bool own_place(const Move& m) { return m.s == 1 && m.x == 0 && m.y == 0; }

// Corners; between two corners of a row; between two corners of a column.
enum Group { TL, TR, BL, BR, BC, TC, LM, RM, GROUPS };
// The first six are always there, the others are added by the kind of match. CLOCK (nuke) stands in place of TIMER; RESPAWNS and LIVES are the two lines of last man standing.
enum Part { RADAR, TIMER, DPAD, GUN, HEALTH, WEAPONS, LINE, LIST, LEADERS, TEAMS, OFFENSE, CLOCK, BOSS, RACE, CAGE, RESPAWNS, LIVES, PARTS };
// Texts of the moment.
enum Text { MSG_LEFT, HINT_LINE, MSG_RIGHT, HINT_RIGHT, KILL_STREAK, MSG_BARS, MSG_MIDDLE, TEXTS };

constexpr double EDGE = -100;                     // sides, tb: 0 .. 15 = percent in, -5 .. -95 = percent out, EDGE = out to the edge of the screen
struct Set { double size = 100, sides = 0, tb = 0; };
struct Scene {
    int lay = 1;                                  // players on this PC: 1, 2, or 4 for three and four
    unsigned parts = 0;                           // bits 1 << LINE and up: what the kind of match adds
    double wide = 1280, high = 720;               // the window; one of the two is the game's own
    double under = 0;                             // two players, ELECTRIC CAGE online: so much lower the leaders stand in the panel, the lines of the cage are over them
    double beyond_x() const { return lay == 1 ? (wide - 1280) / 2 : 0; }      // how far the screen goes on beside and above the player's view
    double beyond_y() const { return lay == 1 ? (high - 720) / 2 : 0; }
};

struct Places {
    struct Item { Part part; Group group; Box own, now; };
    Item item[PARTS]; int n = 0;
    Move t[GROUPS]; bool has[GROUPS] = {};        // no transform: nothing of the group is there, its texts stay where the game puts them
    const Item* find(Part p) const { for (int i = 0; i < n; i++) if (item[i].part == p) return &item[i]; return nullptr; }
};
Places hud_places(const Scene& sc, const Set& set, int view);
Box view_box(int lay, int view);                  // a player's part of the 1280 x 720 in the middle

// Two players: radar and lists of a player stand in the black panel beside his view (units of the whole picture).
struct Panel { Move t; Box radar, list; };
Panel panel_places(const Set& set, int view, double under = 0);

// The big map (the radar's fifth state) in the middle of the view; shape = width / height of the arena. back = how many eighths the HUD goes back towards the game's own places.
struct BigMap { int back; Set set; Places places; Move t; Box box, messages; };
BigMap with_map(const Scene& sc, const Set& set, int view, double shape);

// The game's own small camera pictures.
enum Window { W_SPECIAL, W_FACE, W_BOSS, W_MIRROR, W_WIDE_MIRROR, WINDOWS };
struct Shut : Box { bool stays = false, full = false; };      // stays: there as long as the player has it on; full: only the plate FULL keeps clear of it
Shut window_box(const Scene& sc, int view, Window w);

// The performance display: a line of small numbers or the plate. corner: left to right, then top to bottom.
enum Mode { M_OFF, M_FPS, M_LOWS, M_FULL };
enum Corner { C_TL, C_TR, C_BL, C_BR };
struct Spot { Mode mode = M_OFF; double x = 0, y = 0, w = 0, h = 0; Box box() const { return { x, y, x + w, y + h }; } };
struct Sizes { double w[4] = { 0, 66, 156, 216 }, h[4] = { 0, 17, 17, 156 }; };
int view_of(int lay, Corner c);                   // whose view a corner of the screen belongs to
// What it keeps clear of. dead: the view whose player has the box RESPAWN, gone: a view nobody plays in, -1 = none. map: views with the big map up (bits), shape: that of each.
std::vector<Shut> display_boxes(const Scene& sc, const Set& set, int dead = -1, int gone = -1, unsigned map = 0, const double* shape = nullptr);
// page: no HUD in that corner (a page of the game is open: give no boxes; the player there has the box RESPAWN): a line at the very edge.
Spot place_now(Mode m, Corner c, const std::vector<Shut>& boxes, const std::vector<Shut>& windows, const Scene& sc, const Set& set, bool page, const Sizes& sizes = {});

// Texts of the moment step aside for the display (plate, in units of the view).
struct Aside { double dx = 0, dy = 0; bool stuck = false; };
struct TextPlaces { Aside at[TEXTS]; };
TextPlaces text_places(const Scene& sc, const Places& p, const Box& plate);

}

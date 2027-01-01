// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * Cars that are added to the game. Which ones, and all that is said about them: tm_newcars_list.h, one row each. BCUS98106 1.06.
 *
 * A car's number is 900 + row, row 25..127: the tables and the ends of the game's lists are ours and have 128 rows (TM_ROW_* below, tools/post_lift.py, our notes), so one more needs no new game code. 916 and 906 are two
 * numbers inside the game's own for cars that never came, the tanker and the armoured car: from the time when the lists ended behind 927. Nothing goes by "925 + k": tm_newcar_type(k), tm_newcar_k(type).
 * A number this PC does not know (a newer version's car) drives as car 910 here, with his name and body; nobody can choose it.
 *
 * The player's record, the menus, the messages, the texts and the paint know a car by its own number. The vehicle in the match carries two:
 *   +0x68  the number in the car's file: that of a LENDER, a car of the game. All tables and switches of the program that go by it stay right.
 *   +0x6C  FAR + 8 k: the row of the program's own tables for the car's handling, wheels, camera .. It lands in memory nobody uses (tm_newcars.cpp fills it).
 * Two questions, never to be mixed up:
 *   who is it?                        tm_newcar_of(vehicle)     special attack, hits, health, names: the same on every PC
 *   does he wear our body here?       tm_newcar_body(vehicle)   paint, people, engine sound: only where the car's files are; without them it is the lender's body
 */
#include <cstdint>
#include <string>
#include "ppu_recomp.h"
#include "tm_guest.h"

#include "tm_newcars_list.h"

/* Rows. The pages, the messages and the saves know a car by his row = number - 900, a signed byte: 0..127 (a tool of ours). Everything that goes by a row has 128 places.
 * k = the place in our own list, only inside this program: k < tm_newcars_n the added cars this program knows (tm_newcars_list.h, and the stand-ins of a test); from there up to TM_NEWCARS_MOST one for every other row from 25 on:
 * a number this PC does not know (another version, a car from outside) is driven as car 910 with a name of its own, in no menu, never one of the game's tables with rows behind their end. */
constexpr uint32_t TM_ROWS = 128, TM_NEWCARS_MOST = 128, TM_NEWCAR_FAR = 0x1F880000u;      /* vehicle+0x6C = FAR + 8 k: with one step a car the short rows of one table met those of the next from the 26th car on; so none meet up to 128 */
constexpr uint32_t tm_newcar_far(uint32_t k) { return TM_NEWCAR_FAR + 8u * k; }
extern uint32_t tm_newcars_n;
#include "tm_eighteen.h"               /* TM_DRIVERS, cars in one match: everything of ours that has one entry a car or a driver takes this number */
uint32_t tm_newcar_type(uint32_t k);                   /* his number */
uint32_t tm_newcar_k(uint32_t type);                   /* ~0: a car of the game. Below tm_newcars_n: one we know; above: a number we do not know */
static inline bool tm_newcar_known(uint32_t type) { return tm_newcar_k(type) < tm_newcars_n; }
uint32_t tm_newcar_show(uint32_t k);                   /* the row of the menus' 3D world where his model stands at this moment; ~0: it is not there (tm_newcars_show.cpp: a model is read when somebody looks at the car) */
uint32_t tm_newcar_rows_end(void);                     /* the rows a page's list has: up to the last car we know, 28 at least */

struct TmNewCar {
    uint32_t type, k, lender;            /* his number | place in our list | the number in the car's files (vehicle+0x68) */
    const TmNewCarEntry* entry;          /* tm_newcars_list.h; a stand-in and an unknown number have that of another */
    uint32_t like;                       /* place of that entry: his rows and drawings; ~0: an unknown number, he has none */
    const char *file, *pre;              /* name of the files (8 letters at most) and of the paint files */
    int people; float size;              /* in the car; how big (the lender's row of 0xF519AC while they are made) */
    float health, recharge;              /* of the car; seconds of the special. NAN = the lender's */
    const char16_t* name;
    bool files;                          /* all of the car's files are on this PC and right */
    uint32_t ui_main, ui_video;          /* bytes of his ui/<file>.psarc in main memory (.ngp) and in video memory (.vram); 0 = no such file */
    bool test;                           /* a stand-in of TM_CAR_STANDINS */
};
const TmNewCar* tm_newcar(uint32_t type);              /* by the number: one of ours or one we do not know (files = false), else 0 */
const TmNewCar* tm_newcar_of(uint32_t vehicle);        /* by vehicle+0x6C, else 0: also on a PC without his files */
static inline const TmNewCar* tm_newcar_body(uint32_t vehicle) { const TmNewCar* c = tm_newcar_of(vehicle); return c && c->files ? c : nullptr; }
bool tm_newcar_there(uint32_t type);                   /* one of ours, with files */
bool tm_newcar_may(uint32_t type);                     /* he can be chosen and computer drivers get him: with files; in a test also one that is still out (TM_NEWCARS_ALL), then in his lender's body */
bool tm_newcar_ghost(uint32_t vehicle);                /* tm_newcars_special.cpp: he passes through everybody just now, and no hit counts (Spectre) */
bool tm_look_behind(uint32_t view);                    /* tm_look.cpp: the player of this part of the screen looks back just now */
bool tm_newcar_attacks(const TmNewCar* c);             /* tm_newcars_special.cpp: he has a special of his own, and it is built. false: his lender's */
extern bool tm_newcars_not_here;                       /* while this is true ours count as locked: the game's own paint shop opens and must not offer the numbers 916 and 906, which have rows there (ours are painted in the launcher) */
void tm_newcars_menu_paints(ppu_context* ctx);         /* tm_newcars_paint.cpp: orders that had no room in the mixer's list; each frame of the menus */
bool tm_newcars_menu_paint(ppu_context* ctx);          /* tm_newcars_paint.cpp, the first part of 3D354C (row, player), whose function is the paint shop's (tm_designs_car.cpp): true = a row of ours, all is done */
void tm_newcar_look(uint32_t k, uint8_t look[16]);     /* tm_newcars_paint.cpp: what belongs into player+0x128..0x137: car RGBA, skin RGBA, wheel RGBA, skin << 24 | record 28 << 16 | sticker << 8 | 0 */

/* A car's own numbers: tm_newcars_rows.inc, made by a tool of ours from handling_rows.json and driver/seats.json. A number that is not finite (NAN) = the lender's stays. */
struct TmNewCarRows {
    float health, recharge, size;                      /* 1CC9A8 | veh+0x3BBC | people */
    int ram_size;                                      /* 0xF473C4: 0..5 */
    float turbo_use, hack_time;                        /* 0xF4793C | 0xF479A0 */
    float explosion[8];                                /* 0xF47DF0 */
    float handling[16], wheels[36], feelers[16];       /* 0xF3AE08 | 0xF3B410 | 0xF3C960 */
    float camera[48];                                  /* 0xF382B8: 8 views of 6 numbers, +0 what it looks at, +0xC where it stands */
};
const TmNewCarRows& tm_newcar_rows(uint32_t k);
extern float (*tm_newcar_balance)(const char* name, float own, bool whole);      /* hle_extra.cpp: our names in a mod's balance.csv; what it says, else the own number */

/* ---- the parts: each has its own file and is started by tm_newcars_install() ---- */
void tm_newcars_install(void);                         /* once at the start, between tm_prompts_install and tm_mods_install */
void tm_newcars_pictures(unsigned (*add)(const char* dir));      /* once at the start, behind tm_mods_install, with the renderer's rsx_live_draw_add_textures: the first picture given wins, and that is a mod's */
void tm_newcars_frame(void);                           /* start of every frame, in the menus too */
void tm_newcars_menu_start(void);
void tm_newcars_paint_start(void);
void tm_newcars_crew_start(void);
void tm_newcars_sound_start(void); void tm_newcars_sound_hook(void);
void tm_newcars_announcer(ppu_context* ctx);             /* somebody has been destroyed in this moment (35AE68 with the words for it): the announcer names one of ours */
bool tm_newcars_announcer_file(const std::string& key, std::string& ours);      /* a file in the folder of another language that we only have in English: ours is this one */
bool tm_newcar_file(const std::string& key);             /* a file of our cars of this name is there */
void tm_newcar_special_start(void);
void tm_newcar_special_frame(void);
uint32_t tm_newcar_heard(uint32_t record, uint32_t bits);      /* tm_newcars_special.cpp: message 0x04 says a computer driver's car with five bits */
bool tm_newcar_clip(ppu_context* ctx, uint32_t vehicle, int clip, float place);      /* tm_newcars_loader.cpp: clip 24, 51 to 54, 74, 227 or 228 stands at this place, 0..1, this frame */
void tm_newcar_middle(ppu_context* ctx, uint32_t vehicle, float rear = .5f);      /* the same: springs of a pair of wheels between the first and the last axle, clips 41 and 42; each frame. rear: so much of the way to the last axle */
void tm_newcar_loader(ppu_context* ctx, uint32_t vehicle, float seconds, int clip, float phase);      /* tm_newcars_loader.cpp: Mr. Slam's boom and bucket, each frame; clip 0 = the driving pose */
/* The game's texts (35AE68, tm_newcars_menu.cpp): a text of our own for (set, number), "notrans" or "trans". Other groups add theirs with the same call. The text stays ours: it is copied into the game's memory once. */
void tm_text_add(const char* set, uint32_t id, const char16_t* text);
/* The game's text for (set, number) as an address, a UTF-16 text of the guest; ours included. */
static inline uint32_t tm_text(Frame& f, const char* set, uint32_t id)
{ const uint32_t a = f.local(0x80); uint32_t i = 0; for (; set[i] && i < 31; i++) vm_write8(a + i, (uint8_t)set[i]); vm_write8(a + i, 0); return f.call(0x0035AE68u, a, id); }

/* ---- memory of the program that nobody uses (REGISTER.md 4): only these places are ours ---- */
constexpr uint32_t TM_NC_SPECIAL = 0x00EE9800u;        /* ..EEAFFF tm_newcars_special.cpp */
/* 00EEBF00..EEBF1F is free again */
constexpr uint32_t TM_NEWCAR_UI_MAIN = 2000000u, TM_NEWCAR_UI_VIDEO = 8400000u;      /* the most a car's model for the menus may have, .ngp and the rest | .vram: six places for models still fit into the picture memory (tm_newcars_show.cpp). Up to 7300000 there are seven */
constexpr uint32_t TM_NC_FRAME = 0x00EEBF20u;          /* ..EEBFFF tm_newcars.cpp */
/* ---- the program's tables by row that were too short, moved (our notes; the addresses stand in the program's code: tools/post_lift.py). 128 rows each, a byte a row where nothing else is said ---- */
/* the same numbers: tools/post_lift.py, CARS */
constexpr uint32_t TM_ROW_LIMIT = 0x7F200000u;         /* u32: the rows of a list; +4 the last row; +8, +0xC the same for the game's own paint page */
constexpr uint32_t TM_ROW_READY = 0x7F200100u;         /* "this menu car has its paint" (FD7350) */
constexpr uint32_t TM_ROW_PAINTS = 0x7F200180u;        /* "he has paints" (17B989C) */
constexpr uint32_t TM_ROW_POSE = 0x7F200200u;          /* how he holds the side arm (F52384) */
constexpr uint32_t TM_ROW_MOST = 0x7F200280u;          /* a room's rules: how many may have him (1609142) */
constexpr uint32_t TM_ROW_FREE = 0x7F200300u;          /* any left, 2 a row: one a side (1609110) */
constexpr uint32_t TM_ROW_USED = 0x7F200400u;          /* how many have him, 2 a row (160931D) */
constexpr uint32_t TM_ROW_TIPS = 0x7F200600u;          /* u32 a row: number of tips (F45034) */
constexpr uint32_t TM_ROW_RIMS = 0x7F200C00u;          /* u32 a row, what 3D354C has ordered last: colour of the wheels (17B9980); 7F200800 of the car, 7F200A00 of the skin */
constexpr uint32_t TM_ROW_SKINS = 0x7F200E00u;         /* number of the skin (17B99E4) */
constexpr uint32_t TM_ROW_PORTRAITS = 0x7F201000u;     /* 0x18 a row (120D898) */
constexpr uint32_t TM_TEXT_SPECIAL = 40000u, TM_TEXT_TIPS = 41000u;      /* set "trans": the two specials of a car, + row; his tips, + 10 row + 0..3. The game's own 9903 + row and 17000 + 10 row for its 25 */
/* ---- ours by their address: no block of the program lies between 71000000 and 7FE00000, no window of the runtime (a tool of ours); the far rows of vehicle+0x6C take 7F13C788..7F154903 of it ---- */
constexpr uint32_t TM_NC_PAINT = 0x7F210000u;          /* ..7F2177FF 128 cars x 5 schemes x 0x30 */
constexpr uint32_t TM_NC_FILES = 0x7F217800u;          /* ..7F217FFF 128 x 0x10: file names */
constexpr uint32_t TM_NC_NAMES = 0x7F218000u;          /* ..7F218FFF 128 x 0x20: the names in 8-bit letters */
constexpr uint32_t TM_NC_RIMS = 0x7F219000u;           /* ..7F2191FF one colour a car: rims of a player whose body we do not have */
constexpr uint32_t TM_NC_FIVE = 0x7F219200u;           /* ..7F2197FF tm_newcars_special.cpp: names of hits and points of 929 to 933 */
constexpr uint32_t TM_NC_SOUND = 0x7F219800u;          /* ..7F219FFF 128 x 0x10 tm_newcars_sound.cpp */
constexpr uint32_t TM_NC_XFX = 0x7F21A000u;            /* ..7F21FFFF the same: crossfader files made shorter, 0x800 each */
constexpr uint32_t TM_NC_TEXTS = 0x7F220000u, TM_NC_TEXTS_END = 0x7F240000u;      /* the texts of tm_text_add */

static inline bool tm_is_number(float f) { uint32_t v; __builtin_memcpy(&v, &f, 4); return (v & 0x7F800000u) != 0x7F800000u; }      /* told by its bits, whatever the compiler thinks of NaN */
/* ---- calls with floats: Frame of tm_guest.h ---- */
static inline float tm_float(uint32_t a) { const uint32_t v = vm_read32(a); float f; __builtin_memcpy(&f, &v, 4); return f; }
static inline void tm_float(uint32_t a, float f) { uint32_t v; __builtin_memcpy(&v, &f, 4); vm_write32(a, v); }
struct FloatFrame : Frame {      /* f1.. are set before run() or call() and come back in f1 */
    using Frame::Frame;
    uint32_t callf(double f1, uint32_t fn, uint32_t a = 0, uint32_t b = 0, uint32_t d = 0, uint32_t e = 0) { c->fpr[1] = f1; return call(fn, a, b, d, e); }
    uint32_t callf(double f1, double f2, double f3, uint32_t fn, uint32_t a = 0, uint32_t b = 0, uint32_t d = 0, uint32_t e = 0) { c->fpr[1] = f1; c->fpr[2] = f2; c->fpr[3] = f3; return call(fn, a, b, d, e); }
    float f1() const { return (float)c->fpr[1]; }
};

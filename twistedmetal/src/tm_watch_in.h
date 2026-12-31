// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* Between the files of tm_watch*.cpp. BCUS98106 1.06. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "tm_guest.h"
#include "tm_eighteen.h"      /* 18 cars: how many places there are and where the tables stand that had to move */
namespace tm_watch_in {
constexpr uint32_t PLACES = TM_DRIVERS /* the title's own seat for one who watches comes behind them */, PEOPLE = TM_PLACES /* PCs in a room */, DRIVERS = TM_AT_CARS_SEATS, OWNER = TM_AT_OWNER, CLIENTS = TM_AT_CLIENTS, SIDES = TM_AT_SIDES, LAST_BOT = TM_E18_DOORS ? TM_AT_LAST_BOT : 0u;
constexpr uint32_t PLAYERS = 0x01695380u, P_SIZE = 0x200u, P_NAME = 0x0Cu, P_WIDE = 0x20u, P_SIDE = 0x50u, P_CAR = 0x104u, P_VEHICLE = 0x169u, P_STATE = 0x170u /* 12: in the match */, P_BITS = 0x17Cu,
    MOST = 0x016519DBu /* the drivers this room has room for, and one more */, BOTS = 0x016519EDu /* upper half: the last place of a bot, 0 none; 15 and more: LAST_BOT */, D_SIZE = 0x9550u, C_FOLLOWS = 0x10u, C_WHO = 0x8E94u /* 1 a person, 2 the computer, 4 out of the match */, C_THERE = 0x9549u, C_GONE = 0x954Au, VEHICLES = 0x012BB0F0u, V_NODE = 0x08u, V_MOST = 0x10u, V_HEALTH = 0x28u, V_TYPE = 0x68u, V_LOADED = 0x8Cu, V_ON_MAP = 0x4CE0u,
    STATE = 0x016084C0u /* 2 the room, 9 a match */, CLIENT = 0x0156CF24u /* 3 the room, 6 the match */, ME = 0x01695300u, LEVEL = 0x00F3EB44u, MODE = 0x016519D5u, CAMERA = 0x00FBCE40u /* the first player's */, ORDER = 0x015FBFECu /* the places, the best first */;
/* The places somebody can drive with: 0 to 14 in a room of up to 15 people (place 15 is the truck with health there), every place in a room of 16, 17 or 18. */
inline uint32_t drivers_most() { const uint32_t n = vm_read8(MOST) - 1u; return n > 15u && n <= PLACES ? n : 15u; }
inline bool seat(int i) { return i >= 0 && i < (int)drivers_most(); }
inline int last_bot() { const int n = vm_read8(BOTS) >> 4, w = LAST_BOT && n == 15 ? vm_read8(LAST_BOT) : 0; return w > 15 && w < (int)PLACES ? w : n; }
inline float vm_f32(uint32_t a) { union { uint32_t u; float f; } x; x.u = vm_read32(a); return x.f; }
inline uint32_t player(uint32_t i) { return PLAYERS + i * P_SIZE; }
inline uint32_t driver_of(uint32_t i) { return DRIVERS + i * D_SIZE; }
inline uint32_t vehicle(uint32_t i) { const uint8_t n = vm_read8(player(i) + P_VEHICLE); const uint32_t v = n < PLACES ? vm_read32(VEHICLES + 4u * n) : 0; return v >= 0x10000u && v < 0xC0000000u ? v : 0; }
inline bool is_out(uint32_t i) { return vm_read32(driver_of(i) + C_WHO) & 4u; }
inline bool on_map(uint32_t i) { const uint32_t v = vehicle(i); return v && vm_read32(v + V_LOADED) == 4u && (vm_read32(v + V_ON_MAP) >> 30 & 1u); }
inline float health(uint32_t v) { const float m = vm_f32(v + V_MOST), h = vm_f32(v + V_HEALTH); return m > 0 ? std::clamp(h / m, 0.0f, 1.0f) : 0; }
inline bool sides(int mode) { return mode >= 3 && mode <= 5; }
inline bool lives(int mode) { return mode == 1 || mode == 4; }
/* He has no life left. The title marks that (4) only on the PC his car belongs to; the others know his lives, which the host tells, and that he is gone. */
inline bool pool() { return vm_read8(MODE) == 4u && vm_read8(0x016519ECu) >> 2 & 1u; }      /* RESPAWNS RULE: SHARED TEAM POOL. Then his row holds his kills; the side has the lives, and is beaten below 0 */
inline bool lost_all(uint32_t i) { return is_out(i) || (lives(vm_read8(MODE)) && vm_read8(driver_of(i) + C_GONE) && (pool() ? (int32_t)vm_read32(SIDES + 0x54u * (vm_read32(player(i) + P_SIDE) & 1u)) < 0 : (int32_t)vm_read32(0x015FB624u /* his row of points */ + 0x54u * i + 0xCu) <= 0)); }
int my_place();      /* the first player's at this PC, -1 */

struct P3 { double x, y, z; };
inline P3 operator+(const P3& a, const P3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline P3 operator-(const P3& a, const P3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline P3 operator*(const P3& a, double k) { return { a.x * k, a.y * k, a.z * k }; }
inline double dot(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double len(const P3& a) { return std::sqrt(dot(a, a)); }

/* tm_watch_cam.cpp */
enum Way { CHASE, CLOSE, WIDE, ORBIT, FREE, WAYS };
struct Car { bool there = false; P3 at{}, nose{}, go{} /* feet a second */; double speed = 0, upright = 1 /* 0: on its side, -1: on its roof */; };      /* as the title's last picture has it */
const Car& car(int place);
int  followed();                               /* the place he looks at, -1 */
int  way();                                    /* how */
double pressed();                              /* seconds a wall holds the camera close to him */
bool last_picture();                           /* the match is over, its end is said over the last picture (state 12) */
void cam_end(ppu_context* ctx);                /* the match is over and its last picture still there: who has won */
bool tag_hidden(int place);                    /* the picture stands right behind that one: its name would lie over it */
const char* way_name(int way);                 /* CHASE, CLOSE, ... */
int  other(int from, int by);                  /* the next one there (1) or the one before (-1): people first, then the bots; -1 nobody */
void show(ppu_context* ctx, int place, int way, int foe);      /* from now on this one, so; foe: the other one belongs into the picture too, -1. A glide when he is near, else a cut */
double room_for(ppu_context* ctx, int place, int way, int foe);      /* how much of its way such a camera would have, 0..1: little = something stands before it */
double since_cut();                            /* seconds since the picture last went to somebody else or somewhere else */
void cam_frame(ppu_context* ctx, bool view);   /* once a frame */
/* asked for with a button, any thread */
void ask_step(int by), ask_way(), ask_free(), ask_director();
struct Sticks { float x = 0, y = 0, look_x = 0, look_y = 0, up = 0; bool fast = false; };      /* -1..1; y, look_y, up: + ahead, up, up */
Sticks sticks();                               /* tm_watch_keys.cpp */
/* tm_watch_director.cpp */
bool director_on(); void director_set(bool on);
void director_frame(ppu_context* ctx, double dt);      /* once a frame of a match he watches; it calls show() */
void director_reset();
/* tm_watch_draw.cpp */
int killer(int place);                         /* who has just blown up the one of this place, -1 */
void draw_frame(ppu_context* ctx, bool view);  /* once a frame, on every PC in the room: who watches is told to everybody */
/* tm_watch_keys.cpp */
enum : unsigned { SHOW_BOARD = 1, SHOW_NAMES = 2, SHOW_FEED = 4, SHOW_PLATE = 8, SHOW_ALL = 15, SHOW_MAP = 16 /* the small one in the corner */, SHOW_BIG_MAP = 32 /* not kept for the next time */ };
unsigned shown();                              /* what he wants to see now; 0: the clean picture */
unsigned hints_asked();                        /* another number each time he asks for the keys */
void keys_hook(), keys_frame(bool view);
}
void tm_watch_bots_hook(void), tm_watch_bots_die(bool on) /* testing */;      /* tm_watch_bots.cpp */

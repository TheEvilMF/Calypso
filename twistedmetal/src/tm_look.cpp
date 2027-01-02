// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Keyboard and mouse, in a car: moving the mouse sideways turns the view around the car (MOUSE MOVES on its first setting; MOUSE SPEED).
 *
 * Only the picture turns. The title's own camera stays in its place, a view's camera object, for everything that decides something with
 * it (shots through a sight, target choice, computer drivers, pedestrians). The turned one is laid over it only while the title draws
 * the scene, makes its particles, places the ears, and puts names, bars and marks over things; then the title's is put back.
 * What stands in front of the camera as part of the screen (health, turbo, the ring on the target) is drawn with a camera that keeps the
 * title's rows: the ring is moved to where its target is in the turned picture. Explosions, hits and sparks are made when either of the two
 * cameras sees their place (the title makes none that no view shows).
 *
 * Walls: the title has a wall test for the car's camera but never switches it on, because its camera follows the way the car came. The
 * turned one gets it: the same ray with a ball of the same size, passing over the same kinds of things.
 *
 * Ground: the title lets its camera sink into it. Every view behind a car, turned or not, goes through one rule against that, as the last step ("Out of the ground").
 *
 * To look back (REAR VIEW, a button that is held: cellPad.c; the title has none) is the same camera at 180 degrees, with a hard cut both ways. The aim stays ahead: only the picture turns.
 * It stands ahead of the car, where nobody has just driven free: with a wall there it comes nearer, higher over the roof, and looks out over the car instead of down at it; a house counts as a wall for it (the title's test lets it pass).
 * Every view of a split screen has a camera of its own here; the mouse is for controller 1's.
 *
 * The functions here are called directly by the title's code: tools/post_lift.py renames the originals to _lifted. Addresses: 1.06.
 * TM_CAMERA: free (default) = never below the ground nor inside a rock; ground = never below the ground; ps3 = as on the console.
 * TM_POS_LOG (testing): [camera] lines while a view stands higher or nearer than the title has it. 1 = [look] lines four times a second while the view is turned, 3 = with every frame. "wall 1" without "thin": the camera stands behind something.
 */
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_watch.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_newcars_hatch.h"
struct TmNewCar; const TmNewCar* tm_newcar_of(uint32_t vehicle);      /* tm_newcars.h: one of the added cars, else 0 */
#if __has_include("tm_rate.h")      /* the group rate's: the title's steps per picture go by time there, and so does the one here */
#include "tm_rate.h"
#include "tm_test_env.h"
#else
static double tm_rate_mix(double share) { return share; }
#endif
#include "../../ps3recomp/libs/input/cellPad.h"

void func_00672AC8_lifted(ppu_context* ctx);    /* draws the scene of every view, with the cameras made in the frame before */
void func_0010B79C_lifted(ppu_context* ctx);    /* makes this frame's cameras (4A78C), then the particles that face them */
void func_0004A78C_lifted(ppu_context* ctx);    /* (player views): the cameras of all views */
void func_00621EF8_lifted(ppu_context* ctx);    /* where the ears are and which way they point */
void func_000B4C98_lifted(ppu_context* ctx);    /* (a view's screen object): names, bars, marks and arrows over the view */
void func_001382B8_lifted(ppu_context* ctx);    /* (out, point, a view's screen object): a point of the world to the screen, or to its edge */
void func_000D6D60_lifted(ppu_context* ctx);    /* (ring, view, number, colour, show, out): the ring on a weapon's target */
void func_000ABAA8_lifted(ppu_context* ctx);    /* (screen part): the mark on the target of the car with the gunner */
void func_0099BD50_lifted(ppu_context* ctx);    /* (camera, v2: a ball, its middle and radius): 1 when some of it can be in the camera's picture */
bool tm_mouse_drives(void);                     /* tm_mouse.cpp */
void tm_sky_sound_update(ppu_context* ctx);                    /* tm_sky_sound.cpp: rain and wind */
void tm_music_before(void); void tm_music_after(void);          /* tm_music.cpp: the title's music while the player's own plays */
bool tm_mouse_page(void);
bool tm_mouse_car(uint32_t port);               /* the same for any controller, and not the mouse alone */
void tm_keep_view(bool before);                 /* tm_keep_view.cpp: the view he has chosen stays, around the function that makes the cameras */
void tm_wide_name(bool before, uint32_t out, bool answer);      /* tm_wide.cpp */
extern "C" int rsx_live_draw_tm_gpufx(void);    /* rsx_live_draw.c: effects on the graphics card */

namespace {
/* A player's view: what it is (1 = behind a car), its screen object, its camera behind the car; the views' camera objects. */
constexpr uint32_t VIEWS = 0x00FBB010u, VIEW_SIZE = 0x24A0u, VIEW_KIND = 0x24A0u, VIEW_SCREEN = 0x9F0u, VIEW_CAR_CAMERA = 0x1E30u;
constexpr uint32_t CAMERAS = 0x01A41570u, SCREEN_CAMERAS = 0x011AF580u, CAR_CAMERAS = 0x011AE720u /* one for each view; a scene of the story puts its own in CAMERAS (DC340) */, VEHICLES = 0x012BB0F0u, PAUSED = 0x017DFD98u;
constexpr uint32_t OVER_ROOF = 0x00F46BD8u;      /* a vehicle's kind - 900, 0x10 each: how high over its place its name stands, just over the roof */
constexpr uint32_t CONVEX = 0x00EF92E8u;         /* the class of such a shape */
constexpr uint32_t VIEW_HITS = 0x10u + 0x18A4u + 0x5Cu;      /* the eight marks around the middle, "hit from there": seconds each one stays, clockwise from ahead */
/* The camera behind a car: view, own car, car it follows, the car's place, how far it goes to a new offset with a frame, the point it looks at (from the car, table: ahead, over it), offset of
 * the camera (table, eased; height), eye, look-at, what it does (1-3, 5: near, middle, far). */
constexpr uint32_t C_VIEW = 4, C_CAR = 0x20, C_FOLLOWS = 0x21, C_PLACE = 0x30, C_STEP = 0x118, C_AHEAD = 0x124, C_OVER = 0x128, C_HIGH = 0x138, C_HIGH_NOW = 0x148, C_EYE = 0x150, C_LOOK = 0x160, C_STATE = 0x174;
/* A vehicle: node, kind (1 car), player (its controller), body with its rows, time in the air, a robot now, speed (feet a second). */
constexpr uint32_t V_NODE = 8, V_TYPE = 0x68, V_KIND = 0x94, V_PLAYER = 0x41F0, V_BODY = 0x5A48, V_AIR = 0x83C0, V_ROBOT = 0x8455, V_SPEED = 0x8478, P_PAD = 0x9524;
/* A camera object: its six planes, right, forward, up, place, lens (+C: half the picture's height, a foot ahead), "changed" of lens and rows. */
constexpr uint32_t CAM = 0x340, CAM_PLANES = 0x200, CAM_RIGHT = 0x2E0, CAM_FWD = 0x2F0, CAM_UP = 0x300, CAM_PLACE = 0x310, CAM_LENS = 0x320, CAM_LENS_NEW = 0x339, CAM_ROWS_NEW = 0x33A, CAM_TO_SCREEN_BEFORE = 0x100, CAM_TO_SCREEN = 0x140;

constexpr double DEG = 57.29577951308232, PER_COUNT = 0.07 /* degrees, at 100% */, REST = 1.0, REST_STANDING = 5.0, MOVING = 4.0 /* the title's own "stands still" is below */;

struct P3 { double x, y, z; };
P3 operator+(const P3& a, const P3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
P3 operator-(const P3& a, const P3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
P3 operator*(const P3& a, double k) { return { a.x * k, a.y * k, a.z * k }; }
double dot(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(const P3& a) { return std::sqrt(dot(a, a)); }
P3 cross(const P3& a, const P3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void wf(uint32_t a, double d) { const float f = (float)d; uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }
P3 rp(uint32_t a) { return { rf(a), rf(a + 4), rf(a + 8) }; }
void wp(uint32_t a, const P3& p) { wf(a, p.x); wf(a + 4, p.y); wf(a + 8, p.z); }
bool ok(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
double smooth(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
void ease(double& v, double to, double seconds, double dt) { v += (to - v) * (1 - std::exp(-dt / seconds)); }

struct Where { uint32_t c, v, car, pad; int view; };      /* camera behind the car, the view's camera object, the car, his controller */
struct Cam { P3 right, fwd, up, eye, look; };

/* A camera that may not stand where it is to stand: how much higher and nearer it stands, since when that is known, and for which place. */
struct Kept { P3 eye{}; double when = -1, up = 0, in = 0, least = 9 /* NEAREST */, over = 0; };      /* over: see nearer() */
/* A view whose camera object holds such a camera: the title's own right, forward, up and place are kept here. */
struct Raised { uint32_t v = 0; bool on = false; uint8_t own[0x40], put[0x40]; Kept k; } s_raised[4];
bool raised(const Raised& r, uint32_t v) { return r.on && r.v == v && !memcmp(vm_base + v + CAM_RIGHT, r.put, sizeof r.put); }
P3 given(uint32_t v, uint32_t at)      /* one of the four, as the title made it */
{
    for (const Raised& r : s_raised) if (raised(r, v)) { float f[3]; for (int i = 0; i < 3; i++) { uint32_t x; memcpy(&x, r.own + (at - CAM_RIGHT) + 4 * i, 4); x = _byteswap_ulong(x); memcpy(f + i, &x, 4); } return { f[0], f[1], f[2] }; }
    return rp(v + at);
}

bool s_making;                      /* the title makes cameras and particles */
volatile bool s_takes;              /* the view of controller 1 stands behind his own car: the mouse's way to the side is for it */
int s_rule = -1;                    /* TM_CAMERA: 0 ps3, 1 ground, 2 free */
unsigned s_casts, s_only; const char* s_log;       /* testing: effects that only a turned picture shows */

/* One view of the screen, and its turned camera. */
struct View {
bool s_on, s_here;                  /* the turned camera is in use; the view stood behind the own car in the frame before */
bool s_mouse, s_behind, s_snap;     /* the mouse turns it; he looks back; the picture has just jumped there or back: the camera is where it belongs at once */
double s_kept;                      /* the mouse's angle, as long as he looks back */
int s_level;                        /* frames since it stands where the title's does */
Where s_w;
double s_angle;                     /* degrees to the right of "behind the car" */
double s_stir, s_way, s_wait, s_rest, s_driven;      /* how much the mouse moved just now, and to one side; counts not yet used; seconds of rest, seconds the car drives */
double s_back = -1, s_from, s_long;      /* the way back: seconds into it (-1: none), where it began, how long it takes */
bool s_live, s_leaves;              /* the mouse moves; the view goes back because the mouse has another job now */
double s_along, s_across;           /* slope of the ground, along and across the car */
double s_tall;                      /* how high over the car the camera is to stand on level ground */
double s_out = 1, s_free = 1, s_most = 1, s_near = 1, s_hand = 1, s_grip, s_pace, s_stay, s_held, s_low;      /* walls: how far out the camera stands, 0..1; how far it could in the frame before; never farther than this, and what that was in the frame before; the same where the hand turns the view to; how much of s_out counts; how fast it comes in, parts of the way a second; seconds until it may go out again, while the view stays about where it was; a low ceiling: how much lower */
P3 s_at, s_go; double s_yaw, s_spin, s_was;   /* where the car was, where the title's camera and this one pointed in the frame before; feet and degrees a second */
struct Soon { double when, out, angle; }; static constexpr int SOON = 128; Soon s_soon[2][SOON]; int s_next; double s_time;      /* what is felt ahead: at that time the camera must be no farther out than this */
Cam s_cam, s_drawn, s_before;       /* as it is now; in the scene of this frame; in the scene before */
uint8_t s_turned[CAM], s_title[CAM]; uint32_t s_in;      /* the camera object's content; the object that holds the turned one right now */
bool s_cut;                         /* the scene of this frame is the first after a cut to the turned camera */
struct { uint32_t node; P3 at; } s_carried[7]; float s_goals[2]; uint32_t s_moved, s_moved_car; P3 s_own;      /* marks of the title that were moved */
int s_hits;                         /* by how many places the marks "hit from there" are turned right now */
unsigned s_what, s_rays, s_thin; double s_cost, s_squarely; ULONGLONG s_said;       /* testing: what is in the way, the time the walls take */

void put(uint32_t at, const P3& p) { const double d[3] = { p.x, p.y, p.z }; for (int i = 0; i < 3; i++) { const float f = (float)d[i]; uint32_t v; memcpy(&v, &f, 4); v = _byteswap_ulong(v); memcpy(s_turned + at + 4 * i, &v, 4); } }
void lay_over() { memcpy(s_title, vm_base + s_w.v, CAM); memcpy(vm_base + s_w.v, s_turned, CAM); s_in = s_w.v; }
void take_off(const char* who)
{
    if (s_log && memcmp(s_turned + CAM_RIGHT, vm_base + s_in + CAM_RIGHT, CAM_LENS_NEW - CAM_RIGHT)) { static int said; if (said++ < 10) fprintf(stderr, "[look] %s wrote into the camera\n", who); }
    memcpy(s_turned, vm_base + s_in, CAM); memcpy(vm_base + s_in, s_title, CAM); s_in = 0;
}
/* The console showed the marks of a frame over the scene of the frame before (its post-processing took that long), and the title places them with that scene's
 * camera. With the effects on the graphics card they lie over the scene of their own frame: a turning view would leave them behind. */
void lay_over_for_marks() { lay_over(); if (rsx_live_draw_tm_gpufx()) memcpy(vm_base + s_in + CAM_TO_SCREEN_BEFORE, s_turned + CAM_TO_SCREEN, 0x40); }
void take_off_marks() { memcpy(vm_base + s_in, s_title, CAM); s_in = 0; }
const Cam& shown() const { return rsx_live_draw_tm_gpufx() ? s_drawn : s_before; }

Kept s_stand;                       /* as s_raised, of the turned camera */
bool s_even = true;                 /* both stand equally high */

/* A view, when it stands behind the own car of a player here. */
static bool find(uint32_t i, Where& w)
{
    if (i >= std::min<uint32_t>(vm_read8(VIEWS), 4)) return false;
    const uint32_t base = VIEWS + VIEW_SIZE * i, c = base + VIEW_CAR_CAMERA; if (vm_read32(base + VIEW_KIND) != 1) return false;
    const uint32_t does = vm_read32(c + C_STATE), own = vm_read8(c + C_CAR), view = vm_read32(c + C_VIEW);
    if ((does != 1 && does != 2 && does != 3 && does != 5) || own >= (int)TM_DRIVERS || own != vm_read8(c + C_FOLLOWS) || view > 3) return false;
    const uint32_t car = vm_read32(VEHICLES + 4 * own), v = vm_read32(CAMERAS + 4 * view); if (!ok(car) || !ok(v) || vm_read8(car + V_KIND) != 1) return false;
    const uint32_t p = vm_read32(car + V_PLAYER), pad = ok(p) ? vm_read32(p + P_PAD) : ~0u; if (pad > 3) return false;
    /* somebody else holds the camera when it is not where the one behind the car put it */
    const P3 eye = rp(c + C_EYE), to = rp(c + C_LOOK) - eye, off = given(v, CAM_PLACE) - eye;
    if (!(len(off) < 0.1) || !(dot(to, given(v, CAM_FWD)) > 0.9999 * len(to))) return false;
    w = { c, v, car, pad, (int)view }; return true;
}

void still() { s_behind = s_snap = false; s_kept = 0; s_live = s_leaves = false; s_angle = s_stir = s_way = s_wait = s_rest = s_driven = 0; s_back = -1; }
void go_back(double seconds) { s_back = 0; s_from = s_angle; s_long = seconds; }
void on_the_way_back(double dt)
{
    if (s_back < 0) return; s_back += dt; const double t = s_back / s_long;
    if (t >= 1) { s_angle = 0; s_back = -1; } else s_angle = s_from * (1 - t * t * t * (t * (t * 6 - 15) + 10));
}
/* The mouse, and the way back behind the car when it rests: soon while driving (a push is no driving), later while standing. */
void steer(double dt, double counts, double way, double speed)
{
    s_stir = std::min(s_stir * std::exp(-dt / 0.15) + way, 6.0); s_way = std::clamp(s_way * std::exp(-dt / 0.5) + (counts > 0 ? way : counts < 0 ? -way : 0), -4.0, 4.0);
    s_wait = (s_live ? s_wait : s_wait * std::exp(-dt / 0.5)) + counts; const double one_way = std::fabs(s_way);
    if (s_stir > 3 || one_way > 3) s_live = true; else if (s_stir < 1.5 && one_way < 1) s_live = false;      /* a mouse at rest may tremble; a slow hand goes one way */
    if (s_live && way > 0) { s_rest = 0; s_back = -1; } else s_rest += dt;
    s_driven = speed >= MOVING ? s_driven + dt : 0;
    if (s_live) { s_angle = std::remainder(s_angle + s_wait * PER_COUNT, 360.0); s_wait = 0; }
    if (s_back < 0 && s_angle != 0 && (std::min(s_rest, s_driven) >= REST || s_rest >= REST_STANDING)) go_back(0.5 + 0.15 * std::fabs(s_angle) / 180);
    on_the_way_back(dt);
}

void ground(double dt, bool at_once)      /* the slope under the car; none in the air */
{
    double a = 0, b = 0; const uint32_t body = vm_read32(s_w.car + V_BODY);
    if (ok(body) && rf(s_w.car + V_AIR) < 0.01f) { a = rf(body + 0x108u); b = rf(body + 0xF8u); }
    if (at_once) { s_along = a; s_across = b; } else { ease(s_along, a, 0.33, dt); ease(s_across, b, 0.33, dt); }
}

/* How high over its car the title's camera is to stand on level ground: SELECT changes that at once, the camera goes there step by step. This one with the same steps. */
void tall(bool at_once)
{
    const uint32_t c = s_w.c, does = vm_read32(c + C_STATE); double to = rf(c + C_HIGH);
    if (vm_read32(s_w.car + V_TYPE) == 905 && vm_read8(s_w.car + V_ROBOT)) {      /* standing up as a robot */
        if (does == 2 || does == 3 || (does == 1 && vm_read8(c + 0xF5u))) to += 10; else if (does == 1 && (int32_t)vm_read32(s_w.car + 0x83E0u) < 0) to = 40; }
    s_tall += (to - s_tall) * (at_once ? 1.0 : tm_rate_mix(std::clamp((double)rf(c + C_STEP), 0.01, 1.0)));
}
/* The added cars have no row in the title's table: they carry the number of the car they are lent from, and its roof is not theirs (Dark Tooth's is 13 ft high, the lender's 4.7). Theirs is the top of their hard shape, one convex body with half its size and its middle. */
double roof()
{
    const uint32_t type = vm_read32(s_w.car + V_TYPE) - 900; if (type < 25 && !tm_newcar_of(s_w.car)) return std::min((double)rf(OVER_ROOF + 0x10u * type), 15.0);
    if (const TmNewCar* c = tm_newcar_body(s_w.car); c && c->entry->special == TM_SPECIAL_MINION) return mn_height(5.9f) + 0.5;      /* his hard shape ends at the plates, so that he gets into every tunnel; the turret stands over it */
    const uint32_t body = vm_read32(s_w.car + V_BODY), shape = ok(body) ? vm_read32(body + 0x10u) : 0; if (!ok(shape) || vm_read32(shape) != CONVEX) return 5.0;
    const double half = rf(shape + 0x28u), top = half + rf(shape + 0x38u); return half > 0.5 && half < 12 ? std::clamp(top + 0.5, 4.0, 20.0) : 5.0;
}
double start_height() { return std::clamp(s_tall, roof() + 0.5, roof() + 2.5) + (s_behind ? 0.35 * roof() : 0); }      /* over the roof, or as high as the camera when that is little more: walls are felt for from there to the camera */
/* The title's camera turned about the car. Slope and walls come in with some angle: at 0 it is the title's own, to the bit. */
double grown(double angle) { return smooth(0, 15, std::fabs(angle)); }
Cam turned(double angle, bool walls)
{
    const uint32_t c = s_w.c, v = s_w.v; const P3 at = rp(c + C_PLACE), eye = rp(c + C_EYE), look = rp(c + C_LOOK) - eye; const double co = std::cos(angle / DEG), si = std::sin(angle / DEG), g = grown(angle);
    const auto turn = [&](const P3& d) { return P3{ d.x * co + d.y * si, d.y * co - d.x * si, d.z }; };
    Cam t; t.right = turn(given(v, CAM_RIGHT)); t.fwd = turn(given(v, CAM_FWD)); t.up = turn(given(v, CAM_UP)); t.eye = at + turn(eye - at); t.look = turn(look);
    /* Uphill the title puts its camera lower and downhill higher, by the slope along the car. Here by the slope along the view. */
    const double s = std::clamp(s_along * co + s_across * si, -0.6, 0.6), slope = s * smooth(0.12, 0.25, std::fabs(s));
    t.eye.z += g * (s_tall * (1 - 2.5 * slope) - rf(c + C_HIGH_NOW));
    /* It looks at a point over the car, from wherever it stands: this one too. (What it is tilted besides, the free look up and a shake, stays in the rows.) */
    const auto up_to = [&](const P3& from, double ahead, double over) { return std::atan2(at.z + over - from.z, ahead + std::hypot(from.x - at.x, from.y - at.y)); };
    const double ahead = rf(c + C_AHEAD), over = rf(c + C_OVER); double tilt = up_to(t.eye, ahead, over);
    if (walls) {
        const double middle = 0.45 * roof(), half = std::atan(std::clamp((double)rf(v + CAM_LENS + 0xCu), 0.1, 1.5)), below = tilt - up_to(t.eye, 0, middle);      /* how far under the middle of the picture the car is */
        const P3 from = at + P3{ 0, 0, start_height() - s_low }; t.eye.z -= s_low * g;
        const double out = std::min(1 - (1 - s_out) * s_grip, s_most); t.eye = from + (t.eye - from) * out;
        /* From near by it looks down as far as it takes to keep the car in the picture, but never so far that the horizon goes. */
        tilt = std::min(tilt, std::max(up_to(t.eye, 0, middle) + std::max(below, 0.82 * half), -0.8 * half));
        /* Looking back from near by he wants to see what is behind the car, not its roof: level with the road there, over it. */
        if (s_behind) tilt += (std::asin(s) - 0.08 - tilt) * (1 - smooth(0.4, 0.8, out));
    }
    if (const double by = tilt - up_to(eye, ahead, over); std::fabs(by) > 1e-7) {
        const P3 f = t.fwd, u = t.up; const double cb = std::cos(by), sb = std::sin(by); t.fwd = f * cb + u * sb; t.up = u * cb - f * sb;
        t.look = t.look + (t.fwd - f) * dot(t.look, f) + (t.up - u) * dot(t.look, u);
    }
    t.look = t.eye + t.look; return t;
}
void rows() { put(CAM_RIGHT, s_cam.right); put(CAM_FWD, s_cam.fwd); put(CAM_UP, s_cam.up); put(CAM_PLACE, s_cam.eye); }

struct Hit { unsigned kind; double squarely; };      /* what stopped the ball; 1: hit head on, near 0: only touched on the way past */
/* How far a ball gets from one place to another, 0..1: the title's own test of this camera (0x74F60). What the ball starts inside of stops it at once, or does not count;
 * but when that is the map, the car leans on a wall: a smaller ball tells how far it is to that (below 0: the start is too close already). */
static constexpr float BALL = 2.2f, SMALL = 0.9f, SMALLER = 0.35f;
double reach(Frame& f, const P3& from, const P3& to, Hit* hit = nullptr, bool inside_stops = false, float ball = 0)
{
    const uint32_t list = f.local(0); constexpr uint32_t ROOM = 10, ENTRY = 0x50; s_rays++;
    const auto two = [](double a, double b) { const float x = (float)a, y = (float)b; uint32_t i, j; memcpy(&i, &x, 4); memcpy(&j, &y, 4); return (uint64_t)i << 32 | j; };
    for (uint32_t i = 0; i < ROOM; i++) vm_write8(list + i * ENTRY, 0);
    f.c->gpr[3] = two(from.x, from.y); f.c->gpr[4] = two(from.z, 0); f.c->gpr[5] = two(to.x, to.y); f.c->gpr[6] = two(to.z, 0);
    f.c->fpr[1] = ball ? ball : BALL; f.c->gpr[8] = list; f.c->gpr[9] = ROOM; f.c->gpr[10] = 0xFFFFFFFF00020000ull;
    const uint32_t n = std::min(f.run(0x00642738u), ROOM); const P3 way = to - from; const double l = len(way); double t = 1; bool leans = false; Hit h{};
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t e = list + i * ENTRY, kind = vm_read16(e + 8); const double d = rf(e + 0x2Cu);      /* below 0: it starts inside */
        if ((kind >= 900 && kind <= 923) || (kind >= 160 && kind <= 332) || (kind >= 1300 && kind <= 1348)) continue;      /* vehicles, weapons */
        if (d < 0 ? inside_stops : d < t) { t = std::max(d, 0.0); h = { kind, d < 0 ? 1 : std::clamp(std::fabs(dot(rp(e + 0x30u), way)) / l, 0.05, 1.0) }; } else leans |= d < 0 && kind == 1;
    }
    if (ball && t < 1) t -= (BALL - ball) / (l * h.squarely);
    if (leans && (!ball || ball == SMALL)) { Hit g; const double u = reach(f, from, to, &g, false, ball ? SMALLER : SMALL); if (u < t) { t = u; h = g; } }
    if (t < 1 && hit) *hit = h;
    return t;
}
/* How far out the camera can stand. Something thin between it and the car (a post, a tree) is passed over: the camera would jump in and out at every one of them. */
double room(Frame& f, const P3& from, const P3& eye, Hit* hit = nullptr)
{
    const P3 d = eye - from; const double l = len(d); double t = reach(f, from, eye, hit);
    for (int i = 0; i < 2 && t < 1; i++) {
        const double at = std::max(t * l, 1.0), behind = std::min((at + 8) / l, 1 - 0.5 / l);
        const auto free = [&](double beside) {      /* a ball gets past the thing that many feet beside the line */
            const double a = std::atan2(beside, at), co = std::cos(a), si = std::sin(a); return reach(f, from, from + P3{ d.x * co + d.y * si, d.y * co - d.x * si, d.z } * behind) >= 1; };
        const bool r = free(5), s = free(-5); if (!(r && s) && !(r && free(3) && free(-8)) && !(s && free(-3) && free(8))) break;      /* the line may touch it on one side */
        const double next = reach(f, from + d * behind, eye, hit, true); if (next < 1 && next * (1 - behind) * l < 0.5) break;      /* a wall seen from its end */
        s_thin++; t = behind + (1 - behind) * next;
    }
    return t;
}
/* The same for a house, which the title's test of its camera lets pass (it draws one half see-through that the camera has come behind): 1 = none between. What is no wider than a post does not count.
 * A fence or a hut stands on the map as a thing with a number of its own (city: the tin fence is 3201). Those count when they are flat, upright and 8 ft wide; lampposts, signs, pillars and trees never are. */
double house(Frame& f, const P3& from, const P3& eye, Hit& hit)
{
    const P3 d = eye - from; const double l = len(d), flat = std::max(std::hypot(d.x, d.y), 1e-6); if (l < 1) return 1; const P3 side = { d.y / flat * 2.5, -d.x / flat * 2.5, 0 }; Land h{}, o{}; s_rays++;
    double t = 1; const auto stops = [&](const Land& w, unsigned kind) { const double squarely = std::clamp(std::fabs(dot(w.normal, d)) / l, 0.05, 1.0), n = std::max(w.t - BALL / (l * squarely), 0.0); if (n < t) { t = n; hit = { kind, squarely }; } };
    if (land(f, from, eye, h, WALLS)) { s_rays += 2; if (land(f, from + side, eye + side, o, WALLS) || land(f, from - side, eye - side, o, WALLS)) stops(h, 1); }
    double after = -1; const P3 wide = side * 1.6; s_rays++;
    for (int i = 0; i < 3 && land(f, from, eye, h, THINGS, after) && h.t < t; i++) {
        const auto goes_on = [&](const P3& by) { Land q{}; double a = -1; for (int k = 0; k < 3 && land(f, from + by, eye + by, q, THINGS, a); k++) { if (q.kind == h.kind && dot(q.normal, h.normal) > 0.9 && std::fabs(dot(q.at - h.at, h.normal)) < 1.5) return true; a = q.t + 1e-4; } return false; };
        s_rays += 2; if (goes_on(wide) && goes_on(wide * -1)) { stops(h, h.kind); break; } after = h.t + 1e-4; }
    return t;
}
/* Something in the way brings the camera closer. It is felt for where the car will be in 0.2 and in 0.5 seconds, too, and remembered until then: the camera comes in steadily and is there in time. */
void walls(ppu_context* ctx, double dt)
{
    static const double k_ahead[2] = { 0.2, 0.5 };
    const P3 at = rp(s_w.c + C_PLACE), way = rp(s_w.v + CAM_FWD), moved = at - s_at; const double yaw = DEG * std::atan2(way.x, way.y), turning = dt > 0 && !s_snap ? std::remainder(s_angle - s_was, 360.0) / dt : 0;
    if (len(moved) < 20 && dt > 0) { ease(s_go.x, moved.x / dt, 0.05, dt); ease(s_go.y, moved.y / dt, 0.05, dt); ease(s_go.z, moved.z / dt, 0.05, dt); ease(s_spin, std::remainder(yaw - s_yaw, 360.0) / dt, 0.05, dt); }
    else { s_go = {}; s_spin = 0; memset(s_soon, 0, sizeof s_soon); }
    s_at = at; s_yaw = yaw; s_was = s_angle; s_time += dt; double out = 1, need = 0, far_out = 1, low = 0, most = 1, hand = 1; s_what = s_rays = s_thin = 0;
    if (std::fabs(s_angle) > 0.5) {
        LARGE_INTEGER q0, q1, qf; QueryPerformanceCounter(&q0);
        Frame f(ctx, 0x600u); const uint32_t node = vm_read32(s_w.car + V_NODE); const uint8_t seen = ok(node) ? vm_read8(node + 0xFu) & 0x40u : 0;
        if (seen) vm_write8(node + 0xFu, vm_read8(node + 0xFu) & ~0x40u);      /* not the car itself */
        const P3 inside = at + P3{ 0, 0, 2.5 }, over = at + P3{ 0, 0, start_height() };
        const double up = reach(f, inside, over); if (up < 1) low = (1 - std::max(up, 0.0)) * (over.z - inside.z) + 0.05;
        const P3 from = over - P3{ 0, 0, low }; Hit hit{};
        const auto feel = [&](double angle, const P3& shift) { P3 eye = turned(angle, false).eye; eye.z -= low; far_out = len(eye - from); double t = room(f, from + shift, eye + shift, &hit);
            if (s_behind) { Hit h{}; if (const double w = house(f, from + shift, eye + shift, h); w < t) { t = w; hit = h; } } if (t < 1) s_what = hit.kind; return t; };
        if (std::fabs(turning) > 20) hand = std::max(feel(s_angle + std::clamp(turning * 0.12, -30.0, 30.0), {}), 0.0);      /* it may do anything next: not remembered */
        const int last = (s_next + SOON - 1) % SOON;
        if ((len(s_go) > 1 || std::fabs(s_spin) > 2) && s_time + k_ahead[0] - s_soon[0][last].when > 0.0039) {
            const double pace = std::max(len(s_go), 1.0), free = std::max(0.5 * reach(f, from, from + s_go * 0.5) - 6 / pace, 0.0);      /* a car that drives at a wall stops before its middle is there */
            for (int i = 0; i < 2; i++) s_soon[i][s_next] = { s_time + k_ahead[i], std::max(feel(s_angle + std::clamp(s_spin * k_ahead[i], -60.0, 60.0), s_go * std::min(k_ahead[i], free)), 0.0), s_angle };
            s_next = (s_next + 1) % SOON; }
        if (std::fabs(s_angle) >= 15 || room(f, from, rp(s_w.c + C_EYE)) >= 1) most = 0;      /* nothing in the way of the title's own: walls count from the first degree on */
        /* The ball is 2.2 ft: never nearer to the wall than 1 ft, in a picture that sees further to the sides not nearer than its near plane (1 ft ahead) reaches there: beside that one would look into the house. */
        const double beside = std::clamp(1.05 * rf(s_w.v + CAM_LENS + 0xCu) / std::max((double)rf(s_w.v + CAM_LENS), 0.1) - 1, 0.0, 1.0);
        out = feel(s_angle, {}); s_squarely = hit.squarely; most = std::max(most, out < 1 ? out + (1.2 - beside) / (far_out * hit.squarely) : 1.0);
        if (seen) vm_write8(node + 0xFu, vm_read8(node + 0xFu) | 0x40u);
        QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&qf); s_cost = 1e6 * (double)(q1.QuadPart - q0.QuadPart) / (double)qf.QuadPart;
    }
    if (s_snap) {      /* the picture jumps here: nothing comes in or goes out step by step */
        s_snap = false; memset(s_soon, 0, sizeof s_soon); s_free = s_out = std::clamp(out, 0.0, 1.0); s_near = s_most = std::clamp(most, 0.0, 1.0); s_hand = 1; s_low = low; s_grip = grown(s_angle); s_pace = s_stay = 0; return; }
    /* Nothing counts that was in the way only once, neither here nor ahead of the hand: the edge of a post now and then. */
    most = std::clamp(most, 0.0, 1.0); const double now[3] = { out, most, hand }; double soon = std::max(hand, std::min(s_free, s_hand)); if (soon < 1) need = (s_out - soon) / 0.12;
    out = std::max(out, std::min(s_free, s_hand)); most = std::max(most, std::min(s_near, s_hand)); s_free = now[0]; s_near = now[1]; s_hand = now[2];
    for (int i = 0; i < 2; i++) for (int k = 0; k < SOON; k++) {
        const Soon& e = s_soon[i][k]; const double left = e.when - s_time, t = std::max(e.out, s_soon[i][(k + SOON - 1) % SOON].out);
        if (left <= (i ? k_ahead[0] : 0) || std::fabs(std::remainder(e.angle - s_angle, 360.0)) > 10) continue;      /* what was felt later counts more; the view went elsewhere */
        soon = std::min(soon, t); need = std::max(need, (s_out - t) / std::max(left - 0.06, 0.05)); }
    soon = std::min(soon, std::max(out, 0.0)); const double was = s_out, want = need > 0 ? need : s_stay > 0 && std::fabs(std::remainder(s_angle - s_held, 360.0)) < 12 ? 0 : (s_out - soon) / 0.45;      /* below 0: out again */
    ease(s_pace, want, want < s_pace && want < 0 ? 0.15 : 0.03, dt);
    if (s_pace > 0) s_out = std::max(s_out - s_pace * dt, std::min(s_out, soon)); else s_out = std::min(s_out - s_pace * dt, std::max(s_out, soon));
    if (s_out > out) ease(s_out, std::max(out, 0.0), 0.035, dt);
    if (most < s_most) s_most = most; else ease(s_most, most, 0.1, dt);
    s_grip = s_out > 0.999 ? grown(s_angle) : std::max(s_grip, grown(s_angle));      /* the view may be back behind the car before the camera is out again */
    if (s_out < was - 0.006 * dt) { s_stay = 0.5; s_held = s_angle; } else s_stay -= dt;      /* calm between two houses */
    ease(s_low, low, low > s_low ? 0.035 : 0.35, dt);
}

/* ---- Out of the ground and out of rocks: every view behind a car.
 * The title has no such rule. On a slope, or with the car on its side, its camera sinks below the ground, the far one most of all. The ground is still drawn, but it lies above the camera then, and
 * nothing was ever built below it: a large part of the picture is black. So the picture's camera is raised as far as the front edge of the picture needs, or brought nearer to the car when it stands inside a
 * rock, and goes on looking at the same point. Nearer than the car is long it goes up over the car instead (until 1.1.12 it stood nine feet from the middle of a car 25 ft long, in its fender, for as
 * long as the car stood on a sunken platform of Black Rock: a player's ticket). What the title keeps in mind (C_EYE, C_LOOK) stays as it is. Only the map counts, no cars and nothing that breaks. (The rule: Simon SAR's port.) */
static constexpr double GROUND = 0.35 /* steeper than about 70 degrees is a wall */, FREE = 0.5 /* between ground and picture */, MOST = 60, FALL = 25 /* a second: how a lift ends */, NEAREST = 9 /* or it stands in the car */, BACK = 60 /* a second */, DEEP = 300;
struct Land { double t; P3 at, normal; unsigned kind = 1; };
enum What { MAP, WALLS /* of the map: only what is too steep to drive on */, THINGS /* that stand on it, their upright sides: no cars, weapons, trees, and none of the invisible ends of the map */ };
static bool solid(uint32_t k) { return k != 1 && k != 92 && k != 93 && k != 3736 /* no one sees those three */ && k != 4502 && k != 4503 /* trees */ && !(k >= 900 && k <= 923) && !(k >= 160 && k <= 332) && !(k >= 1300 && k <= 1348); }
/* The first piece of the map on the way. A piece has one side and is found from there only. All surfaces count (the lower half of r10 is 0): the mark that the title's own test of this camera asks for is on hardly any ground. */
static bool land(Frame& f, const P3& from, const P3& to, Land& h, What what = MAP, double after = -1)
{
    const uint32_t list = f.local(0); constexpr uint32_t ROOM = 8, ENTRY = 0x50; bool any = false; s_casts++;
    const auto two = [](double a, double b) { const float x = (float)a, y = (float)b; uint32_t i, j; memcpy(&i, &x, 4); memcpy(&j, &y, 4); return (uint64_t)i << 32 | j; };
    for (uint32_t i = 0; i < ROOM; i++) vm_write8(list + i * ENTRY, 0);
    f.c->gpr[3] = two(from.x, from.y); f.c->gpr[4] = two(from.z, 1); f.c->gpr[5] = two(to.x, to.y); f.c->gpr[6] = two(to.z, 1); f.c->fpr[1] = 0; f.c->gpr[8] = list; f.c->gpr[9] = ROOM; f.c->gpr[10] = 0xFFFF00000000ull;
    const uint32_t n = std::min(f.run(0x00642738u), ROOM);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t e = list + i * ENTRY; const double t = rf(e + 0x10u), up = rf(e + 0x38u); if (!vm_read8(e) || !(t >= 0 && t <= 1) || t <= after || (any && t >= h.t)) continue;
        const uint32_t kind = vm_read16(e + 8); if (what == THINGS ? !solid(kind) || std::fabs(up) > GROUND : kind != 1 || (what == WALLS && up > GROUND)) continue;
        any = true; h = { t, rp(e + 0x20u), rp(e + 0x30u), kind }; }
    return any;
}
/* How far the front edge of the picture reaches towards a face: the lowest of its four corners. */
static double edge(const P3& eye, const P3& look, uint32_t v, const P3& n)
{
    const double half = rf(v + CAM_LENS + 0xCu), wide = half / rf(v + CAM_LENS); const P3 d = look - eye, f = d * (1 / len(d)); const double l = std::max(std::hypot(f.x, f.y), 1e-6);
    const P3 r = { f.y / l, -f.x / l, 0 }, u = cross(r, f); return std::max(rf(v + CAM_LENS + 0x10u) * (std::fabs(dot(u, n)) * half + std::fabs(dot(r, n)) * wide - dot(f, n)), 0.0);
}
/* How near the camera may come to the middle of this car: clear of its ends. Its hard shape is one convex body with half its size and its middle, as in roof(). */
static double clear_of(uint32_t car)
{
    const uint32_t body = ok(car) ? vm_read32(car + V_BODY) : 0, shape = ok(body) ? vm_read32(body + 0x10u) : 0; if (!ok(shape) || vm_read32(shape) != CONVEX) return 18;
    const double half = rf(shape + 0x24u), mid = std::fabs((double)rf(shape + 0x34u)); return half > 2 && half < 40 && mid < 20 ? std::clamp(half + mid + 8, 14.0, 36.0) : 18;
}
/* The way from the point looked at to a camera that is brought nearer by `in`. Where that would be in the car, the camera keeps its distance from the middle of it upwards. */
static P3 nearer(const P3& d, double far_away, double in, double least, double room, double* over)
{
    const double l = std::max(far_away - in, room); const P3 e = d * (l / far_away); const double flat = std::hypot(e.x, e.y); *over = l < least ? std::max(std::sqrt(std::max(least * least - flat * flat, 0.0)) - e.z, 0.0) : 0; return e;
}
/* A lift comes at once, or the hole would show; it ends slowly, or the picture would jump at the edges of the ground's pieces. */
static void stand(ppu_context* ctx, const Cam& t, uint32_t v, Kept& k, uint32_t car)
{
    static LARGE_INTEGER freq; LARGE_INTEGER q; if (!freq.QuadPart) QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&q); const double now = (double)q.QuadPart / (double)freq.QuadPart, dt = now - k.when;
    const bool same = k.when >= 0 && dt >= 0 && dt < 0.25 && len(t.eye - k.eye) < 20; const double front = rf(v + CAM_LENS + 0x10u); const P3 d = t.eye - t.look; const double far_away = len(d); double in = 0, up = 0, least = NEAREST, over = 0;
    if (front > 0 && front < 10 && rf(v + CAM_LENS) > 0 && rf(v + CAM_LENS + 0xCu) > 0 && far_away > 0.1 && far_away < 1e5 && len(t.eye) < 1e6) {
        Frame f(ctx, 0x400u); Land way{}, down{}; bool hit = land(f, t.look, t.eye, way); P3 e = t.eye;
        /* A wall between the car and the camera is one that the camera sees from behind: the title draws houses there half see-through, and with ground below all is well. Without any it stands inside a rock. */
        if (s_rule > 1 && hit && way.normal.z <= GROUND && far_away > NEAREST && !land(f, e, e - P3{ 0, 0, DEEP }, down))
            in = std::min(far_away * (1 - way.t) + (edge(e, t.look, v, way.normal) + FREE) / std::max(-dot(d, way.normal) / far_away, 0.05), far_away);
        if (same) in = std::max(in, k.in - BACK * dt);
        if (in > 0) {
            const double clear = clear_of(car); P3 to = nearer(d, far_away, in, clear, 2, &over);
            if (over > 0 && land(f, t.look, t.look + to + P3{ 0, 0, over + 1 }, way)) { over = 0; least = NEAREST; }      /* something hangs over the car: as near as it must */
            if (!over) to = nearer(d, far_away, in, 0, std::min((double)NEAREST, far_away), &over); else least = 2;
            e = t.look + to + P3{ 0, 0, over }; hit = land(f, t.look, e, way); }
        const bool under = hit && way.normal.z > GROUND; double top = e.z;
        if (under) { const double off = std::hypot(e.x - way.at.x, e.y - way.at.y); top = std::max(top, way.at.z + std::min(2.7 * off, 0.7 * off + 4) + 1); }      /* no higher than a slope can be: a bridge above does not count */
        bool found = land(f, { e.x, e.y, top }, { e.x, e.y, e.z - 4 * front }, down) && down.normal.z > GROUND;
        if (!found && under) { down = { 0, { e.x, e.y, way.at.z }, { 0, 0, 1 } }; found = true; }      /* it ends before the camera or becomes a wall: as if it went on level */
        for (int i = 0; found && i < 3; i++) { const P3 at = e + P3{ 0, 0, up }; up = std::max(up + (edge(at, t.look, v, down.normal) + FREE - dot(at - down.at, down.normal)) / down.normal.z, 0.0); }      /* higher up it looks down more, so again */
        up = std::min(up, MOST);
    }
    if (same) up = std::max(up, k.up - FALL * dt);
    k = { t.eye, now, up, in, least, over };
}
static void put_up(Cam& t, const Kept& k)
{
    if (!(k.up > 0 || k.in > 0)) return;
    const P3 d = t.eye - t.look, to = t.eye + t.fwd * std::max(-dot(d, t.fwd), 1.0) + P3{ t.fwd.x, t.fwd.y, 0 } * k.over; const double l = len(d);      /* from over the car one looks out ahead of it, not down at it */ if (k.in > 0 && l > k.least) t.eye = t.look + d * (std::max(l - k.in, k.least) / l);
    t.eye.z += k.up + k.over; const P3 f = to - t.eye; t.fwd = f * (1 / len(f)); const P3 r = t.right - t.fwd * dot(t.right, t.fwd); t.right = r * (1 / len(r)); t.up = cross(t.right, t.fwd);
}
/* (testing: what the rule would do to a scene's camera) */
static void scene(ppu_context* ctx, uint32_t c, uint32_t v)
{
    static Kept k; static ULONGLONG said; if (!vm_read8(v + CAM_ROWS_NEW)) return;
    Cam t{ rp(v + CAM_RIGHT), rp(v + CAM_FWD), rp(v + CAM_UP), rp(v + CAM_PLACE), rp(c + C_LOOK) }; if (const P3 to = t.look - t.eye; !(dot(to, t.fwd) > 0.99 * len(to))) t.look = t.eye + t.fwd * std::max(dot(rp(c + C_PLACE) - t.eye, t.fwd), 10.0);
    stand(ctx, t, v, k, 0); if (GetTickCount64() - said < 250) return;
    said = GetTickCount64(); fprintf(stderr, "[camera] a scene's own camera %08X at %.0f %.0f %.0f, left alone; behind a car it would go %.1f ft up, %.1f ft nearer of %.1f\n", v, t.eye.x, t.eye.y, t.eye.z, k.up + k.over, k.in, len(t.eye - t.look)); fflush(stderr);
}
/* The title has made the views' cameras. */
static void raise_views(ppu_context* ctx)
{
    if (s_rule < 0) { const char* e = getenv("TM_CAMERA"); s_rule = !e || !*e || !strcmp(e, "free") ? 2 : !strcmp(e, "ground") ? 1 : 0; }
    if (!s_rule) return; LARGE_INTEGER q0, q1, qf; QueryPerformanceCounter(&q0); s_casts = 0; double up = 0, in = 0;
    for (uint32_t i = 0, n = std::min<uint32_t>(vm_read8(VIEWS), 4); i < n; i++) {
        const uint32_t base = VIEWS + VIEW_SIZE * i, c = base + VIEW_CAR_CAMERA, view = vm_read32(c + C_VIEW), v = view < 4 ? vm_read32(CAMERAS + 4 * view) : 0; if (vm_read32(base + VIEW_KIND) != 1 || !ok(v)) continue;
        /* A scene between two stages of a boss: its camera is no view behind a car. It was pulled towards the player's car, somewhere else, and showed the floor of the valley (Iron Maiden; two players' tickets). */
        if (v != CAR_CAMERAS + CAM * view) { if (s_log) scene(ctx, c, v); continue; }
        Raised& r = s_raised[view]; if (!vm_read8(v + CAM_ROWS_NEW) || raised(r, v)) continue;      /* not made anew */
        Cam t{ rp(v + CAM_RIGHT), rp(v + CAM_FWD), rp(v + CAM_UP), rp(v + CAM_PLACE), rp(c + C_LOOK) }; if (const P3 to = t.look - t.eye; !(dot(to, t.fwd) > 0.99 * len(to))) t.look = t.eye + t.fwd * std::max(dot(rp(c + C_PLACE) - t.eye, t.fwd), 10.0);
        { const uint32_t n = vm_read8(c + C_CAR); stand(ctx, t, v, r.k, n < 18u ? vm_read32(VEHICLES + 4 * n) : 0); } r.v = v; r.on = r.k.up > 0 || r.k.in > 0; if (!r.on) continue;
        memcpy(r.own, vm_base + v + CAM_RIGHT, sizeof r.own); put_up(t, r.k); wp(v + CAM_RIGHT, t.right); wp(v + CAM_FWD, t.fwd); wp(v + CAM_UP, t.up); wp(v + CAM_PLACE, t.eye); memcpy(r.put, vm_base + v + CAM_RIGHT, sizeof r.put);
        up = std::max(up, r.k.up + r.k.over); in = std::max(in, r.k.in);
    }
    static ULONGLONG said; if (!s_log || !(up > 0 || in > 0) || GetTickCount64() - said < 250) return;
    said = GetTickCount64(); QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&qf); fprintf(stderr, "[camera] raised %.2f ft, nearer %.2f ft; %u casts, %.0f us\n", up, in, s_casts, 1e6 * (double)(q1.QuadPart - q0.QuadPart) / (double)qf.QuadPart); fflush(stderr);
}

void say(ppu_context* ctx)
{
    const ULONGLONG t = GetTickCount64(); if (!s_log || (s_log[0] != '3' && t - s_said < 250)) return;
    s_said = t; bool wall; { Frame f(ctx, 0x600u); wall = reach(f, rp(s_w.c + C_PLACE) + P3{ 0, 0, start_height() - s_low }, s_cam.eye, nullptr, false, SMALLER) < 1; }      /* a small ball does not get from the car to the camera */
    LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
    const P3 d = rp(s_w.c + C_PLACE) + P3{ 0, 0, 0.45 * roof() } - s_cam.eye; const double deep = dot(d, s_cam.fwd) * rf(s_w.v + CAM_LENS + 0xCu);      /* seen: where the middle of the car is in the picture, 1 = its edge */
    fprintf(stderr, "[look] %.2f angle %.2f rest %.2f speed %.1f out %.3f low %.2f thing %u %.2f rays %u thin %u wall %d slope %.2f %.2f cost %.0f us eye %.2f %.2f %.2f fwd %.3f %.3f %.3f car %.2f %.2f %.2f pad %u view %u tall %.1f roof %.1f seen %.2f %.2f only %u\n", 1e3 * (double)q.QuadPart / (double)f.QuadPart, s_angle, s_rest, rf(s_w.car + V_SPEED),
        s_out, s_low, s_what, s_squarely, s_rays - 1, s_thin, wall, s_along, s_across, s_cost, s_cam.eye.x, s_cam.eye.y, s_cam.eye.z, s_cam.fwd.x, s_cam.fwd.y, s_cam.fwd.z, rf(s_w.c + C_PLACE), rf(s_w.c + C_PLACE + 4), rf(s_w.c + C_PLACE + 8),
        s_w.pad, vm_read32(s_w.c + C_STATE), s_tall, roof(), deep > 0 ? dot(d, s_cam.right) / deep * rf(s_w.v + CAM_LENS) : 9.0, deep > 0 ? dot(d, s_cam.up) / deep : 9.0, s_only); fflush(stderr);
}

/* Around the middle of the screen "ahead" is ahead of the car: in a turned picture that is somewhere else. */
void turn_hits(int by)
{
    if (!(by &= 7)) return; const uint32_t at = s_w.c - VIEW_CAR_CAMERA + VIEW_HITS; uint32_t was[8]; for (int i = 0; i < 8; i++) was[i] = vm_read32(at + 4 * i);
    for (int i = 0; i < 8; i++) vm_write32(at + 4 * ((i + by) & 7), was[i]);
}

/* The turned camera, out of the ground too: with a look at the ground, or as high as a moment ago (the camera of the particles). */
void rise(ppu_context* ctx, bool look)
{
    if (s_rule < 1) return;
    if (look) { stand(ctx, s_cam, s_w.v, s_stand, s_w.car); const Kept& k = s_raised[s_w.view].k; s_even = std::fabs(s_stand.up - k.up) < 0.02 && std::fabs(s_stand.in - k.in) < 0.02; }
    put_up(s_cam, s_stand);
}
/* Names, bars and marks of a view that is not turned: the title asks from C_EYE whether something hides a car. A raised camera sees over it. */
static void names_from_above(ppu_context* ctx, uint32_t c)
{
    const uint32_t view = vm_read32(c + C_VIEW); if (view > 3 || vm_read32(c - VIEW_CAR_CAMERA + VIEW_KIND) != 1 || !raised(s_raised[view], s_raised[view].v)) { func_000B4C98_lifted(ctx); return; }
    const P3 was = rp(c + C_EYE); wp(c + C_EYE, rp(s_raised[view].v + CAM_PLACE)); func_000B4C98_lifted(ctx); wp(c + C_EYE, was);
}

/* The view goes back to the title's camera while it is turned: the picture jumps. The one place for that (whoever keeps pictures of before has to know it: the upscaler). */
void jump_back() { s_on = false; }

/* Before the scene: the mouse up to this moment, and the turned camera. False: the title's camera serves. */
bool before_scene(ppu_context* ctx, uint32_t number, double dt, bool mouse, double counts, double way)
{
    if (s_hits) { turn_hits(-s_hits); s_hits = 0; }
    Where w; const bool paused = vm_read8(PAUSED) || vm_read8(PAUSED + 2), here = find(number, w), same = s_here && here && w.c == s_w.c && w.v == s_w.v && w.car == s_w.car, takes = mouse && here && w.pad == 0;
    const bool behind = here && (paused ? same && s_behind : ((cellPad_acts(w.pad) >> PAD_ACT_REARVIEW) & 1u) && tm_mouse_car(w.pad));
    s_here = here; s_mouse = takes; s_cut = false;
    if (!same || (!takes && !behind && !s_on)) {
        if (s_log && s_angle != 0) { fprintf(stderr, "[look] given up at %.1f degrees: %s\n", s_angle, !here ? "another camera" : !same ? "another car" : "the mouse has another job"); fflush(stderr); }
        if (s_on) jump_back(); still();
    }
    if (here) { s_w = w; if (!same || !paused) tall(!same); }
    if (!takes && !behind && !s_on) return false;
    if (behind != s_behind) {      /* there and back: a cut. (Never while the game stands.) */
        if (behind) { s_kept = s_angle; s_angle = 180; s_back = -1; s_live = false; } else { s_angle = takes ? s_kept : 0; s_stir = s_way = s_wait = 0; }
        s_behind = behind; s_snap = true; if (s_log) { fprintf(stderr, "[look] pad %u %s\n", w.pad, behind ? "looks back" : "looks ahead again"); fflush(stderr); }
        if (s_angle == 0) { if (s_on) jump_back(); still(); return false; } }
    if (behind) {}
    else if (!paused && takes) { s_leaves = false; if (tm_mouse_page()) counts = way = 0; steer(dt, counts, way, std::fabs(rf(w.car + V_SPEED))); }
    else if (!paused) { if (!s_leaves) { s_leaves = true; s_live = false; go_back(0.3); } on_the_way_back(dt); }      /* the car takes off as a robot, a controller takes over: no cut, the camera behind the car goes on */
    if (!s_on) {
        if (s_angle == 0) return false;
        memcpy(s_turned, vm_base + w.v, CAM); s_on = true; s_out = s_free = s_most = s_near = s_hand = 1; s_low = s_grip = s_stay = s_pace = s_was = 0; s_at = { 1e9, 0, 0 }; ground(dt, true); s_drawn = turned(0, false);      /* the scene before showed what the title's camera saw */
        s_stand = s_raised[w.view].k; put_up(s_drawn, s_stand);
    }
    s_cut = s_snap;
    s_level = s_angle == 0 && std::min(s_out, s_most) > 0.999 && s_even ? s_level + 1 : 0; if (s_level > 3) { s_on = false; return false; }
    memcpy(s_turned + CAM_LENS, vm_base + w.v + CAM_LENS, CAM - CAM_LENS); s_before = s_drawn;
    if (!paused) { ground(dt, false); walls(ctx, dt); s_cam = turned(s_angle, true); rise(ctx, true); rows(); s_turned[CAM_ROWS_NEW] = 1; }
    s_drawn = s_cam;
    Frame(ctx).call(0x006808B8u, w.v);      /* what the scene works out in its camera, for the title's own */
    say(ctx); return true;
}

/* Where a mark in front of the title's camera belongs, so that it lies over the same thing of the world in the turned picture; false: behind it. */
bool mark(P3& at, double far_away)
{
    const uint32_t v = s_w.v; const P3 eye = rp(v + CAM_PLACE), d = at - eye; const double l = len(d); if (!(l > 0.01)) return true;
    const P3 thing = eye + d * (far_away / l) - shown().eye, in = { dot(thing, shown().right), dot(thing, shown().fwd), dot(thing, shown().up) }; const double m = len(in);
    if (!(in.y > 0.05 * m)) return false;
    at = eye + (rp(v + CAM_RIGHT) * in.x + rp(v + CAM_FWD) * in.y + rp(v + CAM_UP) * in.z) * (l / m); return true;
}
double distance(const P3& p) { return std::max(len(p - rp(s_w.v + CAM_PLACE)), 1.0); }
static constexpr double AHEAD = 200;      /* a mark without a target shows where a shot goes: that far ahead */

/* A mark that the title stands into the world, though it is drawn with the parts of the screen: to where the turned picture shows that place.
 * Once only: when the title did not move it again it is there already. */
void carry(int number, uint32_t node, const Cam& seen, uint32_t drawn_with)
{
    auto& d = s_carried[number]; if (!ok(node) || !(vm_read8(node + 0xFu) & 0x80u)) return;
    const P3 at = rp(node + 0x40u); if (d.node == node && len(at - d.at) == 0) return;
    const P3 r = rp(drawn_with + CAM_RIGHT), f = rp(drawn_with + CAM_FWD), u = rp(drawn_with + CAM_UP); const auto turn = [&](const P3& p) { return r * dot(p, seen.right) + f * dot(p, seen.fwd) + u * dot(p, seen.up); };
    for (uint32_t row = node + 0x10u; row < node + 0x40u; row += 0x10u) wp(row, turn(rp(row)));
    wp(node + 0x40u, rp(drawn_with + CAM_PLACE) + turn(at - seen.eye)); d = { node, rp(node + 0x40u) };
}
/* The crosses of the guns that aim by themselves: on type 900, and on 909 (two guns, three parts each). */
void gun_marks()
{
    const uint32_t type = vm_read32(s_w.car + V_TYPE), with = SCREEN_CAMERAS + CAM * (uint32_t)s_w.view;
    if (type == 900) carry(0, vm_read32(s_w.car + 0x2D40u + 0x264u), shown(), with);
    static const uint32_t k_at[6] = { 0xE770u + 0x13Cu, 0xE770u + 0x140u, 0xE770u + 0x144u, 0xEDF0u + 0x190u, 0xEDF0u + 0x194u, 0xEDF0u + 0x1B0u };
    if (type == 909) for (int i = 0; i < 6; i++) carry(i, vm_read32(s_w.car + k_at[i]), shown(), with);
}
/* The arrows beside the two bars of the mode with the goal of each team: a part of a full turn, clockwise from the car's front. */
void goal_arrows()
{
    if (vm_read8(0x016519D5u) != 6) return;
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t bar = 0x01698608u + 0x488u * (uint32_t)s_w.view + 8u + 0x74u * (8u + i); if (!vm_read8(bar + 0x34u) || rf(bar + 0x68u) == s_goals[i]) continue;
        const double part = rf(bar + 0x68u) - s_angle / 360; wf(bar + 0x68u, part - std::floor(part)); s_goals[i] = rf(bar + 0x68u);
    }
}
/* The title has made its cameras: this one anew, from them. */
void after_cameras(ppu_context* ctx, uint32_t number)
{
    Where w; if (!find(number, w) || w.c != s_w.c || w.car != s_w.car) { jump_back(); return; }      /* the title's camera went elsewhere: the car is wrecked, a weapon has the view */
    gun_marks(); goal_arrows();
    memcpy(s_turned + CAM_LENS, vm_base + w.v + CAM_LENS, CAM - CAM_LENS); s_cam = turned(s_angle, true); rise(ctx, false); rows(); lay_over();
}
void names(ppu_context* ctx)
{
    const uint32_t c = s_w.c; uint8_t was[0x20]; memcpy(was, vm_base + c + C_EYE, sizeof was);      /* it reads the eye and the look-at here too */
    wp(c + C_EYE, s_cam.eye); wp(c + C_LOOK, s_cam.look); lay_over_for_marks();
    func_000B4C98_lifted(ctx);
    take_off_marks(); memcpy(vm_base + c + C_EYE, was, sizeof was);
    carry(6, vm_read32(0x010F6BC4u + 0x30u * (uint32_t)s_w.view), s_cam, s_w.v);      /* the arrow to a team's goal: it stands before the camera of now */
    s_hits = -(int)std::lround(s_angle / 45); turn_hits(s_hits);      /* drawn next, turned back before anything else uses them */
}
void ring_on_target(uint32_t ring)      /* (made) */
{
    const uint32_t node = vm_read32(ring + 0x38u), v = s_w.v; if (!ok(node) || !(vm_read8(node + 0xFu) & 0x80u)) return;
    double far_away = AHEAD;
    if (vm_read8(ring + 0x81u)) {      /* it has a target: a launcher (or one of its parts) or a thing, each with its node; on the two tallest things it lies higher */
        const uint32_t a = vm_read32(ring + 0x3Cu), b = vm_read32(ring + 0x40u), part = vm_read32(ring + 0x44u), n = ok(a) ? vm_read32(a + 0x3D4u) : ok(b) ? vm_read32(b + 8u) : 0;
        if (ok(n)) {
            P3 to = rp(n + 0x40u); const uint32_t what = ok(a) ? 0 : vm_read32(n), kind = ok(what) ? vm_read16(what + 4u) : 0, bone = ok(a) && part < 9 && vm_read8(a + 0xCB2u) == '[' ? 0x016BB9B0u + 0x40u * part + 0x30u : 0;
            if (bone) to = rp(bone); to.z += kind == 922 ? 95 : kind == 909 ? 2 : 0; far_away = distance(to); }
    }
    /* The title keeps it inside its own picture; before that it stood at +60: to the right, ahead and up from its camera. A target may be locked that only this picture shows. */
    const P3 e = rp(ring + 0x60u); P3 at = len(e) > 0.01 ? rp(v + CAM_PLACE) + rp(v + CAM_RIGHT) * e.x + rp(v + CAM_FWD) * e.y + rp(v + CAM_UP) * e.z : rp(node + 0x40u);
    if (mark(at, far_away)) { wp(node + 0x40u, at); wp(ring + 0x70u, at - P3{ 0, 0, 0.5 }); }      /* +70: where the number beside it goes */
    else { vm_write8(node + 0xFu, vm_read8(node + 0xFu) & 0x7Fu); wp(ring + 0x70u, rp(v + CAM_PLACE) + rp(v + CAM_FWD) * 20 + rp(v + CAM_RIGHT) * 4000); }      /* far beside the screen */
}
void gunner_mark()
{
    const uint32_t node = vm_read32(s_w.car + 0x2FD0u), launcher = vm_read32(s_w.car + 0x2E20u); if (!ok(node) || !(vm_read8(node + 0xFu) & 0x80u)) return;
    P3 at = s_own = rp(node + 0x40u); const uint32_t n = ok(launcher) ? vm_read32(launcher + 0x3D4u) : 0;
    if (mark(at, ok(n) ? distance(rp(n + 0x40u)) : AHEAD)) { wp(node + 0x40u, at); s_moved = node; s_moved_car = s_w.car; } else vm_write8(node + 0xFu, vm_read8(node + 0xFu) & 0x7Fu);
}
} s_view[4];
}   // namespace

bool tm_look_behind(uint32_t view) { return view < 4 && s_view[view].s_on && s_view[view].s_behind; }      /* tm_newcars_dtooth.inc: this player looks back just now */
bool tm_look_takes(void) { return s_takes; }      /* tm_mouse.cpp: sideways the mouse turns the view and moves no stick */

bool tm_look_cut(uint32_t copy)      /* tm_wide.cpp: a camera of the renderer's table is one of ours, and its picture has jumped: nothing of before moves in it */
{
    for (const View& v : s_view) if (v.s_cut && v.s_on && !memcmp(vm_base + copy + CAM_PLACE, v.s_turned + CAM_PLACE, 12)) return true;
    return false;
}

void func_00672AC8(ppu_context* ctx)
{
    static LARGE_INTEGER freq, last; LARGE_INTEGER now; if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); s_log = getenv("TM_POS_LOG"); }
    QueryPerformanceCounter(&now); const double dt = std::min((double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart, 0.1); last = now;
    double counts = 0, way = 0; bool mouse = cellPad_mouse_look(&counts, &way), takes = false; mouse = tm_mouse_drives() && mouse;
    bool on[4]; for (uint32_t i = 0; i < 4; i++) { on[i] = s_view[i].before_scene(ctx, i, dt, mouse, counts, way); takes |= s_view[i].s_mouse; }
    s_takes = takes;
    for (int i = 0; i < 4; i++) if (on[i]) s_view[i].lay_over();
    func_00672AC8_lifted(ctx);
    for (int i = 0; i < 4; i++) if (on[i]) s_view[i].take_off("the scene");
}
void func_0010B79C(ppu_context* ctx) { s_making = true; func_0010B79C_lifted(ctx); s_making = false; for (View& v : s_view) if (v.s_in) v.take_off("the particles"); }
/* THE SHAKE of a view, all of it (12-30, his word: "still needs to come down a bit"): 0x00075290 moves the camera by strength x this number x seconds left / 2, whoever asked for it, the title's own hits (0x0007F13C, 0x0007F190) or the added cars. The title has .8; .56 is
 * about 30 per cent less to be seen at 60 pictures a second. It gives its last way back into the next picture, so a strength over 1 / this number (with .8: 1.25) would grow with every picture: with .56 nothing does. The motors of the pad are not in here. */
static void calm() { constexpr uint32_t AT = 0x00075250u; constexpr float WAS = .8f, LESS = .7f; if (std::fabs(rf(AT) - WAS) < 1e-4f) { wf(AT, WAS * LESS); fprintf(stderr, "[look] the shake of the views: %.0f %%\n", LESS * 100); } }
/* NO SHAKE FROM SPECIAL WEAPONS (the owner, 2027-01-01), for nobody. The added cars ask for none any more (shake(), tm_newcars_special.cpp). Of the title's own cars one does: Warthog's alternate special (0x00311538) shakes every view on map 17,
 * when he is within 250 ft of the first vehicle. It is taken back before a camera has read it. Who else asks: what a car runs into (0x00090BB8, 0x000CDAD0) and the nuke (0x001E12B0, 0x000F19A8, 0x0007F190); they keep theirs.
 *   TM_SPECIAL_SHAKE=1   as it was     TM_SHAKE_LOG=1   [shake] lines: every shake that begins, 2: with each picture where the camera stands */
static void no_special_shake()
{
    constexpr uint32_t LEFT = 0xECu, STRENGTH = 0xF0u, LEVEL_NOW = 0x016519D6u, V_SPECIAL = 0x2D40u; static const char* const keep = tm_test_env("TM_SPECIAL_SHAKE"); if ((keep && *keep == '1') || vm_read8(LEVEL_NOW) != 17) return;
    bool his = false; for (uint32_t i = 0; i < TM_DRIVERS; i++) { const uint32_t v = vm_read32(VEHICLES + 4 * i); his |= ok(v) && vm_read32(v + V_TYPE) == 904 && vm_read32(v + V_SPECIAL + 0x1C8u) == 6; }
    if (his) for (uint32_t i = 0; i < 4; i++) { const uint32_t c = VIEWS + VIEW_SIZE * i + VIEW_CAR_CAMERA; if (rf(c + LEFT) == 2 && rf(c + STRENGTH) == 1) { wf(c + LEFT, 0); if (tm_test_env("TM_SHAKE_LOG")) fprintf(stderr, "[shake] view %u: Warthog's is taken back\n", i); } }
}
static void shake_log(bool after)
{
    static const char* const e = tm_test_env("TM_SHAKE_LOG"); static const int how = e ? atoi(e) : 0; if (!how) return; static LARGE_INTEGER freq; if (!freq.QuadPart) QueryPerformanceFrequency(&freq); LARGE_INTEGER n; QueryPerformanceCounter(&n); const double t = (double)(n.QuadPart % (freq.QuadPart * 10000)) / (double)freq.QuadPart;
    for (uint32_t i = 0; i < 4 && i < vm_read8(VIEWS); i++) {
        const uint32_t c = VIEWS + VIEW_SIZE * i + VIEW_CAR_CAMERA; const float left = rf(c + 0xECu); if (!after) { if (left == 2) fprintf(stderr, "[shake] %.3f view %u: a shake begins, strength %.2f\n", t, i, rf(c + 0xF0u)); continue; }
        if (how > 1) { const uint32_t at = vm_read8(c + 0x21u), v = at < TM_DRIVERS ? vm_read32(VEHICLES + 4 * at) : 0, node = ok(v) ? vm_read32(v + 0x08u) : 0; fprintf(stderr, "[cam] %.4f %u %.3f %.3f %.3f left %.2f shake %.3f %.3f %.3f car %.3f %.3f %.3f\n", t, i, rf(c + 0x150u), rf(c + 0x154u), rf(c + 0x158u), left > 0 ? left : 0.f,
            left > 0 ? rf(c + 0x260u) : 0.f, left > 0 ? rf(c + 0x264u) : 0.f, left > 0 ? rf(c + 0x268u) : 0.f, ok(node) ? rf(node + 0x40u) : 0.f, ok(node) ? rf(node + 0x44u) : 0.f, ok(node) ? rf(node + 0x48u) : 0.f); } }
}
void func_0004A78C(ppu_context* ctx)
{
    calm(); no_special_shake(); shake_log(false);
    tm_keep_view(true); func_0004A78C_lifted(ctx); tm_keep_view(false); shake_log(true);
    if (tm_watch_view()) { tm_watch_camera(ctx); for (View& v : s_view) v.s_on = false; return; }      /* he only watches: his camera is tm_watch_cam.cpp's (it rises by itself), and nobody looks back */
    View::raise_views(ctx); if (!s_making) return;
    for (uint32_t i = 0; i < 4; i++) if (s_view[i].s_on) s_view[i].after_cameras(ctx, i);
}
void func_00621EF8(ppu_context* ctx)
{
    bool on[4]; for (int i = 0; i < 4; i++) { on[i] = s_view[i].s_on && !s_view[i].s_in; if (on[i]) s_view[i].lay_over(); }
    tm_music_before(); func_00621EF8_lifted(ctx); tm_music_after(); tm_sky_sound_update(ctx); for (int i = 0; i < 4; i++) if (on[i]) s_view[i].take_off("the ears");
}
void func_000B4C98(ppu_context* ctx)
{
    const uint32_t c = (uint32_t)ctx->gpr[3] - VIEW_SCREEN + VIEW_CAR_CAMERA; for (View& v : s_view) if (v.s_on && !v.s_in && c == v.s_w.c) { v.names(ctx); return; }
    View::names_from_above(ctx, c);
}
float tm_newcars_name_up(float x, float y, float z);      /* tm_newcars_special.cpp */
void func_001382B8(ppu_context* ctx)
{
    const uint32_t at_ = (uint32_t)ctx->gpr[4]; const float z_ = rf(at_ + 8), up_ = tm_newcars_name_up(rf(at_), rf(at_ + 4), z_); if (up_ > 0) wf(at_ + 8, z_ + up_);
    const uint32_t screen = (uint32_t)ctx->gpr[5]; View* on = nullptr; if (ok(screen)) for (View& v : s_view) if (v.s_on && !v.s_in && (int8_t)vm_read8(screen + 0x174u) == v.s_w.view) on = &v;
    const uint32_t out = (uint32_t)ctx->gpr[3]; tm_wide_name(true, out, false);
    if (on) on->lay_over_for_marks(); func_001382B8_lifted(ctx); if (on) on->take_off_marks();
    if (up_ > 0) {      /* never higher on the screen than right under the program's line "Soul Dragger 26 damage": held before one's own nose the name would stand in the middle of it */
        wf(at_ + 8, z_); const uint32_t rect = 0x01A41520u + 16u * (ok(screen) ? vm_read8(screen + 0x174u) & 3u : 3u); constexpr float UNDER = 152;
        if (rf(out + 8) == 1 && rf(rect + 12) - 8388608.f > 700 && rf(out + 4) < UNDER) wf(out + 4, UNDER); }
    tm_wide_name(false, out, (uint32_t)ctx->gpr[3] == 1);
}
void func_000D6D60(ppu_context* ctx)
{
    const uint32_t ring = (uint32_t)ctx->gpr[3]; const int view = (int)(ctx->gpr[4] & 255);
    func_000D6D60_lifted(ctx); if (ok(ring)) for (View& v : s_view) if (v.s_on && !v.s_in && view == v.s_w.view) { v.ring_on_target(ring); return; }
}
void func_000ABAA8(ppu_context* ctx)
{
    /* The title eases this one from where it stood in the frame before: that has to be its own place. (Not when the car is gone: the mark went with it.) */
    const auto there = [](uint32_t a) { for (uint32_t i = 0; i < TM_DRIVERS; i++) if (vm_read32(VEHICLES + 4 * i) == a) return vm_read32(a + V_TYPE) == 912; return false; };
    for (View& v : s_view) if (v.s_moved) { if (there(v.s_moved_car) && vm_read32(v.s_moved_car + 0x2FD0u) == v.s_moved) wp(v.s_moved + 0x40u, v.s_own); v.s_moved = 0; }
    func_000ABAA8_lifted(ctx); for (View& v : s_view) if (v.s_on && !v.s_in && there(v.s_w.car) && vm_read32(v.s_w.car + 0x2FE8u) == (uint32_t)v.s_w.view) v.gunner_mark();
}
void func_0099BD50(ppu_context* ctx)
{
    /* Effects are asked for while the title's camera is in its place. One that only the turned picture shows would never be made: what the player looks at loses its health without a hit to be seen. */
    const View* ask = nullptr; for (const View& v : s_view) if (v.s_on && !v.s_in && (uint32_t)ctx->gpr[3] == v.s_w.v) { ask = &v; break; }
    const auto ball = ctx->vr[2];
    func_0099BD50_lifted(ctx); if (!ask || (uint32_t)ctx->gpr[3]) return;
    /* So the same question about that one. Its planes are all the function reads; they stand below the stack meanwhile (it has no frame of its own). */
    const uint32_t planes = ((uint32_t)ctx->gpr[1] - 0x300u) & ~15u; memcpy(vm_base + planes, ask->s_turned + CAM_PLANES, 0x60);
    ctx->vr[2] = ball; ctx->gpr[3] = planes - CAM_PLANES; func_0099BD50_lifted(ctx); s_only += (uint32_t)ctx->gpr[3] != 0;
}

/* ---- For the cameras of somebody who only watches (tm_watch_cam.cpp), with the same rays. ---- */
double tm_look_room(ppu_context* ctx, uint32_t car, const double from[3], const double eye[3])      /* how far out a camera can stand on this way, 0..1; the car itself (0: none) is not in the way */
{
    Frame f(ctx, 0x600u); const uint32_t node = ok(car) ? vm_read32(car + V_NODE) : 0; const uint8_t seen = ok(node) ? vm_read8(node + 0xFu) & 0x40u : 0; if (seen) vm_write8(node + 0xFu, vm_read8(node + 0xFu) & ~0x40u);
    const double t = s_view[0].room(f, { from[0], from[1], from[2] }, { eye[0], eye[1], eye[2] }); if (seen) vm_write8(node + 0xFu, vm_read8(node + 0xFu) | 0x40u); return std::clamp(t, 0.0, 1.0);
}
bool tm_look_ground(ppu_context* ctx, const double at[3], double above, double below, double* z)      /* the ground under (or a little over) this place */
{
    Frame f(ctx, 0x400u); View::Land h{}; if (!View::land(f, { at[0], at[1], at[2] + above }, { at[0], at[1], at[2] - below }, h) || h.normal.z <= View::GROUND) return false; *z = h.at.z; return true;
}
bool tm_look_slide(ppu_context* ctx, const double from[3], double to[3], double room, double go[3])      /* flies from `from` to `to`, never nearer than `room` to the map: along a wall instead of into it; go: its speed, what goes into the wall is taken away. true: something was in the way */
{
    Frame f(ctx, 0x400u); const P3 a = { from[0], from[1], from[2] }; P3 b = { to[0], to[1], to[2] }, v = { go[0], go[1], go[2] }; bool any = false;
    for (int i = 0; i < 4; i++) {
        const P3 d = b - a; const double l = len(d); if (l < 1e-6) break; View::Land h{}; if (!View::land(f, a, b + d * (room / l), h)) break; any = true; if (i == 3 || !(len(h.normal) > 0.5)) { b = a; v = {}; break; }
        const double in = std::min(room, std::max(dot(a - h.at, h.normal), 0.5) + 0.05) - dot(b - h.at, h.normal); if (in <= 0) break; b = b + h.normal * in; if (const double w = dot(v, h.normal); w < 0) v = v - h.normal * w; }      /* one that came too near along the wall goes out a little with every picture, not at once */
    to[0] = b.x; to[1] = b.y; to[2] = b.z; go[0] = v.x; go[1] = v.y; go[2] = v.z; return any;
}
bool tm_look_clear(ppu_context* ctx, const double from[3], const double to[3])      /* nothing of the map between the two */
{
    Frame f(ctx, 0x400u); View::Land h{}; return !View::land(f, { from[0], from[1], from[2] }, { to[0], to[1], to[2] }, h);
}

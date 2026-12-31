// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Whom somebody who watches looks at, and from where (tm_watch.cpp). BCUS98106 1.06.
 *
 * The title follows for him: u8[C+0x10] is the place he looks at, u8[camera+0x21] the vehicle, 0x00074B10 sets how. Its own way there, 0x00077E08, finds cars of people only (0x001DB530) and fades in; go() does the rest
 * of what it does for any car, as a hard cut. Its next and previous leave the bots out too, ours take them behind the people. That camera of the title's goes on behind the car all the time: it is what the title asks about the
 * picture's player, and its numbers for a car (how far behind, how high) are the ones used here.
 *
 * The picture has cameras of its own, laid over the title's when it has made them (0x0004A78C, tm_look.cpp): CHASE and CLOSE behind the car, WIDE from above, with the one he fights in the picture too, ORBIT around it, FREE for the
 * hand. They stand still against the car's shaking and wheel round with it softly; the time is the title's own step, so they never tremble against the car. Something in the way brings them nearer at once, and they go out again slowly.
 * To somebody near and in sight the picture glides, to all others it cuts. At a cut the title's picture of "the frame before" is made anew too, or its motion blur would smear the first one; it is told of the cut one picture ahead.
 * When the followed one is gone the title jumps to the next person in the same frame (0x000D3908). Here the picture stays with the wreck for a moment, and he may be back by then.
 * TM_WATCH_TRACE=file (testing): a line a frame.
 */
#include <atomic>
#include <cstring>
#include <string>
#include "tm_watch.h"
#include "tm_watch_in.h"
#include "tm_test_env.h"
#include "../../ps3recomp/libs/input/cellPad.h"
bool tm_mouse_page(void);      /* tm_mouse.cpp: a page is open over the match */
double tm_look_room(ppu_context* ctx, uint32_t car, const double from[3], const double eye[3]); bool tm_look_ground(ppu_context* ctx, const double at[3], double above, double below, double* z), tm_look_clear(ppu_context* ctx, const double from[3], const double to[3]), tm_look_slide(ppu_context* ctx, const double from[3], double to[3], double room, double go[3]);      /* tm_look.cpp */
using namespace tm_watch_in;

namespace {
constexpr uint32_t CAMERAS = 0x01A41570u, CAM_ROWS = 0x2E0u /* right, ahead, up, place */, CAM_LENS = 0x32Cu, CAM_NEW = 0x33Au, M_FOLLOWS = 0x21u, M_AWAY = 0x134u, M_HIGH = 0x138u /* the title's numbers for this car */, M_WAY = 0x174u /* 1 near, 2 middle, 3 far */, V_NUMBER = 0x4F54u, N_ROWS = 0x10u, N_PLACE = 0x40u,
    VIEWS = 0x00FBB010u, V_KIND = 0x24A0u /* 0 no camera, 1 the one behind a car */, STEP = 0x017DFE70u /* seconds since the last picture, a double */, LENS_AT_REST = 0x018EF044u /* f32, the title's (593F1C): half the picture's width, a foot away */, SET_LENS = 0x00680B48u, FRAME = 0x0194B524u;
constexpr double PI = 3.14159265358979, DEG = PI / 180;
/* All that makes the pictures what they are. Feet, seconds, degrees. */
constexpr double STAYS = 2.5 /* with the wreck */, GLIDE_NEAR = 150, GLIDE_TURN = 75, GLIDE = 1.0, GLIDE_SAME = 0.9 /* the same car, seen another way */, LIFT = 55 /* degrees: so far WIDE and ORBIT rise over what stands in their way */, LIFT_SPEED = 70,
    TURNS = 200 /* degrees a second: faster than that no picture turns after its car */, LAGS = 5 /* so far the camera stays behind in height */, LOW = 0.40, HIGH = 0.52 /* so far from the middle of the picture he stands at most, of its half: under that is his plate, over it the clock */,
    IN = 28, IN_SOON = 13 /* how fast it comes nearer: the wall is there; it will be */, SOON = 0.33 /* seconds */, OUT = 45 /* feet a second */, OUT_SOFT = 0.3 /* seconds until it goes so fast */, OUT_WAITS = 0.35, FLOOR = 2.2,
    FREE_SPEED = 90, FREE_FAST = 3, FREE_SOFT = 0.22, FREE_TURN = 115, FREE_LOOK_SOFT = 0.09, LEASH = 1500, LOOK_TURN = 140, LOOK_WAITS = 2.5, PER_COUNT = 0.07;
struct How { const char* name; double away, high, ahead, over, side, turns /* how long it takes to wheel round */, bob /* how much of the car's shaking stays out */; };
const How HOW[WAYS] = { { "CHASE", 1.12, 1.05, 12, 2.5, 0, 0.20, 0.10 }, { "CLOSE", 0.80, 0.82, 10, 1.5, 1.6, 0.12, 0.05 }, { "WIDE", 2.5, 2.9, 14, 3.0, 0, 0.60, 0.25 }, { "ORBIT", 1.45, 1.25, 0, 2.5, 0, 0, 0.30 }, { "FREE CAMERA", 1.8, 2.0, 10, 3.0, 0, 0.3, 0.1 } };
constexpr double ORBIT_TURN = 15 /* degrees a second */;

P3 read3(uint32_t a) { return { vm_f32(a), vm_f32(a + 4), vm_f32(a + 8) }; }
void write3(uint32_t a, const P3& p) { const float f[3] = { (float)p.x, (float)p.y, (float)p.z }; for (int i = 0; i < 3; i++) { uint32_t u; memcpy(&u, f + i, 4); vm_write32(a + 4 * i, u); } }
P3 unit(const P3& a) { const double l = len(a); return l > 1e-9 ? a * (1 / l) : P3{ 0, 1, 0 }; }
P3 cross(const P3& a, const P3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
P3 mix(const P3& a, const P3& b, double t) { return a + (b - a) * t; }
P3 flat(double yaw) { return { std::sin(yaw), std::cos(yaw), 0 }; }
double yaw_of(const P3& d) { return std::atan2(d.x, d.y); }
double turn(double a) { return std::remainder(a, 2 * PI); }
double soft(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * t * (t * (t * 6 - 15) + 10); }
double part(double dt, double seconds) { return seconds > 0 ? 1 - std::exp(-dt / seconds) : 1; }
double step() { double d; const uint64_t b = vm_read64(STEP); memcpy(&d, &b, 8); return d > 0 && d < 10 ? std::min(d, 0.1) : 0; }

/* ---- the cars, as the title's last picture has them ---- */
Car s_car[PLACES];
bool there(int i) { if (!seat(i) || tm_watches((uint32_t)i)) return false; const uint32_t w = vm_read32(driver_of((uint32_t)i) + C_WHO); return (w & 3u) && !(w & 4u) && vm_read32(player((uint32_t)i) + P_STATE) == 12u && on_map((uint32_t)i); }
bool man(int i) { return vm_read32(driver_of((uint32_t)i) + C_WHO) & 1u; }
void look_at_cars(double dt)
{
    for (int i = 0; i < (int)PLACES; i++) {
        Car& c = s_car[i]; const bool was = c.there; const uint32_t v = there(i) ? vehicle((uint32_t)i) : 0, n = v ? vm_read32(v + V_NODE) : 0; c.there = n >= 0x10000u && n < 0xC0000000u; if (!c.there) continue;
        const P3 at = read3(n + N_PLACE), d = at - c.at; c.nose = read3(n + N_ROWS + 0x10u); c.upright = vm_f32(n + N_ROWS + 0x28u);
        if (!was || len(d) > 30 + 400 * dt) c.go = {}; else if (dt > 0) c.go = mix(c.go, d * (1 / dt), part(dt, 0.08));      /* new, or carried off */
        c.at = at; c.speed = len(c.go); }
}

/* ---- one camera with one car ---- */
struct Pose { P3 eye, fwd; };
struct Rig {
    int place = -1, way = CHASE, foe = -1; bool fresh = true;
    double yaw = 0, spin = 0 /* where is ahead for it, and how fast that turns */, aim = 0 /* what it turns to */, high = 0 /* the car's, without its shaking */, slope = 0, round = 0 /* ORBIT */, out = 1, comes = 0 /* how fast out changes */, to = 1, near = 1 /* out, softly: what the look goes by */, waits = 0, room = 1, up = 0, lift = 0, lift_to = 0, lift_goes = 0, asks = 0, with = 0 /* how much the other one counts, 0..1 */, far = 100, below = 0 /* how far away he is, how much higher */; P3 at{}, coast{}, stood{}, goes{} /* where the picture stood, and how it goes itself: it swings around him, too */; bool stands = false;
    double away = 26, tall = 9;      /* the title's for this car */
};
Rig s_rig, s_old; double s_glide = 1, s_long = 1; bool s_cut, s_snap /* a wall came between: at once nearer by more than a car's length. For the motion blur that is a cut too */;      /* the camera; the one it comes from, and how far it has come (1: there) */
Pose s_from, s_pose; bool s_kept, s_same; double s_turned;                        /* where a glide out of FREE begins; the picture's last pose; the glide stays with its car */
int s_follow = -1, s_behind = -1; double s_gone, s_since; bool s_was_there;      /* the place; the one this picture stands right behind; how long he is gone; since the last cut */
double s_look[2], s_push[2], s_rest = 9, s_zoom = 1;             /* the hand: degrees around the car and up; their way back; how much farther */
struct { P3 eye{}, go{}; double yaw = 0, pitch = 0, turns[2] = {}; } s_free;
double s_lens = 0.42 /* half the picture's height, a foot away */; bool s_told /* the title knows of the cut */, s_end; double s_pressed, s_ended;
double s_hand[2];                                                /* what of the mouse's way is not yet done */
/* The step the cars have made since the picture before. The title's clock is one picture ahead of them: a car's way from picture to picture fits the step BEFORE this one (its speed then changes by 0.4 % from picture to picture;
 * with this picture's own step by 29 %, 12-29). With the wrong one every camera trembled against its car whenever two pictures did not take equally long. */
double s_dt, s_next;
int s_sharp;                                                     /* so many pictures more without the motion blur: a cut */
std::atomic<int> s_step, s_turn, s_ask_free, s_ask_director;     /* asked for with a button, on the thread that reads the controllers */

double heading(const Rig& r, const Car& c)      /* where the car goes: its nose, and in a slide also the way it slides; a car that is whirled round has none */
{
    if (r.foe >= 0 && s_car[r.foe].there) { const P3 d = s_car[r.foe].at - c.at; if (std::hypot(d.x, d.y) > 12) return yaw_of(d); }
    const double level = std::hypot(c.nose.x, c.nose.y), ground = std::hypot(c.go.x, c.go.y); if (level < 0.45 || c.upright < 0.3) return r.yaw;
    const P3 nose = { c.nose.x / level, c.nose.y / level, 0 }; if (ground < 15) return yaw_of(nose);
    const P3 way = { c.go.x / ground, c.go.y / ground, 0 }; return dot(nose, way) > 0 ? yaw_of(nose * 0.6 + way * 0.4) : yaw_of(nose);
}
double over_roof(const Rig& r) { return std::clamp(r.tall, 6.0, 13.0); }
void settle(Rig& r, double dt)      /* the car's moves, taken in softly */
{
    const Car& c = s_car[r.place]; const How& h = HOW[r.way]; if (r.foe >= 0 && !s_car[r.foe].there) r.foe = -1;      /* he is gone, and the picture slowly forgets him */
    if (r.foe >= 0) { const P3 d = s_car[r.foe].at - c.at; const double k = r.fresh || r.with <= 0 ? 1 : part(dt, 0.25); r.far += (len(d) - r.far) * k; r.below += (d.z - r.below) * k; } r.with = r.fresh ? r.foe >= 0 : std::clamp(r.with + (r.foe >= 0 ? dt : -dt) / 1.1, 0.0, 1.0);
    if (!c.there) { r.at = r.at + r.coast * dt; r.coast = r.coast * std::exp(-dt / 0.18); r.spin *= std::exp(-dt / 0.2); r.yaw += r.spin * dt; return; }      /* gone: it comes to rest with the wreck */
    const double level = std::max(std::hypot(c.nose.x, c.nose.y), 0.35), slope = std::clamp(c.nose.z / level, -0.7, 0.7), to = heading(r, c);
    if (r.fresh) { r.fresh = false; r.yaw = r.aim = to; r.spin = 0; r.high = c.at.z; r.slope = slope; r.round = to + 2.2; }
    const double w = 2 / (r.with > 0 ? 0.45 : std::max(h.turns, 0.05)), far = turn(to - r.aim), most = TURNS * DEG * dt; r.aim = turn(r.aim + std::clamp(far, -most, most)); const double x = turn(r.yaw - r.aim), j = r.spin + w * x, e = std::exp(-w * dt);      /* a damped spring, the same at every frame rate */
    r.yaw = turn(r.aim + (x + j * dt) * e); r.spin = std::clamp((r.spin - w * j * dt) * e, -260 * DEG, 260 * DEG); if (r.foe >= 0) r.spin = std::clamp(r.spin, -110 * DEG, 110 * DEG);
    r.high = std::fabs(c.at.z - r.high) > 60 ? c.at.z : std::clamp(r.high + (c.at.z - r.high) * part(dt, h.bob), c.at.z - LAGS, c.at.z + LAGS); r.slope += (slope - r.slope) * part(dt, 0.30);
    r.at = { c.at.x, c.at.y, r.high }; r.coast = c.go; r.round = turn(r.round + ORBIT_TURN * DEG * dt);
}
/* Where it wants to stand, and what it looks at. */
void wish(const Rig& r, bool hand, P3& eye, P3& look)
{
    const How& h = HOW[r.way]; const double by = hand ? s_look[0] * DEG : 0, up = (hand ? s_look[1] * DEG : 0) + r.lift * DEG, zoom = hand ? s_zoom : 1, speed = s_car[r.place].there ? std::hypot(r.coast.x, r.coast.y) : 0;
    double away = r.away * h.away * zoom, high = r.tall * h.high * (zoom > 1 ? 0.4 + 0.6 * zoom : zoom), ahead = h.ahead, over = h.over;
    if (r.way == ORBIT) { const P3 d = flat(r.round + by); const double a = std::atan2(high, away) + up, l = std::hypot(away, high); eye = r.at - d * (l * std::cos(std::clamp(a, -0.1, 1.3))) + P3{ 0, 0, l * std::sin(std::clamp(a, -0.1, 1.3)) }; look = r.at + P3{ 0, 0, over }; return; }
    const P3 to = flat(r.yaw), from = flat(r.yaw + by), right = { from.y, -from.x, 0 };
    if (r.with > 0) {      /* over his shoulder to the other one: the farther that one is, the flatter */
        const double t = soft(r.with), l = std::max(r.far, 1.0), a = std::min(0.45 * l, 70.0); away += (r.away * 1.55 * zoom - away) * t; high += (r.tall * std::clamp(2.4 - l / 220, 1.25, 2.1) * zoom - high) * t; ahead += (a - ahead) * t; over += (2 + std::clamp(r.below, -60.0, 60.0) * a / l - over) * t; }
    else if (r.way == CHASE || r.way == CLOSE) away *= 1 + 0.12 * std::clamp((speed - 40) / 130, 0.0, 1.0);
    const double a = std::clamp(std::atan2(high, away) + up, -0.12, 1.35), l = std::hypot(away, high), turned = 1 - (1 - std::clamp(std::fabs(by) / 1.6, 0.0, 1.0)) * std::clamp((58 * DEG - a) / (32 * DEG), 0.0, 1.0);      /* from the side or steeply from above it looks at him, not where he drives */
    eye = r.at - from * (l * std::cos(a)) + right * h.side + P3{ 0, 0, l * std::sin(a) - r.slope * away * 0.5 * std::cos(by) };
    look = r.at + to * (ahead * (1 - turned)) + P3{ 0, 0, over + r.slope * ahead * 0.6 * (1 - turned) };
}
/* WIDE and ORBIT stand far out, where a house is soon between them and the car: they look ahead and rise over it, and come down again when nothing is there any more. */
double sees(ppu_context* ctx, Rig r, uint32_t v, bool hand, double lift, double ahead) { r.lift = lift; r.at = r.at + P3{ r.coast.x, r.coast.y, 0 } * ahead; r.round = turn(r.round + ORBIT_TURN * DEG * ahead); P3 e, l; wish(r, hand, e, l); const P3 f = r.at + P3{ 0, 0, over_roof(r) }; return tm_look_room(ctx, v, &f.x, &e.x); }
void rise(ppu_context* ctx, Rig& r, uint32_t v, double dt, bool hand)
{
    if (r.way != WIDE && r.way != ORBIT) return; const double soon = s_car[r.place].there ? 0.7 : 0;
    if ((r.asks -= dt) <= 0) {      /* ten times a second */
        r.asks = 0.1; const double now = std::min(sees(ctx, r, v, hand, r.lift_to, 0), sees(ctx, r, v, hand, r.lift_to, soon));
        if (now < 0.9 && r.lift_to < LIFT) { double best = now, at = r.lift_to; for (const double l : { r.lift_to + 14, r.lift_to + 30, LIFT }) { const double t = std::min(sees(ctx, r, v, hand, std::min(l, LIFT), 0), sees(ctx, r, v, hand, std::min(l, LIFT), soon)); if (t > best + 0.1) { best = t; at = std::min(l, LIFT); } if (best > 0.9) break; } r.lift_to = at; r.asks = 0.3; }
        else if (now >= 0.99 && r.lift_to > 0) { const double l = std::max(r.lift_to - 12, 0.0); if (sees(ctx, r, v, hand, l, 0) >= 0.99 && sees(ctx, r, v, hand, l, soon) >= 0.99) r.lift_to = l; r.asks = 0.4; } }
}
void lifts(Rig& r, double dt)
{
    const double x = r.lift - r.lift_to, w = 2 / 0.30, j = r.lift_goes + w * x, e = std::exp(-w * dt); r.lift = r.lift_to + (x + j * dt) * e; r.lift_goes = std::clamp((r.lift_goes - w * j * dt) * e, -LIFT_SPEED, 2 * LIFT_SPEED);
}
void nearer(Rig& r, double dt, double w) { const double x = r.out - r.to; r.comes = std::max(r.comes, -w * x) /* never past it */; const double j = r.comes + w * x, e = std::exp(-w * dt); r.out = r.to + (x + j * dt) * e; r.comes = (r.comes - w * j * dt) * e; }      /* a damped spring: it does not start with a jerk */
void farther(Rig& r, double dt, double l)      /* on its way in no longer: it comes to rest, waits, and goes out again, with a soft start and end */
{
    if (r.comes < 0) { r.comes = r.comes * std::exp(-dt / 0.05); if (r.comes > -0.02) r.comes = 0; r.out += r.comes * dt; } if ((r.waits -= dt) > 0 || r.comes < 0) { if (r.comes > 0) r.comes *= std::exp(-dt / 0.05); r.out = std::min(r.out + std::max(r.comes, 0.0) * dt, r.to); return; }
    r.comes = std::min({ r.comes + OUT / l / OUT_SOFT * dt, OUT / l, (r.to - r.out) * 8 + 0.02 }); r.out = std::min(r.to, r.out + r.comes * dt); if (r.out >= r.to) r.comes = 0;
}
/* feels: with walls and ground. Without, what it is doing goes on (the camera a glide comes from: it must not stop dead in its first picture). */
Pose pose(ppu_context* ctx, Rig& r, double dt, bool hand, bool feels)
{
    if (dt > 0) { if (feels) rise(ctx, r, s_car[r.place].there ? vehicle((uint32_t)r.place) : 0, dt, hand); if (r.way == WIDE || r.way == ORBIT) lifts(r, dt); if (!feels && r.comes < 0) nearer(r, dt, IN); r.near += (r.out - r.near) * (r.stands ? part(dt, 0.09) : 1); } P3 eye, look; wish(r, hand, eye, look); const Car& c = s_car[r.place]; const uint32_t v = c.there ? vehicle((uint32_t)r.place) : 0; const P3 from = r.at + P3{ 0, 0, over_roof(r) }; const double l = std::max(len(eye - from), 1.0);
    if (feels) {
        /* Now, and where it will stand in a third of a second, with him and with its own turn round him: so it comes in before the wall is there. What was in the way for one picture only, the edge of a post, does not count. */
        const double now = tm_look_room(ctx, v, &from.x, &eye.x); double free = std::max(now, r.room), w = IN; r.room = now;
        if (now >= 1 && c.there && dt > 0) { Rig q = r; q.at = q.at + q.coast * SOON; q.yaw = turn(q.yaw + std::clamp(q.spin * SOON, -1.2, 1.2)); q.round = turn(q.round + ORBIT_TURN * DEG * SOON); P3 e, at; wish(q, hand, e, at); const P3 f = q.at + P3{ 0, 0, over_roof(q) };
            if (len(e - eye) > 4) { const double t = tm_look_clear(ctx, &from.x, &f.x) ? tm_look_room(ctx, v, &f.x, &e.x) : 1; if (t < free) { free = t; w = IN_SOON; } } }
        const double was = r.out; r.to = free; if (free < r.out) { nearer(r, dt, w); if (const double most = std::max(now, r.room) + (r.way == WIDE || r.way == ORBIT ? 14 : 3) / l; r.out > most) { r.out = most; } r.waits = OUT_WAITS; } else if (dt > 0) farther(r, dt, l);
        r.out = std::clamp(r.out, 0.05, 1.0); if ((was - r.out) * l > 12) s_snap = true; }
    eye = from + (eye - from) * r.out; if (!r.stands) r.near = r.out; if (r.near < 0.8) { const double t = soft((0.8 - r.near) / 0.45); look = mix(look, r.at + flat(r.yaw) * 4, t); }      /* pressed against him by a wall: it looks down at him, not away over him */
    if (feels) {      /* over the ground, and over what lies on it: a curb, a car or the top of a wall seen up to a third of a second ahead on its own way, so it rises softly */
        if (dt > 0) { if (r.stands) { P3 v2 = (eye - r.stood) * (1 / dt); if (const double q = len(v2); q > 260) v2 = v2 * (260 / q); r.goes = r.goes + (v2 - r.goes) * part(dt, 0.06); } r.stood = eye; r.stands = true; }
        double z, need = 0, soon = 0; if (tm_look_ground(ctx, &eye.x, 5, FLOOR, &z)) need = std::max(z + FLOOR - eye.z, 0.0); for (const double in : { 0.14, 0.32 }) { const P3 go = r.goes * in, e = eye + go; if (len(go) > 3 && tm_look_ground(ctx, &e.x, 6, FLOOR, &z)) soon = std::max(soon, z + FLOOR - std::max(e.z, eye.z)); }
        const double to = std::max(need, soon); r.up = to > r.up ? r.up + (to - r.up) * part(dt, 0.09) : std::max(to, r.up - std::min(16.0, 2 + 4 * r.up) * dt); if (need > r.up + 1.4) { if (need > r.up + 4) s_snap = true; r.up = need - 1.4; } }
    eye.z += r.up; P3 fwd = unit(look - eye);
    /* He stays clear of his plate at the bottom and of the clock at the top, on a slope too: the picture tips after him, softly. */
    const P3 him = unit(r.at + P3{ 0, 0, 1 } - eye); const double tips = std::asin(std::clamp(fwd.z, -1.0, 1.0)), is = tips - std::asin(std::clamp(him.z, -1.0, 1.0)), most = std::atan((is > 0 ? LOW : HIGH) * s_lens), free = 0.7 * most, over = std::fabs(is) - free;
    if (over > 0 && std::hypot(fwd.x, fwd.y) > 0.05) { const double q = tips - std::clamp((r.near - 0.45) / 0.3, 0.0, 1.0) * std::copysign(over - (most - free) * (1 - std::exp(-over / (most - free))), is), n = std::hypot(fwd.x, fwd.y); fwd = { fwd.x / n * std::cos(q), fwd.y / n * std::cos(q), std::sin(q) }; }
    return { eye, fwd };
}

Pose around(const Pose& a, const Pose& b, const P3& car, double t)      /* from one place to another around the same car, never through it */
{
    const P3 p = a.eye - car, q = b.eye - car; const double pl = std::hypot(p.x, p.y), ql = std::hypot(q.x, q.y), from = yaw_of(p), l = pl + (ql - pl) * t; const P3 eye = car + flat(from + turn(yaw_of(q) - from) * t) * l + P3{ 0, 0, p.z + (q.z - p.z) * t };
    return { eye, unit(mix(a.eye + a.fwd * pl, b.eye + b.fwd * ql, t) - eye) };
}

/* ---- the hand ---- */
double curve(double a) { const double m = std::fabs(a), t = std::clamp((m - 0.12) / 0.86, 0.0, 1.0); return std::copysign(std::pow(t, 1.7), a); }
void hand(double dt, const Sticks& s, double mouse_x, double mouse_y, int notches)      /* around the car, and back behind it when he lets go and the car drives */
{
    const double x = curve(s.look_x), y = curve(s.look_y); if (x || y || mouse_x || mouse_y) s_rest = 0; else s_rest += dt;
    s_hand[0] += mouse_x * PER_COUNT; s_hand[1] += mouse_y * PER_COUNT; const double k = part(dt, 0.045); const double d[2] = { s_hand[0] * k, s_hand[1] * k }; s_hand[0] -= d[0]; s_hand[1] -= d[1];
    for (int i = 0; i < 2; i++) s_push[i] += ((i ? y : x) * LOOK_TURN * (i ? 0.6 : 1) - s_push[i]) * part(dt, 0.08);
    s_look[0] = std::remainder(s_look[0] + s_push[0] * dt + d[0], 360.0); s_look[1] = std::clamp(s_look[1] - s_push[1] * dt - d[1], -25.0, 62.0);
    if (s_rest > LOOK_WAITS && s_rig.place >= 0 && s_car[s_rig.place].speed > 15 && s_rig.way != ORBIT) for (double& a : s_look) a *= std::exp(-dt / 0.35);
    const double up = curve(s.up); s_zoom = std::clamp(s_zoom * std::exp2(-1.3 * up * dt - 0.18 * notches), 0.5, 2.0);
}
void fly(ppu_context* ctx, double dt, const Sticks& s, double mouse_x, double mouse_y)
{
    auto& f = s_free; s_hand[0] += mouse_x * PER_COUNT; s_hand[1] += mouse_y * PER_COUNT; const double k = part(dt, 0.045), d[2] = { s_hand[0] * k, s_hand[1] * k }; s_hand[0] -= d[0]; s_hand[1] -= d[1];
    f.turns[0] += (curve(s.look_x) * FREE_TURN - f.turns[0]) * part(dt, FREE_LOOK_SOFT); f.turns[1] += (curve(s.look_y) * FREE_TURN * 0.7 - f.turns[1]) * part(dt, FREE_LOOK_SOFT);
    f.yaw = turn(f.yaw + (f.turns[0] * dt + d[0]) * DEG); f.pitch = std::clamp(f.pitch + (f.turns[1] * dt + d[1]) * DEG, -85 * DEG, 85 * DEG);
    const P3 ahead = flat(f.yaw) * std::cos(f.pitch) + P3{ 0, 0, std::sin(f.pitch) }, right = { std::cos(f.yaw), -std::sin(f.yaw), 0 }; const double speed = FREE_SPEED * (s.fast ? FREE_FAST : 1);
    P3 want = right * curve(s.x) + ahead * curve(s.y) + P3{ 0, 0, curve(s.up) }; if (const double l = len(want); l > 1) want = want * (1 / l);
    f.go = mix(f.go, want * speed, part(dt, FREE_SOFT)); const P3 was = f.eye; P3 to = was + f.go * dt; if (len(to - was) > 1e-4) tm_look_slide(ctx, &was.x, &to.x, 2, &f.go.x);      /* along walls and hills, never into them: behind them all is black */
    double z; if (tm_look_ground(ctx, &to.x, 2 * len(to - was) + 4, FLOOR, &z) && to.z < z + FLOOR && was.z >= z - 3) { to.z = z + FLOOR; f.go.z = std::max(f.go.z, 0.0); }      /* over the ground, never into it */
    double near = 1e9; int at = -1; for (int i = 0; i < (int)PLACES; i++) if (s_car[i].there) if (const double l = len(s_car[i].at - to); l < near) { near = l; at = i; }
    if (at >= 0 && near > LEASH) to = s_car[at].at + (to - s_car[at].at) * (1 - (1 - LEASH / near) * part(dt, 0.4));      /* nobody gets lost */
    f.eye = to;
}
void begin_free(const Pose& p) { s_free = {}; s_free.eye = p.eye; s_free.yaw = yaw_of(p.fwd); s_free.pitch = std::asin(std::clamp(p.fwd.z, -0.99, 0.99)); s_hand[0] = s_hand[1] = 0; }

void go(ppu_context* ctx, int place)      /* the title's camera goes behind this one */
{
    const int me = my_place(); if (me < 0) return; vm_write8(driver_of((uint32_t)me) + C_FOLLOWS, (uint8_t)place);
    const uint32_t v = vehicle((uint32_t)place); if (!v) return; vm_write8(CAMERA + M_FOLLOWS, vm_read8(v + V_NUMBER));
    Frame f(ctx); f.call(0x00074410u, CAMERA); const uint32_t opd = vm_read32(vm_read32(v) + 0x10u), at = opd >= 0x10000u && vm_read32(v + V_NODE) ? f.call(vm_read32(opd), v) & ~15u : 0; if (at >= 0x10000u) memcpy(vm_base + CAMERA + 0x30u, vm_base + at, 16);
    f.call(0x00074B10u, CAMERA, 7); f.call(0x00074B10u, CAMERA, 2);      /* 7 between: it does nothing for the way it has, and this is another car */
    if (vm_read32(VIEWS + V_KIND) != 1u) f.call(0x0004AAFCu, VIEWS, 0, 1);      /* the first player's view goes with this camera, as it does for the title's own spy (0x000D3794) */
}
void numbers(Rig& r)      /* how far behind this car the title stands, and how high */
{
    const double away = std::fabs(vm_f32(CAMERA + M_AWAY)), high = vm_f32(CAMERA + M_HIGH); r.away = away > 8 && away < 90 ? std::clamp(away, 19.0, 46.0) : 26; r.tall = high > 2 && high < 60 ? std::clamp(high, 7.0, 19.0) : 9;
}
/* He stands somewhere else at once: fallen out of the level and put back, or there again after his death. The picture cannot follow that, it cuts. */
bool carried_off()
{
    const Rig& r = s_rig; if (r.place < 0 || r.way == FREE) return false; const uint32_t v = there(r.place) ? vehicle((uint32_t)r.place) : 0, n = v ? vm_read32(v + V_NODE) : 0; if (n < 0x10000u || n >= 0xC0000000u) return false;
    return len(read3(n + N_PLACE) - (s_car[r.place].there ? s_car[r.place].at : r.at)) > 30 + 400 * s_dt;
}
void rest_lens(ppu_context* ctx, uint32_t v)      /* the title's own camera, behind the car all the time, narrows its lens at the start of a match and widens it for a turbo. That is its picture, not ours */
{
    const float rest = vm_f32(LENS_AT_REST); if (!(rest > 0.2f && rest < 3) || std::fabs(2 * std::atan(rest) / DEG - vm_f32(v + CAM_LENS - 8)) < 0.01) return;
    static int said; if (said++ < 4) { fprintf(stderr, "[watch] lens %.1f, back to %.1f\n", vm_f32(v + CAM_LENS - 8), 2 * std::atan(rest) / DEG); fflush(stderr); } Frame f(ctx); ctx->fpr[1] = rest; f.call(SET_LENS, v);
}
void trace(double dt, const Pose& p, bool cut)
{
    static const char* const name = tm_test_env("TM_WATCH_TRACE"); static FILE* f; if (!name) return; if (!f) { f = fopen(name, "w"); if (!f) return; fprintf(f, "frame,dt,place,way,foe,cut,glide,ex,ey,ez,fx,fy,fz,cx,cy,cz,speed,out,room,up,away,tall,there,lens,lift\n"); }
    const Car* const c = s_rig.place >= 0 ? &s_car[s_rig.place] : nullptr; const P3 at = c ? c->at : P3{};
    fprintf(f, "%u,%.5f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%.1f,%.3f,%.3f,%.2f,%.1f,%.1f,%d,%.4f,%.2f\n", vm_read32(FRAME), dt, s_rig.place, s_rig.way, s_rig.foe, cut, s_glide, p.eye.x, p.eye.y, p.eye.z, p.fwd.x, p.fwd.y, p.fwd.z, at.x, at.y, at.z, c ? c->speed : 0, s_rig.out, s_rig.room, s_rig.up, s_rig.away, s_rig.tall, c && c->there, s_lens, s_rig.lift); fflush(f);
}
}   // namespace

const Car&  tm_watch_in::car(int i) { static const Car none; return i >= 0 && i < (int)PLACES ? s_car[i] : none; }
int         tm_watch_in::followed() { return s_follow; }
int         tm_watch_in::way() { return s_rig.way; }
double      tm_watch_in::pressed() { return s_pressed; }
bool        tm_watch_in::tag_hidden(int place) { return place == s_behind; }
const char* tm_watch_in::way_name(int w) { return w >= 0 && w < WAYS ? HOW[w].name : ""; }
double      tm_watch_in::since_cut() { return s_since; }
int         tm_watch_in::other(int from, int by)
{
    int row[PLACES], n = 0, at = -1; for (int bots = 0; bots < 2; bots++) for (int i = 0; i < (int)PLACES; i++) if ((i == from || there(i)) && man(i) == !bots) { if (i == from) at = n; row[n++] = i; }
    if (!n) return -1; const int i = row[at < 0 ? 0 : (at + by + n) % n]; return there(i) ? i : -1;
}
double      tm_watch_in::room_for(ppu_context* ctx, int place, int w, int foe)
{
    if (!car(place).there) return 0; Rig r; r.place = place; r.way = w; r.foe = foe; settle(r, 0); P3 eye, look; wish(r, false, eye, look); const P3 from = r.at + P3{ 0, 0, over_roof(r) }; return tm_look_room(ctx, vehicle((uint32_t)place), &from.x, &eye.x);
}
void        tm_watch_in::show(ppu_context* ctx, int place, int w, int foe)
{
    if (!seat(place) || w < 0 || w >= WAYS) return; const bool same = place == s_follow && s_rig.place == place;
    if ((!same || s_gone > 0) && !s_end) go(ctx, place); s_gone = 0; if (!s_car[place].there) look_at_cars(0);
    if (same && w == s_rig.way && foe == s_rig.foe) return;
    Rig r; r.place = place; r.way = w; r.foe = foe; numbers(r); s_push[0] = s_push[1] = s_hand[0] = s_hand[1] = 0;
    if (same) { r.fresh = false; r.yaw = s_rig.yaw; r.aim = s_rig.aim; r.spin = s_rig.spin; r.high = s_rig.high; r.slope = s_rig.slope; r.at = s_rig.at; r.coast = s_rig.coast; r.lift = r.lift_to = r.way == WIDE || r.way == ORBIT ? s_rig.lift : 0; r.round = s_kept ? yaw_of({ s_rig.at.x - s_pose.eye.x, s_rig.at.y - s_pose.eye.y, 0 }) : s_rig.yaw + 2.2; }      /* ORBIT goes on from where the picture stands */
    /* glide: near, in sight and not half round */
    bool glide = false; if (s_kept && w != FREE && s_car[place].there) {
        Rig t = r; settle(t, 0); P3 eye, look; wish(t, false, eye, look); const double turned = std::acos(std::clamp(dot(s_pose.fwd, unit(look - eye)), -1.0, 1.0)) / DEG;
        glide = len(eye - s_pose.eye) < GLIDE_NEAR && (turned < GLIDE_TURN || (same && s_rig.way != FREE)) && tm_look_clear(ctx, &s_pose.eye.x, &eye.x); }
    s_old = s_rig; if (s_old.way == FREE) s_old.place = -1; s_rig = r; s_look[0] = s_look[1] = 0; s_rest = 9; if (!same) s_zoom = 1;
    if (glide) { s_glide = 0; s_turned = 0; s_long = same ? GLIDE_SAME : GLIDE; s_from = s_pose; s_same = same && s_old.place >= 0; } else { s_glide = 1; s_cut = !(w == FREE && same); } if (!same || s_cut) s_since = 0;
    if (w == FREE && same && s_kept) begin_free(s_pose);
    fprintf(stderr, "[watch] looks at place %d, %s%s%s\n", place, HOW[w].name, foe >= 0 ? ", with " : "", foe >= 0 ? std::to_string(foe).c_str() : ""); if (!same || s_cut) fprintf(stderr, "[watch] %s\n", glide ? "a glide" : s_cut ? "a cut" : "from here"); fflush(stderr); s_follow = place;
}
void        tm_watch_in::cam_end(ppu_context* ctx)      /* the title says who has won, over the last picture: it is his. The first place of its own order */
{
    if (s_end || !s_kept || s_rig.place < 0) return; s_end = true; s_ended = 0; look_at_cars(0); const int i = (int32_t)vm_read32(ORDER); fprintf(stderr, "[watch] the match is over: place %d has won\n", i); fflush(stderr); if (i >= 0 && i < (int)PLACES && s_car[i].there) show(ctx, i, ORBIT, -1);
}
void        tm_watch_in::ask_step(int by) { s_step += by; }
void        tm_watch_in::ask_way() { s_turn++; }
void        tm_watch_in::ask_free() { s_ask_free++; }
void        tm_watch_in::ask_director() { s_ask_director++; }
void        tm_watch_in::cam_frame(ppu_context* ctx, bool view)
{
    static int before = CHASE;      /* what FREE goes back to */
    if (!view) { s_end = s_told = false; s_sharp = 0; s_pressed = 0; s_follow = s_behind = -1; s_gone = 0; s_kept = false; s_step = 0; s_turn = 0; s_ask_free = s_ask_director = 0; s_rig = {}; s_old = {}; s_glide = 1; s_look[0] = s_look[1] = 0; s_zoom = 1; before = CHASE; director_reset(); return; }
    const double dt = step(); if (s_follow < 0) look_at_cars(0);
    if (s_ask_director.exchange(0) & 1) { director_set(!director_on()); if (director_on() && s_rig.way == FREE && there(s_follow)) show(ctx, s_follow, WIDE, -1); }
    const int by = s_step.exchange(0); const bool turns = s_turn.exchange(0) & 1, free = s_ask_free.exchange(0) & 1;
    if (by || turns || free) director_set(false);      /* the hand has it */
    if (by) { const int i = other(s_follow, by > 0 ? 1 : -1); if (i >= 0 && i != s_follow) { show(ctx, i, s_rig.way, -1); return; } }
    if (free && s_follow >= 0) { if (s_rig.way != FREE) before = s_rig.way; show(ctx, s_follow, s_rig.way == FREE ? before : (int)FREE, -1); return; }
    if (turns && s_follow >= 0) { show(ctx, s_follow, s_rig.foe >= 0 ? (int)CHASE : s_rig.way == FREE ? before : (s_rig.way + 1) % FREE, -1); return; }
    s_gone = there(s_follow) ? 0 : s_gone + std::max(dt, 0.0005);
    if (director_on()) director_frame(ctx, dt);
    if (s_gone > 0 && (!director_on() || s_follow < 0)) {
        if (s_follow >= 0 && s_rig.way != FREE && s_gone < STAYS) return;
        const int k = s_follow >= 0 ? killer(s_follow) : -1, i = there(k) ? k : other(s_follow, 1); if (i < 0) return;
        if (s_rig.way == FREE && s_follow >= 0) { go(ctx, i); s_follow = i; s_rig.place = i; s_gone = 0; return; } show(ctx, i, s_rig.way, -1); return; }
    if (s_follow >= 0 && s_gone == 0) {
        if (vm_read8(driver_of((uint32_t)my_place()) + C_FOLLOWS) != s_follow || !s_was_there) go(ctx, s_follow);      /* he is back, or the title went elsewhere */
        else if (const uint32_t way = vm_read32(CAMERA + M_WAY); way != 2u && way >= 1u && way <= 5u) { Frame f(ctx); f.call(0x00074B10u, CAMERA, 2); } }
    s_was_there = s_gone == 0;
}
void        tm_watch_camera(ppu_context* ctx)      /* the title has made the cameras of this frame (0x0004A78C) */
{
    const uint32_t v = vm_read32(CAMERAS), frame = vm_read32(FRAME); static uint32_t done; if (v < 0x10000u || v >= 0xC0000000u) return; const bool again = s_kept && done == frame; done = frame; bool cut = false;
    if (!again) { const double now = step(); s_dt = s_kept ? s_next : now; s_next = now; if (s_sharp > 0) s_sharp--; } rest_lens(ctx, v); if (const float l = vm_f32(v + CAM_LENS); l > 0.1f && l < 3) s_lens = l;
    if (!again && s_kept && !s_cut && !s_end && carried_off()) { Rig r; r.place = s_rig.place; r.way = s_rig.way; r.foe = s_rig.foe; r.away = s_rig.away; r.tall = s_rig.tall; s_old = s_rig; s_rig = r; s_glide = 1; s_cut = true; s_since = 0; fprintf(stderr, "[watch] place %d stands somewhere else: a cut\n", r.place); fflush(stderr); }
    /* What the blur of a picture goes by is one picture old: the title's own numbers of the picture before. So the last picture of the old camera says "nothing has moved", and only the next one is the new camera's. */
    if (!again && s_cut && s_kept && !s_told) {
        s_told = true; s_sharp = 2; const double dt = s_dt; look_at_cars(dt); s_since += dt; const P3 on = s_old.place >= 0 ? s_car[s_old.place].go : s_rig.way != FREE ? s_free.go : P3{}; s_pose.eye = s_pose.eye + on * dt; cut = true; if (s_end) s_ended += dt; }
    else if (!again && !(s_end && s_ended > 6)) {      /* after that the map may be on its way out: the picture stands still */
        s_told = false; const double dt = s_dt; look_at_cars(dt); s_since += dt; if (s_end) s_ended += dt; const Sticks s = sticks(); double mx = 0, my = 0; cellPad_mouse_aim(&mx, &my); int notches = cellPad_mouse_notches(); if (tm_mouse_page()) { mx = my = 0; notches = 0; }
        if (s_rig.place < 0) { if (s_kept) { write3(v + CAM_ROWS + 0x30u, s_pose.eye); vm_write8(v + CAM_NEW, 1); } return; }
        if (s_rig.way == FREE) { if (s_cut) { Rig t = s_rig; settle(t, 0); begin_free(pose(ctx, t, 0, false, true)); s_rig.fresh = false; } settle(s_rig, dt); fly(ctx, dt, s, mx, my); const double c = std::cos(s_free.pitch); s_pose = { s_free.eye, flat(s_free.yaw) * c + P3{ 0, 0, std::sin(s_free.pitch) } }; }
        else {
            hand(dt, s, mx, my, notches); settle(s_rig, dt); if (s_cut) { P3 e, l; wish(s_rig, true, e, l); const P3 from = s_rig.at + P3{ 0, 0, over_roof(s_rig) }; s_rig.out = s_rig.room = std::max(tm_look_room(ctx, s_car[s_rig.place].there ? vehicle((uint32_t)s_rig.place) : 0, &from.x, &e.x), 0.05); }
            Pose p = pose(ctx, s_rig, dt, true, dt > 0 || s_cut);
            if (s_glide < 1) {      /* the old camera goes on with its car while the picture leaves it */
                s_glide = std::min(s_glide + dt / s_long, 1.0); const double t = soft(s_glide); Pose o = s_from;
                if (s_old.place >= 0) { settle(s_old, dt); o = pose(ctx, s_old, dt, false, false); }
                if (s_same) p = around(o, p, s_rig.at, t); else { const double from = yaw_of(o.fwd), a = std::asin(std::clamp(o.fwd.z, -1.0, 1.0)), b = std::asin(std::clamp(p.fwd.z, -1.0, 1.0)); s_turned += turn(yaw_of(p.fwd) - from - s_turned); const double q = a + (b - a) * t; p = { mix(o.eye, p.eye, t), flat(from + s_turned * t) * std::cos(q) + P3{ 0, 0, std::sin(q) } }; } double z; if (tm_look_ground(ctx, &p.eye.x, 4, FLOOR, &z) && p.eye.z < z + FLOOR) p.eye.z = z + FLOOR; }
            s_pose = p; }
        cut = s_cut || s_snap; if (cut) s_sharp = 2; s_cut = s_snap = false; s_kept = true; s_behind = s_rig.way <= CLOSE && s_rig.foe < 0 ? s_rig.place : -1; s_pressed = s_rig.way != FREE && s_rig.out < 0.45 ? s_pressed + dt : 0; trace(dt, s_pose, cut); }
    const P3 right = unit(cross(s_pose.fwd, { 0, 0, 1 })), up = cross(right, s_pose.fwd); write3(v + CAM_ROWS, right); write3(v + CAM_ROWS + 0x10u, s_pose.fwd); write3(v + CAM_ROWS + 0x20u, up); write3(v + CAM_ROWS + 0x30u, s_pose.eye); vm_write8(v + CAM_NEW, 1);
    if (cut) {      /* the matrices of this picture; the scene makes them once more, and then these are the ones of "the picture before": where this camera would have stood then */
        const P3 go = s_told ? P3{} : s_rig.way == FREE ? s_free.go : s_rig.place >= 0 && s_car[s_rig.place].there ? s_car[s_rig.place].go : P3{}; write3(v + CAM_ROWS + 0x30u, s_pose.eye - go * s_dt); Frame(ctx).call(0x006808B8u, v); write3(v + CAM_ROWS + 0x30u, s_pose.eye); vm_write8(v + CAM_NEW, 1); }
}
/* tm_wide.cpp, for the renderer's list of this picture: it is the first after a cut, or beside it. The title blurs by where each thing stood in the picture before, and for a car that was not in that picture this is long ago: one smeared car. */
bool        tm_watch_sharp(void) { return s_sharp > 0; }

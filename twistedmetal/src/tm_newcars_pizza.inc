// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Pizza Boy, 930: Double Cut and 30 Minutes or Less (part of tm_newcars_special.cpp) ---- our notes 4 says what they shall be.
 *   Double Cut            (main) the two pizza cutters of his bumper leap off, grow to 5 1/2 ft and run on edge over the road, one far to the left, one far to the right; they cross through him like scissors, turn behind him and cut once more on
 *                         their way home: 2 x 18 and 2 x 10.
 *   30 Minutes or Less    (alternate) a pizza grows over his roof, flies, slaps down over a car and hangs over its windows. It cannot drive faster than 55 ft/s, and the six slices blow up one after the other: 10 + 6 x 7. Turbo throws two slices off
 *                         every half second, a jump one.
 * WHO DECIDES. The PC of Pizza Boy's driver: that he fires, at whom, whom which saw has met (PZB_CUT), on whom the pizza has landed (PZB_STUCK). Every PC moves its own picture of saws and pizza by its own clock. The victim's PC takes the points when
 * the word comes, slows his car down, and knows by itself which slices he has thrown off: what blows is only what is still there. A state that opens with a word lost is said again quickly in its first third of a second.
 * The saws belong to him: he dies, they fall. The pizza on a roof does not. Whoever has his shield up: the saw is thrown back, the pizza slides off.
 * Everything runs in steps of 1/120 second, whatever the picture does: the same way and the same points at 30 and at 165 pictures a second. Drawn by rsx_pizza.h; the cuts in the road and the cheese down to it by rsx_five.h; without them the program's particles. */
constexpr bool PZB_READY = true;
constexpr const char *PZB_MAIN = "Double Cut", *PZB_ALT = "30 Minutes or Less";      /* the line that names a hit */
enum { PZB_SAWS = 0x17 /* both saws leave; word: his prey, or 0 */, PZB_CUT = 0x18 /* a saw has met somebody; word: pzb_meets */, PZB_DOUGH = 0x19 /* the pizza grows over the roof; word: his prey */, PZB_DISC = 0x1A /* it flies; word: his prey */, PZB_STUCK = 0x1B /* it sits on a roof; word: the victim */ };
/* The numbers to play with: feet, seconds, points. */
constexpr float PZB_STEP = 1.f / 120, PZB_WAKES = .3f /* they scream on the bumper */, PZB_REACH = 240, PZB_CONE = .6f, PZB_NOBODY = 140, PZB_FAST = 185, PZB_WIDE = 38 /* so far out to the side */, PZB_TURN = .611f /* 35 degrees a second */, PZB_MOST = 330 /* the way out, whatever happens */, PZB_ROUND = .65f /* the turn behind him */,
                PZB_LOOP = 45, PZB_DRIFT = 130 /* so fast the turn follows him */, PZB_BIG = 2.75f /* half a saw */, PZB_SEEN = 3.4f /* half a saw as it is drawn: whom it meets goes by PZB_BIG */, PZB_SAID = .15f /* so long a word about a hit is said, three packets, before the next one about the same saw takes its place */, PZB_SMALL = .85f, PZB_SINK = .3f /* so deep in the road */, PZB_CUTS[2] = { 18, 10 },
                PZB_BAKES = .6f, PZB_THROW = 190, PZB_HOMES = .698f /* 40 degrees a second */, PZB_FLIES = 220, PZB_WIDE_PIE = 4.5f, PZB_ON_HIM = 7.6f /* it spreads over the car it lands on, down over his windows */, PZB_PULL = 62 /* ft: so far the cheese stretches from his roof to the pizza that flies */, PZB_SLAP = 10, PZB_BLOW = 7, PZB_SLOW = 55 /* ft/s with a whole pizza over the windows */, PZB_LIGHTER = 30 /* and so much more for each slice thrown off */, PZB_BRAKE = 260,
                PZB_BLOWS[6] = { 1.f, 1.48f, 1.96f, 2.44f, 2.92f, 3.4f }, PZB_PINGS[8] = { .34f, .56f, .78f, 1.28f, 1.76f, 2.24f, 2.72f, 3.2f }, PZB_SHAKES = .5f /* seconds of turbo for two slices */, PZB_LAST_UP = 47 /* ft/s: six feet high */;
/* His own parts, in the car's space (x right, y front, z up, origin 3.5 ft over the road), from Pizza Boy.blend (cars_build.md). Until his body is there the lender's stands in their place. */
constexpr V3 PZB_AXLE{ 2.47f, 8.42f, -2.53f } /* the axle of the right cutter; left: x turned round */, PZB_SIGN{ 0, -2.2f, 3.1f } /* the top of the sign on his roof */;
constexpr uint32_t PZB_SCREAM = 0x1927FE0u /* chainsaw_launch_alt */, PZB_DRAG = 0x1928008u /* chainsaw_drag_alt, a loop */;
constexpr float PZB_PI = 3.14159265f;

enum { PZB_NONE, PZB_HOLDS /* on the bumper, it runs up */, PZB_OUT, PZB_TURNS, PZB_HOME, PZB_LOST /* a wall on the way home, or it fell off the world */, PZB_COOLS /* on the bumper again */ };
struct PzbSaw {
    int is, leg /* 0 going, 1 coming */, road /* its cut in the road, -1 none */, marks; float age, t; V3 c /* the middle line of its way */, way, x /* where they cross */, foot /* where it touches the road */, at, axle, vel; float v, gone, far_, rem, u, wide, end /* so far beside the first man stands its own */, room /* to its side, until a wall */,
        loop, fall, r, heat, grind, lean, head /* the way it looks, radians */, next, close; bool air; uint32_t had[2] /* by player, going and coming */, tone, seed; V3 mark[RSX_SAW_WAY]; float ago[RSX_SAW_WAY];
};
struct Pzb { uint32_t v; int said; bool saws; float t, left, spark, smoke; uint32_t prey, other /* handles; the second man, if two stand side by side */; int others /* which saw has him */; uint32_t word; PzbSaw saw[2]; float beside; struct { int saw, leg; uint32_t who; } wait[12]; int waits /* hits that the others have not been told yet */; float told[2] /* since the word about this saw was last another one */; } s_pzb[SLOTS];      /* what one of them has going; said: which of the two hits now, 0 or 1 */
struct PzbRoad { V3 p[24]; int n; float age; uint32_t seed; } s_pzb_road[24];                                            /* the glowing cut in the road, the newest point first */
struct PzbSlash { uint32_t v; V3 p, n, way; float age; uint32_t seed; } s_pzb_slash[RSX_SLASHES];                       /* the cut in a car, in its own feet from the middle of its box */
struct PzbSplat { V3 at, up, vel; float size, age; int kind; uint32_t seed; } s_pzb_splat[RSX_SPLATS]; int s_pzb_splats;
enum { PZB_GROWS = 1, PZB_AIR, PZB_ON, PZB_FLOPS /* it lies on the road */ };
struct PzbPie {
    int is; uint32_t of, v /* handle: his prey, then the victim */, car /* the victim's */, seed; float age, t, left; V3 at, x, y, z, c, way, vel, from; float v_, gone, far_, rem, u, z0, fall, r, turn, spin, baked, fire; float high[RSX_PIE_GRID * RSX_PIE_GRID], wide /* so far to each side its columns reach; 0: as the rows */, roof, mid /* where it sits on the car: ahead of its origin */; float swell[6]; bool whole /* all of the roof under it is known */; unsigned slices; int blown, pings, thrown;
    float turbo, up_ /* seconds in the air */, pushed /* since a blast */, still /* a copy waits for the word */; uint32_t tone; int slot; struct { V3 b; float torn, age, a; bool on; } string[6]; bool said_;
} s_pzb_pie[8];
struct PzbBit { bool on; V3 at, x, y, z, vel; float r, turn, baked, burnt, age, spin; unsigned slices; uint32_t seed; } s_pzb_bit[8];      /* slices that fly off */
bool s_pzb_seen; int s_pzb_after;      /* the renderer draws them; so many frames it still hears of them */
Pzb& pzb_of(const Special& s) { Pzb& q = s_pzb[slot_of(s)]; if (q.v != s.veh) { q = Pzb{}; q.v = s.veh; } return q; }
uint32_t pzb_point(const Special& s, uint32_t n) { return PLACE + 0x40u * slot_of(s) + 0x10u * n; }      /* 0 and 1 the saws, 2 the pizza: points of the guest's memory that their noises follow */
uint32_t pzb_seed(uint32_t v) { static uint32_t n; return (player(v) * 7919u + ++n * 104729u) | 1u; }

bool pzb_has(int st) { return st >= PZB_SAWS && st <= PZB_STUCK; }
uint32_t pzb_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(PIZZA, pzb_of(s).said) : 0; }
/* Points: only by this, on every PC the same moment, and only for a hit that the owner's PC has said. */
void pzb_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) pzb_of(*s).said = what; five_words(PIZZA, PZB_MAIN, PZB_ALT); hurt(f, from, v, T_WIND, points, at); }
uint32_t pzb_aim(Game& f, const Special& s, bool alt, bool) { return nearest(f, s.veh, alt ? PZB_FLIES : PZB_REACH, PZB_CONE); }
bool pzb_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so */
{
    if (st < PZB_SAWS) return true; if (st == PZB_CUT) { for (int i = 0; i < 2; i++) if (const uint32_t p = target >> 5 * i & 31u; p > TM_DRIVERS) return false; return true; }
    const uint32_t v = target ? object(f, target) : 0; return !target || (v && v != s.veh);
}
void pzb_splat(int kind, V3 at, V3 up_, V3 vel, float size)
{ if (s_pzb_splats == RSX_SPLATS) { for (int i = 1; i < RSX_SPLATS; i++) s_pzb_splat[i - 1] = s_pzb_splat[i]; s_pzb_splats--; } static uint32_t n; s_pzb_splat[s_pzb_splats++] = { at, up_, vel, size, 0, kind, (++n * 2654435761u) | 1u }; }
V3 pzb_turned(V3 d, float a) { const float c = std::cos(a), s = std::sin(a); return { d.x * c - d.y * s, d.x * s + d.y * c, d.z }; }
float pzb_to_side(V3 d, V3 to) { return std::atan2(d.x * to.y - d.y * to.x, d.x * to.x + d.y * to.y); }      /* radians to the left */
/* Does the way from a to b meet the box of this car, made bigger by `by` to its sides, while something from low to high (heights of the world) goes along it? Where on that way, 0..1; -1: no. */
float pzb_meets(uint32_t v, V3 a, V3 b, float by, float low, float high)
{
    if (len(place(v) - b) > 40) return -1; const Hull h = hull(v); const Pose m = pose_of(v); const V3 mid = m.p + m.x * h.mid.x + m.y * h.mid.y + m.z * h.mid.z; const float tall = std::fabs(m.x.z) * h.half.x + std::fabs(m.y.z) * h.half.y + std::fabs(m.z.z) * h.half.z; if (low > mid.z + tall || high < mid.z - tall) return -1;
    a.z = b.z = mid.z; const V3 p = a - mid, d = b - a; const float o[2] = { dot(p, m.x), dot(p, m.y) }, w[2] = { dot(d, m.x), dot(d, m.y) }, most[2] = { h.half.x + by, h.half.y + by }; float t0 = 0, t1 = 1;
    for (int i = 0; i < 2; i++) { if (std::fabs(w[i]) < 1e-4f) { if (std::fabs(o[i]) > most[i]) return -1; continue; } float u = (-most[i] - o[i]) / w[i], q = (most[i] - o[i]) / w[i]; if (u > q) std::swap(u, q); t0 = std::fmax(t0, u); t1 = std::fmin(t1, q); if (t0 > t1) return -1; } return t0;
}
bool pzb_turbo(uint32_t v) { return rf(v + 0xAA38u) > .1f && (rf(v + 0x4D70u) > 0 || !own(v)); }      /* the button, as every PC has it, and something in the tank (seen by the builder of White Widow) */
/* How high may something be over a? At most `most`; under a bridge less. */
bool pzb_wall(Game& f, V3 a, V3 b); float pzb_ceiling(Game& f, V3 a, float most) { if (!pzb_wall(f, a, a + V3{ 0, 0, most + 1.4f })) return most; return std::fmax(rv(f.local(0) + 0x40u).z - a.z - 1.4f, 0.f); }
bool pzb_wall(Game& f, V3 a, V3 b) { return !free_line(f, a, b) && !vm_read16(f.local(0) + 0x2Au); }      /* the level itself; a saw goes through a fence */
V3 pzb_mount(uint32_t v, int i) { return out_there(v, { i ? PZB_AXLE.x : -PZB_AXLE.x, PZB_AXLE.y, PZB_AXLE.z }); }

/* ---- the saws ---- */
void pzb_cools(Special& s, Pzb& q, int i, float heat) { PzbSaw& k = q.saw[i]; k.is = PZB_COOLS; k.heat = heat; k.r = PZB_SMALL; k.marks = 0; k.road = -1; k.grind = 0; (void)s; }
void pzb_silent(Game& f, Special& s, PzbSaw& k, int i) { if (k.tone) hush(f, pzb_point(s, (uint32_t)i)); k.tone = 0; }
void pzb_wakes(Game& f, Special& s, Pzb& q)      /* they run up on the bumper */
{
    const uint32_t me = s.veh; for (int i = 0; i < 2; i++) pzb_silent(f, s, q.saw[i], i); const uint32_t seed = pzb_seed(me); q.saws = true; q.t = q.left = q.spark = 0; q.prey = s.target; q.other = 0; q.word = 0; q.waits = 0; q.told[0] = q.told[1] = 9;
    for (int i = 0; i < 2; i++) { PzbSaw& k = q.saw[i]; k = PzbSaw{}; k.is = PZB_HOLDS; k.road = -1; k.r = PZB_SMALL; k.seed = seed + 2u * (uint32_t)i; }
    const V3 at = out_there(me, { 0, PZB_AXLE.y, PZB_AXLE.z + 1 }); bang(f, me, PZB_SCREAM, at, 1.3f, -.1f); bang(f, me, storm_sound(CLASHES), at, .5f, .5f); rumble(f, me); shake(f, me, .25f);
}
/* Off they go. Both follow one middle line to where he will be, each as far out as the street allows. */
void pzb_leaves(Game& f, Special& s, Pzb& q)
{
    const uint32_t me = s.veh, e = object(f, q.prey); const V3 c = out_there(me, { 0, PZB_AXLE.y, PZB_AXLE.z }); V3 way = unit(flat(front(me))), to; const float mine_ = std::fmax(dot(speed(me), way), 0.f); float v = PZB_FAST + mine_, far_ = PZB_NOBODY;
    if (e && alive(e)) { to = place(e); for (int i = 0; i < 3; i++) { far_ = lim(len(flat(to - c)), 10, PZB_MOST - 40); v = lim(far_ / .6f, 75, PZB_FAST) + mine_; to = place(e) + flat(speed(e)) * (far_ / v); } if (const V3 w = flat(to - c); len(w) > 4) way = unit(w); } else q.prey = 0;
    const V3 across{ way.y, -way.x, 0 }; q.other = 0; q.beside = 0;
    if (e) {      /* two side by side: one saw each */
        uint32_t two_ = 0; float best = 46; each_car([&](uint32_t c2) { if (c2 == e || !enemy(me, c2)) return; const V3 r = flat(place(c2) - place(e)); const float y = std::fabs(dot(r, across)); if (y > 11 && y < best && std::fabs(dot(r, way)) < 30 && std::fabs(place(c2).z - place(e).z) < 10) best = y, two_ = c2; });
        if (two_) { q.other = handle(f, two_); q.beside = dot(flat(place(two_) - place(e)), across); q.others = q.beside > 0; } }
    for (int i = 0; i < 2; i++) {
        PzbSaw& k = q.saw[i]; const float side_ = i ? 1.f : -1.f; k.is = PZB_OUT; k.c = c; k.way = way; k.v = v; k.far_ = k.rem = far_; k.gone = k.u = k.end = k.t = 0; k.wide = lim(.3f * far_, 5, PZB_WIDE); k.room = PZB_WIDE; k.head = std::atan2(way.y, way.x); k.leg = 0; k.age = 0;
        for (float u : { .2f, .5f, .8f }) {      /* how far to the side is there room? */
            const float up_ = std::sin(PZB_PI * u); Ground g; V3 a = c + way * (far_ * u); a.z = (ground(f, V3{ a.x, a.y, c.z + 4 }, 40, g) ? g.z : c.z - 1.2f) + 4; if (pzb_wall(f, a, a + across * (side_ * (k.wide * up_ + 4)))) k.room = std::fmin(k.room, std::fmax((std::fabs(dot(rv(f.local(0) + 0x40u) - a, across)) - 4) / up_, 2.5f)); }
        k.wide = std::fmin(k.wide, k.room); const V3 at = pzb_mount(me, i); Ground g; k.foot = at; k.foot.z = ground(f, at, 14, g) ? std::fmax(g.z, at.z - PZB_SMALL) : at.z - PZB_SMALL; k.vel = way * v; const uint32_t p = pzb_point(s, (uint32_t)i); wv(p, at, 1); k.tone = loop_on(f, me, PZB_DRAG, p, 1.2f, i ? .15f : -.2f);
        pzb_splat(3, at, { 0, 0, 1 }, way * 60, .8f); }
    bang(f, me, PZB_SCREAM, c, 1.2f, .4f); bang(f, me, TOSS, c, .9f, -.4f); rumble(f, me); shake(f, me, .35f); if (on_wheels(me)) speeds(f, me, speed(me) - way * 5, turning(me) + side(me) * .5f);
    tell("the saws of player %u leave: enemy %u, %.0f ft, %.0f and %.0f ft to the sides%s", player(me), e ? player(e) : 99u, far_, q.saw[0].wide, q.saw[1].wide, q.other ? ", one for each of two" : "");
}
void pzb_go_home(PzbSaw& k, float wide) { k.is = PZB_HOME; k.leg = 1; k.c = k.foot; k.gone = k.u = 0; k.far_ = 0; k.wide = wide; k.t = 0; }
/* Its cut in the road: a point every seven feet; it breaks off where the saw leaves the ground. */
void pzb_cuts_road(PzbSaw& k, bool on)
{
    if (!on) { k.road = -1; return; } if (k.road < 0) { int j = 0; for (int i = 1; i < 24; i++) if (!s_pzb_road[i].n || (s_pzb_road[j].n && s_pzb_road[i].age > s_pzb_road[j].age)) j = i; if (!s_pzb_road[0].n) j = 0; k.road = j; s_pzb_road[j] = PzbRoad{}; s_pzb_road[j].seed = k.seed * 31u + (uint32_t)j; }
    PzbRoad& r = s_pzb_road[k.road]; const V3 p = k.foot + V3{ 0, 0, .05f }; r.age = 0; if (r.n < 2 || len(p - r.p[1]) > 7) { for (int i = std::min(r.n, 23); i > 0; i--) r.p[i] = r.p[i - 1]; r.n = std::min(r.n + 1, 24); } r.p[0] = p;
}
/* What it does to him it has met: two glowing cuts in his doors, metal that screams. */
void pzb_strikes(Game& f, Special& s, Pzb& q, int i, int leg, uint32_t v)
{
    PzbSaw& k = q.saw[i]; const uint32_t me = s.veh, bit = 1u << (player(v) & 31u); if (k.had[leg] & bit || !alive(v)) return; k.had[leg] |= bit; const Hull h = hull(v); const V3 x = side(v), y = front(v), z = up(v), mid = out_there(v, h.mid); const bool runs = k.is >= PZB_OUT && k.is <= PZB_HOME; V3 at = k.at, way = unit(k.vel), n = k.axle;
    if (!runs || len(at - mid) > 24) { way = unit(flat(place(v) - place(me))); way = pzb_turned(way, i ? .7f : -.7f) * (leg ? -1.f : 1.f); n = unit(V3{ way.y, -way.x, i ? .6f : -.6f }); at = mid; }      /* here it is somewhere else: the word counts */
    const V3 r = at - mid; const auto in = [&](V3 d) { return V3{ dot(d, x), dot(d, y), dot(d, z) }; }; V3 p = in(r); p = { lim(p.x, -.55f * h.half.x, .55f * h.half.x), lim(p.y, -.6f * h.half.y, .6f * h.half.y), lim(p.z, -.3f * h.half.z, .3f * h.half.z) }; const V3 skin = mid + x * lim(dot(r, x), -h.half.x, h.half.x) + y * lim(dot(r, y), -h.half.y, h.half.y) + z * lim(dot(r, z), -.4f * h.half.z, .7f * h.half.z);
    const bool shield = rf(v + V_SHIELD) > 0; tell("saw %d of player %u, %s, meets player %u%s", i, player(me), leg ? "coming" : "going", player(v), shield ? ": his shield throws it back" : "");
    if (shield) { pzb_hurt(f, me, v, 0, PZB_CUTS[leg], skin); pzb_splat(3, skin, { 0, 0, 1 }, way * -60, 1); bang(f, me, ZAP, skin, 1.2f, .3f); bang(f, me, storm_sound(CLASHES), skin, 1, .8f); if (runs && k.is != PZB_HOME) pzb_go_home(k, std::fmin(6.f, k.room)); return; }
    PzbSlash* o = &s_pzb_slash[0]; for (auto& c : s_pzb_slash) if (!c.v) { o = &c; break; } else if (c.age > o->age) o = &c; *o = { v, p, in(n), in(way), 0, pzb_seed(v) }; pzb_splat(1, skin, { 0, 0, 1 }, way * 95 + speed(v) * .3f, leg ? .9f : 1.15f);
    bang(f, me, storm_sound(CLASHES), skin, leg ? 1.2f : 1.5f, i ? .1f : -.3f); bang(f, me, PZB_SCREAM, skin, 1.2f, leg ? .4f : .9f); noise(f, me, CRUNCH, body(v) + 0x40, true); rumble(f, v); shake(f, v, leg ? .5f : .8f); if (leg == 0) rumble(f, me); near_shake(f, skin, .25f, 60);
    pzb_hurt(f, me, v, 0, PZB_CUTS[leg], skin - way * 4); if (hangs(v)) return; const float w = too_heavy(v) ? .4f : 1.f; const V3 out = flat(way); move(f, v, speed(v) + out * (9 * w) + V3{ 0, 0, 5 * w }, turning(v) + cross(V3{ 0, 0, 1 }, out) * (.35f * w) + V3{ 0, 0, (i ? .55f : -.55f) * w });
}
void pzb_wall_hit(Game& f, Special& s, Pzb& q, int i, V3 at)
{
    PzbSaw& k = q.saw[i]; const V3 back = unit(flat(k.vel)) * -1; pzb_splat(3, at, unit(back + V3{ 0, 0, .6f }), back * 50, 1.1f); bang(f, s.veh, storm_sound(CLASHES), at, 1, .3f); bang(f, s.veh, CLANK, at, .9f, -.3f); tell("saw %d of player %u: a wall, %s", i, player(s.veh), k.is == PZB_HOME ? "on the way home" : "it turns back");
    if (k.is == PZB_HOME) { k.is = PZB_LOST; k.road = -1; pzb_silent(f, s, k, i); return; } const float left = len(flat(place(s.veh) - k.foot)); pzb_go_home(k, std::fmin(.1f * left, 5.f));
}
/* One step of one saw. */
void pzb_runs(Game& f, Special& s, Pzb& q, int i, float h)
{
    PzbSaw& k = q.saw[i]; const uint32_t me = s.veh; if (k.is < PZB_OUT || k.is > PZB_HOME) return; const float side_ = i ? 1.f : -1.f; k.age += h; k.t += h; const uint32_t e = q.prey ? object(f, q.prey) : 0; const bool him = e && alive(e); V3 p; float close = 99;
    if (k.is == PZB_OUT) {
        float rem = k.far_ - k.gone; if (him) { const V3 rel = flat(place(e) + flat(speed(e)) * lim(k.rem / k.v, 0, 2) - k.c); rem = dot(rel, k.way); if (rem > 0) { k.way = pzb_turned(k.way, lim(pzb_to_side(k.way, rel), -PZB_TURN * h, PZB_TURN * h)); rem = dot(rel, k.way); } k.far_ = k.gone + rem; }
        const V3 across{ k.way.y, -k.way.x, 0 }; if (q.other && him) { if (const uint32_t o = object(f, q.other); o && alive(o)) { const float to = dot(flat(place(o) - place(e)), across); q.beside += lim(to - q.beside, -60 * h, 60 * h); } } const float end = q.other && q.others == i ? q.beside : 0;
        k.c = k.c + k.way * (k.v * h); k.gone += k.v * h; k.rem = std::fmax(rem - k.v * h, 0.f); k.u = std::fmax(k.u, k.gone / (k.gone + k.rem + .01f)); if (k.rem <= 0 || k.gone > PZB_MOST) k.u = 1; k.end = end * smooth(k.u); p = k.c + across * (side_ * k.wide * std::sin(PZB_PI * k.u) + k.end);
        if (k.u >= 1) { k.is = PZB_TURNS; k.t = 0; k.x = k.c; const V3 a = k.foot + V3{ 0, 0, 3 }; k.loop = PZB_LOOP; if (pzb_wall(f, a, a + k.way * (PZB_LOOP + 6))) k.loop = lim(dot(rv(f.local(0) + 0x40u) - a, k.way) - 6, 8, PZB_LOOP); } }
    else if (k.is == PZB_TURNS) {      /* through him and round behind him: both swap sides twice and come through him again */
        const float w = std::fmin(k.t / PZB_ROUND, 1.f); if (w >= .5f) k.leg = 1; if (him) { const V3 r = flat(place(e) - k.x); if (const float l = len(r); l < 70 && l > .1f) k.x = k.x + r * (std::fmin(PZB_DRIFT * h, l) / l); }
        const float out = std::fmin(.5f * k.loop * k.wide * PZB_PI / std::fmax(k.gone, 12.f), std::fmin(q.saw[!i].room, 22.f)); const V3 across{ k.way.y, -k.way.x, 0 }; p = k.x + k.way * (k.loop * std::sin(PZB_PI * w)) + across * (k.end - side_ * out * std::sin(2 * PZB_PI * w));
        if (w >= 1) { k.foot.x = p.x; k.foot.y = p.y; const float l = len(flat(pzb_mount(me, !i) - p)); pzb_go_home(k, lim(.25f * l, 2, std::fmin(26.f, q.saw[!i].room))); } }
    else {
        const V3 rel = flat(pzb_mount(me, !i) - k.c); const float l = len(rel); if (l > .5f) k.way = unit(rel); if (k.far_ <= 0) k.far_ = l, k.v = lim(l / .6f, 80, PZB_FAST); const float v = k.v + std::fmax(dot(speed(me), k.way), 0.f); k.c = k.c + k.way * std::fmin(v * h, l); k.gone += v * h; const float left = std::fmax(l - v * h, 0.f); close = left; k.u = std::fmax(k.u, k.gone / (k.gone + left + .01f));
        const V3 across{ k.way.y, -k.way.x, 0 }; p = k.c + across * (side_ * k.wide * std::sin(PZB_PI * k.u));
        if (left < 2.5f) { pzb_silent(f, s, k, i); const V3 at = pzb_mount(me, !i); bang(f, me, CLANK, at, 1.2f, -.4f); bang(f, me, storm_sound(CLASHES), at, .5f, -.2f); pzb_splat(3, at, { 0, 0, 1 }, speed(me), .6f); pzb_cools(s, q, i, 1); rumble(f, me); return; } }
    const V3 was = k.foot; p.z = was.z; const V3 step = flat(p - was); const float l = len(step); if (l > 30) { k.foot = p; return; } const V3 dir = l > .001f ? step * (1 / l) : unit(flat(k.vel));
    if (l > .01f && !(k.is == PZB_HOME && k.gone < 14)) { const V3 o{ 0, 0, 4.4f }; /* the first feet home lead out of what it hit: a wreck stands like a wall */ if (pzb_wall(f, was + o, p + o + dir * 1.3f)) { pzb_wall_hit(f, s, q, i, rv(f.local(0) + 0x40u) - dir * .5f); return; } }
    Ground g; const bool on = ground(f, p, 40, g); if (on && g.z > was.z + 5) { pzb_wall_hit(f, s, q, i, p + V3{ 0, 0, 2 }); return; }
    if (on && !(g.z < was.z - .8f) && !(k.air && g.z < was.z - .05f)) { if (k.air && k.fall > 20) { pzb_splat(3, { p.x, p.y, g.z + 1 }, { 0, 0, 1 }, dir * 60, .7f); bang(f, me, storm_sound(CLASHES), p, .7f, -.1f); } p.z = g.z; k.air = false; k.fall = 0; }
    else { k.air = true; k.fall += 185 * h; p.z = was.z - k.fall * h; if (on && p.z <= g.z) p.z = g.z, k.air = false, k.fall = 0; if (k.fall > 125) { k.is = PZB_LOST; k.road = -1; pzb_silent(f, s, k, i); tell("saw %d of player %u falls", i, player(me)); return; } }
    const float big = lim(k.age / .25f, 0, 1), small_ = k.is == PZB_HOME ? lim(close / 24, 0, 1) : 1; k.r = PZB_SMALL + (PZB_BIG - PZB_SMALL) * std::fmin(smooth(big), small_); if (k.is == PZB_HOME && close < 14) { const float up_ = pzb_mount(me, !i).z - k.r - p.z; p.z += up_ * lim(1 - close / 14, 0, 1); }
    k.foot = p; k.vel = (p - was) * (1 / h); const float head = std::atan2(dir.y, dir.x), turn = std::remainder(head - k.head, 2 * PZB_PI) / h; if (l > .01f) k.head = head; k.lean += (lim(-turn * .16f + (turn > 0 ? -.35f : .35f), -.75f, .75f) - k.lean) * (1 - std::exp(-9 * h));      /* it leans into its bend, and never stands quite upright: seen from behind it is a disc, not a line */
    const V3 right{ dir.y, -dir.x, 0 }, tall = unit(V3{ 0, 0, 1 } * std::cos(k.lean) + right * std::sin(k.lean)); k.axle = unit(right * std::cos(k.lean) - V3{ 0, 0, 1 } * std::sin(k.lean)); k.at = p + tall * (k.r - PZB_SINK * (k.air ? 0.f : 1.f)); k.heat = 1; k.grind += ((k.air || close < 14 ? 0.f : 1.f) - k.grind) * (1 - std::exp(-22 * h));
    for (int j = 0; j < k.marks; j++) k.ago[j] += h; if ((k.next -= h) <= 0 || !k.marks) { k.next = .05f; for (int j = std::min(k.marks, RSX_SAW_WAY - 1); j > 0; j--) k.mark[j] = k.mark[j - 1], k.ago[j] = k.ago[j - 1]; k.marks = std::min(k.marks + 1, RSX_SAW_WAY); } k.mark[0] = p; k.ago[0] = 0; pzb_cuts_road(k, !k.air && close > 14);
    if (!own(me)) return; const float low = p.z, high = p.z + 2 * k.r * std::cos(k.lean); uint32_t met[3]; int n = 0;      /* whom it meets: only his PC says so */
    each_car([&](uint32_t v) { if (n < 3 && enemy(me, v) && !(k.had[k.leg] >> (player(v) & 31u) & 1u) && pzb_meets(v, was, p + dir * (.6f * k.r), 1.2f, low, high - .4f) >= 0) met[n++] = v; });
    const int leg = k.leg; for (int j = 0; j < n; j++) { pzb_strikes(f, s, q, i, leg, met[j]); if (q.waits < 12) q.wait[q.waits++] = { i, leg, player(met[j]) + 1u }; }      /* here at once, for the others in their turn (pzb_tells) */ if (boss_here()) hurt_things(f, me, k.at, 4, T_WIND, PZB_CUTS[k.leg], .6f);
}
/* A word has room for one hit of each saw. Two men close together are met in the same moment: each of them gets a word of his own, said for PZB_SAID seconds, so that no lost packet spares him. */
void pzb_tells(Game& f, Special& s, Pzb& q, float d)
{
    bool any = false; for (int i = 0; i < 2; i++) if ((q.told[i] += d) >= PZB_SAID) for (int j = 0; j < q.waits; j++) if (q.wait[j].saw == i) { const auto w = q.wait[j]; for (int n = j + 1; n < q.waits; n++) q.wait[n - 1] = q.wait[n]; q.waits--; q.word = (q.word & ~(31u << 5 * i | 1u << (10 + i))) | w.who << 5 * i | (uint32_t)w.leg << (10 + i); q.told[i] = 0; any = true; break; }
    if (any) enter(f, s, PZB_CUT, q.word);
}
void pzb_crash(Game& f, Special& s, Pzb& q)      /* the use ends while they are out: they fall over, or snap back when they are near */
{
    for (int i = 0; i < 2; i++) { PzbSaw& k = q.saw[i]; pzb_silent(f, s, k, i); k.road = -1; if (k.is == PZB_HOLDS) k.is = PZB_NONE; if (k.is < PZB_OUT || k.is > PZB_LOST) continue; const bool lives = alive(s.veh); if (k.is != PZB_LOST && (!lives || len(k.at - place(s.veh)) > 40)) { pzb_splat(3, k.at, { 0, 0, 1 }, k.vel * .4f, 1); bang(f, s.veh, storm_sound(CLASHES), k.at, .9f, -.4f); } if (lives) pzb_cools(s, q, i, .8f); else k.is = PZB_NONE; }
}

/* ---- the pizza ---- */
PzbPie* pzb_flying(const Special& s) { for (auto& k : s_pzb_pie) if (k.of == s.veh && (k.is == PZB_GROWS || k.is == PZB_AIR)) return &k; return nullptr; }
void pzb_pie_ends(Game& f, PzbPie& k) { if (k.tone && k.slot >= 0) hush(f, PLACE + 0x40u * (uint32_t)k.slot + 0x20u); k = PzbPie{}; }
PzbPie& pzb_new_pie(Game& f, const Special& s)
{ PzbPie* k = pzb_flying(s); if (!k) { k = &s_pzb_pie[0]; for (auto& c : s_pzb_pie) if (!c.is) { k = &c; break; } else if (c.age > k->age) k = &c; } if (k->is) pzb_pie_ends(f, *k); k->is = PZB_GROWS; k->of = s.veh; k->seed = pzb_seed(s.veh); k->slices = 63; k->slot = (int)slot_of(s); k->pushed = 9; k->r = .6f; k->spin = 9; return *k; }
void pzb_bit(const PzbPie& k, V3 at, V3 x, V3 y, V3 z, unsigned slices, V3 vel, float spin)
{ PzbBit* b = &s_pzb_bit[0]; for (auto& c : s_pzb_bit) if (!c.on) { b = &c; break; } else if (c.age > b->age) b = &c; *b = { true, at, x, y, z, vel, k.r, k.turn, k.baked, lim((float)k.blown / 7, 0, 1), 0, spin, slices, k.seed }; }
float pzb_high(const PzbPie& k, float x, float y)      /* how high the car is there, from the middle of the pizza */
{ constexpr int N = RSX_PIE_GRID; constexpr float M = (N - 1) / 2; const float s = M / (1.25f * k.r), a = lim(x * (k.wide > 0 ? M / k.wide : s) + M, 0, 2 * M - .001f), b = lim(y * s + M, 0, 2 * M - .001f); const int i = (int)a, j = (int)b; const float u = a - (float)i, w = b - (float)j; const float* h = k.high + j * N + i; return (h[0] * (1 - u) + h[1] * u) * (1 - w) + (h[N] * (1 - u) + h[N + 1] * u) * w; }
/* The program's own ray without its filter (0x330338 looks through every car but two): what is hit first; vectors 2 and 3 from and to, r7 the answer (+12 the handle, +20 the place), r8 what may be hit. */
bool pzb_ray(Game& f, V3 a, V3 b, uint32_t v, V3& hit)
{
    const uint32_t p = f.local(0); const V3 d = unit(b - a); for (int i = 0; i < 4; i++) { wv(p, a, 1); wv(p + 16, b, 1); vm_raw_ld16(&f.c->vr[2], p); vm_raw_ld16(&f.c->vr[3], p + 16); if (!f.go(0x641970u, { 0, 0, 0, 0, p + 0x20u, vm_read64(0x330310u) })) return false; hit = rv(p + 0x40u); const uint32_t h = vm_read16(p + 0x32u); if (object(f, h) == v) return true; a = hit + d * .3f; if (dot(b - a, d) < 0) return false; }
    return false;
}
/* Where it sits: the roof of his car, as its hard shape is, looked at from above in 13 x 13 places. That is some milliseconds of rays: it begins when the pizza has a prey, a few rays a picture (PZB_RAYS a second), and is kept for the next pizza. What
 * is not known yet when it lands is taken from his box and comes within the next moments.
 * The rows are 1.5 ft apart, the columns lie over his width (.7 ft for most cars), and a roof ends between two of them: dough that ran straight from one to the other went through its edge, and a strip of bare roof stood out of the pizza on every car. So the edge itself is looked for, too (PZB_SIDES: from
 * every place beside a higher one, two rays), and the lower place is lifted just so far that the dough lies over the edge and falls behind it. */
constexpr int PZB_GRID = RSX_PIE_GRID, PZB_ALL = PZB_GRID * PZB_GRID, PZB_SIDES = 4 * PZB_ALL; constexpr float PZB_HALF = (PZB_GRID - 1) / 2, PZB_RAYS = 420;
struct PzbRoof { uint32_t v, type; V3 half; int next; bool ask; float roof, mid, wide, age, high[PZB_ALL], is[PZB_ALL] /* as the rays have it */; } s_pzb_roof[24]; int s_pzb_rays;      /* next: 0 the roof itself, then 1 + the next place, from PZB_ALL + 1 on: the edges, past PZB_ALL + PZB_SIDES: all is known; rays: what is left of this picture's */
PzbRoof& pzb_roof(Game& f, uint32_t v, int& rays)
{
    const Hull h = hull(v); PzbRoof* r = nullptr; for (auto& c : s_pzb_roof) if (c.v == v && c.type == rd(v + V_TYPE) && len(c.half - h.half) < .01f) { r = &c; break; }
    const float wide = std::fmin(h.half.x + std::fabs(h.mid.x) + 1.2f, 1.25f * PZB_ON_HIM); const auto place_ = [](int n) { return ((float)n / PZB_HALF - 1) * 1.25f * PZB_ON_HIM; }; const auto beside = [&](int n) { return ((float)n / PZB_HALF - 1) * wide; };
    if (!r) { r = &s_pzb_roof[0]; for (auto& c : s_pzb_roof) if (!c.v || c.v == v) { r = &c; break; } else if (c.age > r->age) r = &c; *r = PzbRoof{}; r->v = v; r->type = rd(v + V_TYPE); r->half = h.half; r->ask = !copter(v); r->roof = h.mid.z + h.half.z; r->mid = h.mid.y; r->wide = wide; }
    r->age = 0; if (r->next > PZB_ALL + PZB_SIDES) return *r; const V3 x = side(v), y = front(v), z = up(v), o = place(v);
    const auto over = [&](float a, float b, float& to) { rays--; const V3 q = o + x * a + y * b; V3 at; if (!pzb_ray(f, q + z * 9, q - z * 4, v, at)) return false; to = dot(at - o, z); return true; };
    if (!r->next) {
        if (r->ask && rays <= 0) return *r; float best = -99; if (r->ask) for (float b : { h.mid.y - .3f * h.half.y, h.mid.y - .1f * h.half.y, h.mid.y + .12f * h.half.y }) { float t; if (over(0, b, t) && t > best + .15f) best = t, r->mid = b; } if (best > -99) r->roof = best; else r->ask = false;
        for (int n = 0; n < PZB_ALL; n++) r->high[n] = std::fabs(beside(n % PZB_GRID)) < .8f * h.half.x && std::fabs(r->mid + place_(n / PZB_GRID) - h.mid.y) < .8f * h.half.y ? 0.f : -6.f; r->next = r->ask ? 1 : PZB_ALL + PZB_SIDES + 1; if (!r->ask) return *r; }
    for (; r->next <= PZB_ALL; r->next++) { const int n = r->next - 1; const float a = beside(n % PZB_GRID), b = r->mid + place_(n / PZB_GRID); float t; if (std::fabs(a - h.mid.x) >= h.half.x + .6f || std::fabs(b - h.mid.y) >= h.half.y + .6f) { r->is[n] = r->high[n] = -6; continue; } if (rays <= 0) return *r; r->is[n] = r->high[n] = over(a, b, t) ? lim(t - r->roof, -6, 1.5f) : -6.f; }
    constexpr int GO[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }; constexpr float DROPS = 1.1f;
    for (; r->next <= PZB_ALL + PZB_SIDES; r->next++) {
        const int e = r->next - PZB_ALL - 1, n = e / 4, i = n % PZB_GRID, j = n / PZB_GRID, i2 = i + GO[e % 4][0], j2 = j + GO[e % 4][1]; if (i2 < 0 || j2 < 0 || i2 >= PZB_GRID || j2 >= PZB_GRID) continue; const float top = r->is[j2 * PZB_GRID + i2]; if (top - r->is[n] < DROPS) continue; if (rays <= 0) return *r;
        float in = 0, out = 1; for (int q = 0; q < 2; q++) { const float m = .5f * (in + out); float t; if (over(beside(i2) + (beside(i) - beside(i2)) * m, r->mid + place_(j2) + (place_(j) - place_(j2)) * m, t) && t - r->roof > top - DROPS) in = m; else out = m; }      /* the edge lies between in and out, shares of the way from the high place to the low one */
        r->high[n] = std::fmax(r->high[n], top - .22f / std::fmax(out, .05f)); }
    for (int n = 0; n < PZB_ALL; n++) { const int i = n % PZB_GRID, j = n / PZB_GRID; for (int c = 0; c < 4; c++) { const int i2 = i + (c & 1 ? 1 : -1), j2 = j + (c & 2 ? 1 : -1); if (i2 < 0 || j2 < 0 || i2 >= PZB_GRID || j2 >= PZB_GRID) continue; const float top = r->is[j2 * PZB_GRID + i2]; const int a = j * PZB_GRID + i2, b = j2 * PZB_GRID + i;      /* a corner of the roof: as its two sides fall */
        if (top - r->is[n] >= DROPS && top - r->is[a] >= DROPS && top - r->is[b] >= DROPS) r->high[n] = std::fmax(r->high[n], r->high[a] + r->high[b] - top); } }
    return *r;
}
void pzb_drapes(Game& f, PzbPie& k, uint32_t v, int& rays) { const PzbRoof& r = pzb_roof(f, v, rays); k.roof = r.roof; k.mid = r.mid; k.wide = r.wide; memcpy(k.high, r.high, sizeof k.high); k.whole = r.next > PZB_ALL + PZB_SIDES; }
void pzb_sits(PzbPie& k, uint32_t v)      /* its place on him, now */
{
    float on = 0; for (const auto& c : s_pzb_pie) if (&c != &k && c.is == PZB_ON && c.v == k.v && c.t > k.t) on += .35f;      /* a second one lies on the first */
    k.x = side(v); k.y = front(v); k.z = up(v); const V3 to = place(v) + k.y * k.mid + k.z * (k.roof + .06f + on); k.at = k.t < .07f ? k.from + (to - k.from) * smooth(k.t / .07f) : to; k.vel = speed(v);
}
V3 pzb_meat(const PzbPie& k, int i) { const float a = k.turn + ((float)i + .5f) * PZB_PI / 3, x = std::cos(a) * .56f * k.r, y = std::sin(a) * .56f * k.r; return k.at + k.x * x + k.y * y + k.z * (pzb_high(k, x, y) + .5f); }
/* Where its edge hangs, in the direction a: along the dough outwards and down over his windows, as the shader lays it (dough_at). */
V3 pzb_edge(const PzbPie& k, float a)
{
    const float c = std::cos(a), s = std::sin(a), step_ = .95f * k.r / 12; float x = 0, y = 0, z = pzb_high(k, 0, 0); for (int i = 0; i < 12; i++) { const float to = std::fmin(pzb_high(k, x + c * step_, y + s * step_) + .02f, z + .3f * step_), fall = lim((to - z) / step_, -7, .35f), l = step_ / std::sqrt(1 + fall * fall); x += c * l; y += s * l; z += fall * l; } return k.at + k.x * x + k.y * y + k.z * z;
}
void pzb_throws(Game& f, PzbPie& k, uint32_t v)      /* the slice that would blow last comes off */
{
    for (int i = 5; i >= 0; i--) if (k.slices >> i & 1u) { k.slices &= ~(1u << i); k.thrown++; const float a = k.turn + ((float)i + .5f) * PZB_PI / 3; const V3 out = k.x * std::cos(a) + k.y * std::sin(a); pzb_bit(k, k.at + k.z * .4f, k.x, k.y, k.z, 1u << i, speed(v) * .45f + out * 20 + V3{ 0, 0, 20 }, i & 1 ? 7.f : -6.f); bang(f, k.of, TOSS, k.at, .8f, .3f); tell("player %u throws a slice off, %d left", player(v), [&] { int n = 0; for (int j = 0; j < 6; j++) n += k.slices >> j & 1; return n; }()); return; }
}
void pzb_slides(Game& f, PzbPie& k, V3 vel)      /* it comes off in pieces */
{ int n = 0; for (int i = 0; i < 6; i += 2) if (const unsigned two_ = k.slices & (3u << i)) { const float a = k.turn + ((float)i + 1) * PZB_PI / 3; const V3 out = k.x * std::cos(a) + k.y * std::sin(a); pzb_bit(k, k.at + k.z * .4f, k.x, k.y, k.z, two_, vel * .5f + out * 17 + V3{ 0, 0, 15 }, n++ & 1 ? 5.f : -5.f); } pzb_pie_ends(f, k); }
void pzb_lands(Game& f, Special& s, uint32_t v)      /* on his roof: the first points */
{
    PzbPie* o = pzb_flying(s); PzbPie& k = o ? *o : pzb_new_pie(f, s); const uint32_t me = s.veh; if (!v || !alive(v)) { pzb_pie_ends(f, k); return; } if (!o) k.at = place(v) + V3{ 0, 0, 9 }, k.x = side(v), k.y = front(v), k.z = up(v); if (k.tone) hush(f, pzb_point(s, 2)); k.tone = 0; k.baked = k.fire = 1; k.v = s.target; k.car = v; const V3 at = place(v) + up(v) * 2.5f, way = flat(k.vel);
    pzb_hurt(f, me, v, 1, PZB_SLAP, at - unit(way) * 5); if (rf(v + V_SHIELD) > 0) { bang(f, me, ZAP, at, 1, .1f); k.at = at + V3{ 0, 0, 2 }; pzb_slides(f, k, way * -.4f + V3{ 0, 0, 20 }); return; }
    k.is = PZB_ON; k.r = PZB_ON_HIM; k.t = k.left = 0; k.from = k.at; k.spin = 0; k.blown = k.pings = k.thrown = 0; k.turbo = k.up_ = 0; int least = 3; pzb_drapes(f, k, v, s_pzb_rays > 3 ? s_pzb_rays : least); k.turn = 0; for (int i = 0; i < 6; i++) k.string[i].a = .35f + PZB_PI / 3 * (float)i, k.string[i].on = false; pzb_sits(k, v); pzb_splat(2, at, up(v), speed(v), 1.5f);
    bang(f, me, storm_sound(LANDS), at, 1.6f, -1); bang(f, me, storm_sound(BLOW), at, .5f, .3f); bang(f, me, IGNITE, at, .6f, -.3f); shake(f, v, .6f); rumble(f, v); rumble(f, me); if (!hangs(v)) move(f, v, speed(v) * .9f - V3{ 0, 0, 6 }, turning(v) * .7f);      /* its weight comes down on his springs */
    tell("the pizza of player %u lands on player %u: roof %.2f ft over his middle, %.1f ft ahead%s", player(me), player(v), k.roof, k.mid, k.whole ? "" : ", not all of it known yet");
}
void pzb_blows(Game& f, PzbPie& k, uint32_t v, int i)      /* a pepperoni blows up with its slice */
{
    const V3 at = pzb_meat(k, i), in = at - place(v); k.slices &= ~(1u << i); k.blown++; const bool last = i == 5, end_ = !k.slices; pzb_splat(0, at, k.z, speed(v), end_ ? 2.6f : 1.25f + .1f * (float)i);      /* each larger than the one before, the last by far */ if (alive(k.of)) { rumble(f, k.of); if (end_) shake(f, k.of, .35f); } bang(f, k.of, BANG, at, end_ ? 1.5f : .9f + .06f * (float)i, end_ ? -.5f : .5f - .12f * (float)i); if (end_) { bang(f, k.of, storm_sound(BLOW), at, 1.3f, -.3f); near_shake(f, at, .5f, 90); }
    pzb_hurt(f, k.of, v, 1, PZB_BLOW, at); if (rf(v + V_SHIELD) > 0) return; shake(f, v, last ? 1.f : .4f); rumble(f, v); k.pushed = 0; if (hangs(v)) return; const float w = too_heavy(v) ? .4f : 1.f; const V3 lever = unit(flat(in)), spin = cross(lever, V3{ 0, 0, 1 }) * -1;
    if (last) move(f, v, speed(v) + V3{ 0, 0, PZB_LAST_UP * w * (rd(v + V_TYPE) == 909 ? .3f : 1.f) }, turning(v) + spin * (1.1f * w) + V3{ 0, 0, .6f * w }); else move(f, v, speed(v) + V3{ 0, 0, 5 * w }, turning(v) + spin * (.55f * w));      /* pressed down where it blew */
}
void pzb_pie_flops(Game& f, PzbPie& k, V3 at, V3 up_)
{ k.is = PZB_FLOPS; k.t = 0; k.at = at; k.z = up_; k.x = unit(cross(k.way, up_)); k.y = cross(up_, k.x); k.vel = {}; k.wide = 0; for (float& h : k.high) h = 0; pzb_splat(2, at, up_, k.way * 20, .9f); bang(f, k.of, storm_sound(LANDS), at, 1.1f, -.8f); if (k.tone && k.slot >= 0) hush(f, PLACE + 0x40u * (uint32_t)k.slot + 0x20u); k.tone = 0; }
void pzb_flight(Game& f, Special& s, PzbPie& k, float h)      /* one step of the disc. His PC says whom it meets */
{
    const uint32_t me = s.veh, e = k.v ? object(f, k.v) : 0; const bool him = e && alive(e); k.t += h; const V3 was = k.at; float zt = k.z0;
    if (k.u < 1) {
        float rem = k.far_ - k.gone; if (him) { const Hull b = hull(e); const V3 rel = flat(place(e) + flat(speed(e)) * lim(k.rem / k.v_, 0, 2) - k.c); rem = dot(rel, k.way); if (rem > 0) { k.way = pzb_turned(k.way, lim(pzb_to_side(k.way, rel), -PZB_HOMES * h, PZB_HOMES * h)); rem = dot(rel, k.way); } zt = place(e).z + b.mid.z + b.half.z + .4f; k.far_ = k.gone + rem; } else { Ground g; if (ground(f, k.c + k.way * std::fmax(rem, 0.f), 120, g)) zt = g.z + .5f; }
        k.c = k.c + k.way * (k.v_ * h); k.gone += k.v_ * h; k.rem = std::fmax(rem - k.v_ * h, 0.f); k.u = std::fmax(k.u, k.gone / (k.gone + k.rem + .01f)); if (k.rem <= 0 || k.gone > PZB_FLIES + 60 + .6f * (k.v_ - PZB_THROW)) k.u = 1, k.fall = 20;
        k.at = k.c; k.at.z = k.z0 + (zt - k.z0) * k.u + std::fmin(1.5f + .045f * k.far_, 9.f) * std::sin(PZB_PI * k.u); Ground g; if (k.u < .85f && ground(f, V3{ k.at.x, k.at.y, k.at.z - 4 }, 8, g)) k.at.z = std::fmax(k.at.z, g.z + 3);
        const V3 low{ k.at.x, k.at.y, std::fmin(was.z, k.at.z) }; k.at.z = low.z + pzb_ceiling(f, low, k.at.z - low.z); }      /* under a bridge it flies flat */
    else if (!own(me) && him && k.still < .35f && len(flat(place(e) - k.at)) < 12) { k.still += h; const Hull b = hull(e); k.at = place(e) + V3{ 0, 0, b.mid.z + b.half.z + .8f }; k.c = k.at; }      /* here it is over him: a moment, until the word comes */
    else { k.fall += 60 * h; k.c = k.c + k.way * (k.v_ * h); k.at = { k.c.x, k.c.y, k.at.z - k.fall * h }; Ground g; if (ground(f, k.at, 14, g) && k.at.z <= g.z + .4f) { pzb_pie_flops(f, k, { k.at.x, k.at.y, g.z + .15f }, { 0, 0, 1 }); tell("the pizza of player %u meets nobody", player(me)); return; } if (k.t > 3.5f) { pzb_pie_ends(f, k); return; } }
    k.turn += k.spin * h; k.spin = 15; k.vel = (k.at - was) * (1 / h); const float tilt = .50f * (1 - k.u * k.u * k.u); k.z = unit(V3{ 0, 0, 1 } * std::cos(tilt) - k.way * std::sin(tilt)); k.x = { k.way.y, -k.way.x, 0 }; k.y = cross(k.z, k.x);      /* it leans back: he who threw it sees its top */
    if (pzb_wall(f, was, k.at + k.way * 2)) { const V3 at = rv(f.local(0) + 0x40u); if (std::fabs(at.z - k.at.z) < 6) { pzb_splat(2, at - k.way * .4f, unit(k.way * -1 + V3{ 0, 0, .3f }), k.way * -20, 1); bang(f, me, storm_sound(LANDS), at, 1.2f, -.8f); tell("the pizza of player %u: a wall", player(me)); k.at = at - k.way * 2; pzb_slides(f, k, k.way * -30); return; } }
    if (!own(me)) return; uint32_t hit = 0; float first_ = 2; each_car([&](uint32_t v) { if (!enemy(me, v)) return; if (const float t = pzb_meets(v, was, k.at, .55f * PZB_WIDE_PIE, k.at.z - 2, k.at.z + 1); t >= 0 && t < first_) first_ = t, hit = v; }); if (hit) { enter(f, s, PZB_STUCK, handle(f, hit)); return; }
    if (boss_here() && hurt_things(f, me, k.at, 6, T_WIND, PZB_SLAP + 6 * PZB_BLOW, 1) > 0) { pzb_splat(0, k.at, { 0, 0, 1 }, {}, 1.6f); bang(f, me, BANG, k.at, 1.2f, -.3f); pzb_pie_ends(f, k); }
}
void pzb_pie_on(Game& f, PzbPie& k, float d)      /* what does not belong to him any more: once a frame, on every PC */
{
    k.age += d; if (k.is == PZB_FLOPS) { k.t += d; k.fire = 1 - lim((k.t - .5f) / .8f, 0, 1); if (k.t > 1.3f) k.r -= 9 * d; if (k.r < .6f) pzb_pie_ends(f, k); return; }
    if (k.is != PZB_ON) return; const uint32_t v = object(f, k.v); if (!v || !alive(v) || rf(v + V_SHIELD) > 0) { tell("the pizza slides off%s", v ? alive(v) ? ": his shield" : ": he is a wreck" : ""); pzb_slides(f, k, k.vel); return; }
    k.t += d; k.pushed += d; if (!k.whole && s_pzb_rays > 0) pzb_drapes(f, k, v, s_pzb_rays); pzb_sits(k, v); k.fire = .8f - .35f * lim(k.t / 3.4f, 0, 1); const bool drives = own(v) && on_wheels(v) && !hangs(v), road = on_road(f, v);
    if (pzb_turbo(v)) { k.turbo += d; while (k.turbo >= PZB_SHAKES && k.slices) k.turbo -= PZB_SHAKES, pzb_throws(f, k, v), pzb_throws(f, k, v); }      /* his turbo runs */
    if (road) k.up_ = 0; else { const float was = k.up_; k.up_ += d; if (was < .1f && k.up_ >= .1f && k.pushed > .45f && speed(v).z > 9 && k.t > .3f) pzb_throws(f, k, v); }      /* a jump, not one of its own blasts */
    if (drives && road) { const V3 go = speed(v); const float is = len(flat(go)), most = PZB_SLOW + PZB_LIGHTER * (float)k.thrown; if (is > most) { const float to = std::fmax(most, is - PZB_BRAKE * d) / is; speeds(f, v, { go.x * to, go.y * to, go.z }, turning(v)); } }
    while (k.pings < 8 && k.t >= PZB_PINGS[k.pings]) { const int i = k.pings++; if (k.slices >> (i < 3 ? 0 : i - 2) & 1u) bang(f, k.of, CLANK, k.at, .8f, i < 3 ? .4f + .3f * (float)i : 1); }
    for (int i = 0; i < 6; i++) { const float at = PZB_BLOWS[i]; if (!(k.slices >> i & 1u)) { k.swell[i] = 0; continue; } if (k.t >= at) { pzb_blows(f, k, v, i); if (!alive(v)) break; continue; } k.swell[i] = lim((k.t - at + .95f) / .95f, 0, 1); k.swell[i] *= k.swell[i]; }
    for (auto& c : k.string) {      /* the cheese down to the road: it stretches and tears, and the next one sticks */
        if (!(k.slices >> ((int)((c.a - k.turn) / (PZB_PI / 3) + 6) % 6) & 1u)) { c.on = false; continue; } const V3 a = pzb_edge(k, c.a); if (!c.on) { Ground g; if (road && (k.t > .12f) && ground(f, a, 9, g)) c.on = true, c.b = { a.x, a.y, g.z + .05f }, c.torn = c.age = 0; continue; }
        c.age += d; if (len(a - c.b) > 19 || c.torn > 0) c.torn += d * 2.6f; if (c.torn >= 1) c.on = false; }
    if (!k.slices) pzb_pie_ends(f, k);
}

/* ---- the states ---- */
void pzb_enter(Game& f, Special& s, int was)
{
    if (s.st < LINK_A) return; five_words(PIZZA, PZB_MAIN, PZB_ALT); Pzb& q = pzb_of(s); q.said = s.st >= PZB_DOUGH; const uint32_t me = s.veh;
    if (s.st == PZB_SAWS) { pzb_wakes(f, s, q); return; }
    if (s.st == PZB_CUT) {
        if (!q.saws || (was != PZB_SAWS && was != PZB_CUT)) { const uint32_t w = s.target; s.target = 0; pzb_wakes(f, s, q); s.target = w; q.t = PZB_WAKES; pzb_leaves(f, s, q); }      /* the word before this one was lost */
        q.word = s.target; for (int i = 0; i < 2; i++) if (const uint32_t p = q.word >> 5 * i & 31u; p && p <= TM_DRIVERS) if (const uint32_t v = car_of(p - 1); v && v != me && body(v)) pzb_strikes(f, s, q, i, (int)(q.word >> (10 + i) & 1u), v); return; }
    if (s.st == PZB_DOUGH) { PzbPie& k = pzb_new_pie(f, s); k.v = s.target; const V3 at = out_there(me, PZB_SIGN); k.at = at; wv(pzb_point(s, 2), at, 1); bang(f, me, TOSS, at, 1, -.5f); bang(f, me, storm_sound(DIES), at, .5f, .8f); return; }
    PzbPie* k = pzb_flying(s);
    if (s.st == PZB_DISC) {
        if (!k) { k = &pzb_new_pie(f, s); k->at = out_there(me, PZB_SIGN + V3{ 0, 0, 3 }); } k->is = PZB_AIR; k->t = k->left = 0; k->v = s.target; k->r = PZB_WIDE_PIE; k->baked = k->fire = 1; k->c = k->at; k->z0 = k->at.z; k->gone = k->u = k->fall = k->still = 0; const uint32_t e = object(f, s.target);
        V3 way = unit(flat(front(me))); const float mine_ = std::fmax(dot(speed(me), way), 0.f); k->v_ = PZB_THROW + mine_; k->far_ = k->rem = PZB_FLIES; if (e && alive(e)) { V3 to = place(e); for (int i = 0; i < 3; i++) to = place(e) + flat(speed(e)) * (len(flat(to - k->c)) / k->v_); if (const V3 w = flat(to - k->c); len(w) > 3) way = unit(w), k->far_ = k->rem = len(w); } k->way = way; k->vel = way * k->v_;
        const uint32_t p = pzb_point(s, 2); wv(p, k->at, 1); k->tone = loop_on(f, me, A_FIRE, p, 1.2f, .2f); bang(f, me, TOSS, k->at, 1.3f, 0); bang(f, me, A_LIT, k->at, .8f, .1f); rumble(f, me); shake(f, me, .25f); if (on_wheels(me)) speeds(f, me, speed(me) - way * 4, turning(me) - side(me) * .5f); tell("the pizza of player %u flies: enemy %u, %.0f ft", player(me), e ? player(e) : 99u, k->far_); return; }
    pzb_lands(f, s, object(f, s.target));
}
bool pzb_runs_on(int was, int st) { return pzb_has(was) && pzb_has(st) && (was <= PZB_CUT) == (st <= PZB_CUT); }
void pzb_off(Game& f, Special& s)      /* the use is over */
{
    Pzb& q = pzb_of(s); if (q.saws) pzb_crash(f, s, q);
    if (PzbPie* k = pzb_flying(s)) { if (k->is == PZB_GROWS) pzb_pie_ends(f, *k); else pzb_slides(f, *k, k->vel * .4f); }
}
void pzb_tick(Game& f, Special& s, float d)
{
    if (s.st < LINK_A || s.over) return; Took took; Pzb& q = pzb_of(s); const uint32_t me = s.veh; const bool mine_ = own(me); if (mine_ && s.t < .35f) s.again = std::fmin(s.again, .07f);
    if (s.st <= PZB_CUT) {
        if (!q.saws) { done(f, s); return; } if (mine_ && shocked(me) && q.t < PZB_WAKES) { done(f, s); return; }
        for (q.left += std::fmin(d, .1f); q.left >= PZB_STEP; q.left -= PZB_STEP) {
            const bool held_ = q.t < PZB_WAKES; q.t += PZB_STEP; if (held_) { for (int i = 0; i < 2; i++) q.saw[i].heat = smooth(q.t / PZB_WAKES), q.saw[i].age += PZB_STEP; if (q.t >= PZB_WAKES) pzb_leaves(f, s, q); continue; }
            for (int i = 0; i < 2; i++) pzb_runs(f, s, q, i, PZB_STEP); if (s.st < PZB_SAWS || s.st > PZB_CUT) return; }
        bool out = q.t < PZB_WAKES; for (int i = 0; i < 2; i++) { PzbSaw& k = q.saw[i]; if (k.is < PZB_OUT || k.is > PZB_HOME) continue; out = true; wv(pzb_point(s, (uint32_t)i), k.at, 1); loop_set(f, k.tone, PZB_DRAG, 1.1f + .4f * k.grind, (i ? .15f : -.2f) + .5f * k.grind - .3f); }
        if (mine_) { pzb_tells(f, s, q, d); if (s.st != PZB_SAWS && s.st != PZB_CUT) return; out |= q.waits > 0 || std::fmin(q.told[0], q.told[1]) < PZB_SAID; } if (!out || q.t > 7) { for (int i = 0; i < 2; i++) if (q.saw[i].is == PZB_LOST) { const V3 at = pzb_mount(me, i); puff(f, 0x12, at, .6f); bang(f, me, CLANK, at, .8f, -.2f); pzb_cools(s, q, i, .6f); } done(f, s); }
        return; }
    PzbPie* k = pzb_flying(s);
    if (s.st == PZB_DOUGH) {      /* it spins over the sign and grows: dough, sauce, cheese, fire */
        if (mine_ && shocked(me)) { done(f, s); return; } const float u = lim(s.t / PZB_BAKES, 0, 1); if (k && k->is == PZB_GROWS) { k->t = s.t; k->r = .6f + (PZB_WIDE_PIE - .6f) * smooth(u); k->baked = .36f + .64f * lim(u / .72f, 0, 1); k->fire = lim((u - .25f) / .35f, 0, 1);      /* from the first picture on a small pizza with its sauce, no white lump */ k->turn += (9 + 6 * u) * d; k->up_ = pzb_ceiling(f, out_there(me, PZB_SIGN + V3{ 0, 0, .6f }), 1.8f + 3.6f * smooth(u)); if (k->fire > 0 && !k->said_) k->said_ = true, bang(f, me, IGNITE, k->at, .9f, .3f); }
        if (mine_ && s.t >= PZB_BAKES) { uint32_t e = object(f, s.target); if (!e || !enemy(me, e) || !sees(f, me, e)) e = nearest(f, me, PZB_FLIES, PZB_CONE); enter(f, s, PZB_DISC, handle(f, e)); } else if (!mine_ && s.t > 2) done(f, s); return; }
    if (s.st == PZB_DISC) {
        if (!k) { if (mine_ || s.t > 2.5f) done(f, s); return; } for (k->left += std::fmin(d, .1f); k->left >= PZB_STEP; k->left -= PZB_STEP) { pzb_flight(f, s, *k, PZB_STEP); if (s.st != PZB_DISC || k->is != PZB_AIR) break; }
        if (k->is == PZB_AIR) { wv(pzb_point(s, 2), k->at, 1); loop_set(f, k->tone, A_FIRE, 1.3f, .1f + .3f * std::sin(k->turn)); } return; }
    if (s.t > (mine_ ? .6f : 1.5f)) done(f, s);
}
void pzb_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return;
    const uint32_t e = aim(f, s, alt, rear); take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? PZB_DOUGH : PZB_SAWS, handle(f, e));      /* with nobody there they cross 140 ft ahead, and the pizza lands on the road */
}
bool pzb_saws_out(const Special& s) { for (const auto& q : s_pzb) if (q.v == s.veh && q.saws) for (const auto& k : q.saw) if (k.is >= PZB_HOLDS && k.is <= PZB_LOST) return true; return false; }
void pzb_look(Special& s, float d) { const bool saws = s.st == PZB_SAWS || s.st == PZB_CUT, pie = s.st == PZB_DOUGH || s.st == PZB_DISC; look_so(s, d, !s.over && (saws || pie), saws ? View{ 9, 5, 2, 14 } : View{ 9, 4, 4, 10 }, .35f); }
/* Once a frame, whatever state he is in: cuts that cool, what bursts, the pizza on a roof. */
void pzb_on(Game& f, float d)
{
    Took took; int n = 0; for (int i = 0; i < s_pzb_splats; i++) if ((s_pzb_splat[i].age += d) < 1.7f) { if (n != i) s_pzb_splat[n] = s_pzb_splat[i]; n++; } s_pzb_splats = n; for (auto& r : s_pzb_road) if (r.n && (r.age += d) > 3.2f) r = PzbRoad{};
    for (auto& c : s_pzb_slash) if (c.v && ((c.age += d) > 4 || !alive(c.v))) c = PzbSlash{}; { static float left; left = std::fmin(left + PZB_RAYS * d, 12.f); s_pzb_rays = (int)left; left -= (float)s_pzb_rays; for (auto& c : s_pzb_roof) c.age += d; for (const auto& k : s_pzb_pie) if ((k.is == PZB_GROWS || k.is == PZB_AIR) && k.v && s_pzb_rays > 0) if (const uint32_t v = object(f, k.v); v && alive(v) && body(v)) pzb_roof(f, v, s_pzb_rays); }
    for (auto& k : s_pzb_pie) if (k.is >= PZB_ON) pzb_pie_on(f, k, d);
    for (auto& b : s_pzb_bit) if (b.on) { b.age += d; b.vel.z -= 90 * d; b.at = b.at + b.vel * d; const float c = std::cos(b.spin * d), s = std::sin(b.spin * d); const V3 y = b.y * c + b.z * s; b.z = b.z * c - b.y * s; b.y = y; Ground g; if (b.age > .15f && b.vel.z < 0 && ground(f, b.at, 9, g) && b.at.z < g.z + .3f) b.on = false; if (b.age > 2) b.on = false; }
    for (auto& s : s_all) if (s.veh && s.car == PIZZA) { Pzb& q = pzb_of(s); if (!q.saws) continue; bool any = false; const bool on = find(s.veh) && alive(s.veh);
        for (int i = 0; i < 2; i++) { PzbSaw& k = q.saw[i]; if (k.is == PZB_COOLS) { k.age += d; k.heat -= d / 1.1f; if (k.heat < .05f || !on) k.is = PZB_NONE; } any |= k.is != PZB_NONE; } if (!any) { q.saws = false; continue; }
        if (on && (q.smoke -= d) <= 0) { q.smoke = .07f; for (int i = 0; i < 2; i++) if (q.saw[i].is == PZB_COOLS) puff(f, 0x12, pzb_mount(s.veh, i) + V3{ 0, 0, .6f }, .30f * q.saw[i].heat + .1f); else if (q.saw[i].is == PZB_HOLDS) puff(f, SPARKS, pzb_mount(s.veh, i) + V3{ 0, 0, .8f }, .7f); } }
    if (s_pzb_seen) return; static float next; if ((next -= d) > 0) return; next = .035f;      /* the renderer cannot: the program's own particles */
    for (const auto& q : s_pzb) if (q.v && q.saws) for (const auto& k : q.saw) if (k.is >= PZB_OUT && k.is <= PZB_HOME) { puff(f, SPARKS, k.foot + V3{ 0, 0, .5f }, 1.3f); puff(f, 0x0D, k.at, 1.6f); }
    for (const auto& k : s_pzb_pie) if (k.is) { if (k.is == PZB_ON) puff(f, 0x2C, about(k.at, 2.5f), .7f); else { puff(f, 0x2C, k.at, 1.1f * lim(k.r / 4, .2f, 1)); puff(f, 0x14, k.at, .9f * lim(k.r / 4, .2f, 1)); } }
}
void pzb_draw(rsx_five& o)      /* several times in a frame: once more behind the physics, so that all of it sits on the cars */
{
    static rsx_pizza a; a.saws = a.slashes = a.pies = a.splats = 0;
    for (const auto& r : s_pzb_road) if (r.n > 1) if (rsx_cut* c = more(o.cut, o.cuts)) { c->n = r.n; for (int i = 0; i < r.n; i++) a3(c->path[i], r.p[i]); c->width = .45f; c->age = r.age; c->kind = 0; c->seed = r.seed; }
    for (const auto& s : s_all) if (s.veh && s.car == PIZZA && find(s.veh) && body(s.veh)) { const Pzb& q = s_pzb[slot_of(s)]; if (q.v != s.veh || !q.saws) continue;
        for (int i = 0; i < 2; i++) { const PzbSaw& k = q.saw[i]; if (k.is == PZB_NONE || k.is == PZB_LOST) continue; rsx_saw* w = more(a.saw, a.saws); if (!w) break; const bool on = k.is == PZB_HOLDS || k.is == PZB_COOLS; const float big = on ? 1.f : 1 + (PZB_SEEN / PZB_BIG - 1) * lim((k.r - PZB_SMALL) / (PZB_BIG - PZB_SMALL), 0, 1); a3(w->at, on ? pzb_mount(s.veh, i) : k.at + unit(k.at - k.foot) * (k.r * (big - 1))); a3(w->axle, on ? side(s.veh) : k.axle); a3(w->vel, on ? speed(s.veh) + front(s.veh) * 2 : k.vel); w->r = k.r * big; w->heat = k.heat; w->age = k.age; w->grind = k.grind; w->ways = on ? 0 : k.marks; for (int j = 0; j < w->ways; j++) { a3(*(float(*)[3])w->way[j], k.mark[j]); w->way[j][3] = k.ago[j]; } w->seed = k.seed; } }
    for (const auto& c : s_pzb_slash) if (c.v && body(c.v)) if (rsx_slash* w = more(a.slash, a.slashes)) { const Hull h = hull(c.v); a3(w->at, out_there(c.v, h.mid)); a3(w->x, side(c.v)); a3(w->y, front(c.v)); a3(w->z, up(c.v)); a3(w->half, h.half + V3{ .9f, .9f, .9f }); a3(w->p, c.p); a3(w->n, c.n); a3(w->way, c.way); w->age = c.age; w->seed = c.seed; }
    for (auto& k : s_pzb_pie) if (k.is) {
        if (k.is == PZB_GROWS) { if (!body(k.of)) continue; const uint32_t v = k.of; const float u = lim(k.t / PZB_BAKES, 0, 1), up_ = std::fmin(1.2f + 3.6f * smooth(u), k.up_); k.at = out_there(v, PZB_SIGN + V3{ 0, 0, up_ }); const float lean = .42f + .12f * std::sin(14 * k.t); k.z = unit(up(v) * std::cos(lean) - front(v) * std::sin(lean)); k.x = side(v); k.y = cross(k.z, k.x); k.vel = speed(v); }
        if (k.is == PZB_ON) { bool here = false; each_car([&](uint32_t v) { here |= v == k.car; }); if (here && body(k.car)) pzb_sits(k, k.car); }
        if (rsx_pie* w = more(a.pie, a.pies)) { a3(w->at, k.at); a3(w->x, k.x); a3(w->y, k.y); a3(w->z, k.z); const bool on = k.is == PZB_ON; w->r = on ? PZB_WIDE_PIE + (k.r - PZB_WIDE_PIE) * smooth(k.t / .22f) : k.r; w->turn = k.turn; w->baked = k.baked; w->fire = k.fire; w->age = (on ? k.t : k.age) + .01f; a3(w->vel, k.vel); w->drape = k.is == PZB_ON ? smooth(k.t / .16f) : k.is == PZB_FLOPS ? smooth(k.t / .1f) : 0; if (on && w->r < k.r) { constexpr int N = RSX_PIE_GRID; for (int j = 0; j < N * N; j++) w->high[j] = pzb_high(k, ((float)(j % N) / ((N - 1) / 2) - 1) * (k.wide > 0 ? k.wide : 1.25f * w->r), ((float)(j / N) / ((N - 1) / 2) - 1) * 1.25f * w->r); } else memcpy(w->high, k.high, sizeof w->high); memcpy(w->swell, k.swell, sizeof w->swell); w->burnt = lim((float)k.blown / 7 + (k.is == PZB_FLOPS ? k.t * .5f : 0), 0, 1); w->slices = k.slices; w->wide = k.wide; w->seed = k.seed; }
        if (k.is == PZB_ON) for (const auto& c : k.string) if (c.on) if (rsx_strand* w = more(o.strand, o.strands)) { const V3 p = pzb_edge(k, c.a); a3(w->a, p); a3(w->b, c.b); const float l = len(p - c.b); w->tight = lim(l / 19, 0, 1); w->sag = .5f * (1 - w->tight); w->thick = .34f - .20f * w->tight; w->torn = lim(c.torn, 0, 1); w->age = c.age; w->kind = 1; w->glow = 1; w->seed = k.seed + (uint32_t)(c.a * 100); } }
    for (const auto& k : s_pzb_pie) if (k.is == PZB_AIR && k.t < .8f && body(k.of)) for (int i = 0; i < 5; i++) {      /* the cheese does not let go: glowing strings from his roof to the pizza that flies, longer and thinner, until they snap */
        const auto num = [&](uint32_t n) { uint32_t h = (k.seed + (uint32_t)i * 977u + n * 131u) * 2654435761u; h ^= h >> 15; h *= 0x2C1B3C6Du; return (float)(h >> 12 & 255u) / 255; }; const float to = (float)i - 2 + .8f * (num(0) - .5f), out_ = std::sqrt(std::fmax(1 - to * to / 9, .1f)); const V3 a = out_there(k.of, PZB_SIGN + V3{ .22f * to, .5f * num(1), -.1f }), b = k.at - k.way * (.88f * k.r * out_) + V3{ k.way.y, -k.way.x, 0 } * (1.35f * to), d = b - a; const float l = len(d), tears = PZB_PULL * (.55f + .5f * num(2)) / PZB_THROW, torn = (k.t - tears) / .28f; if (torn >= 1) continue;
        if (rsx_strand* w = more(o.strand, o.strands)) { a3(w->a, a); a3(w->b, b); w->tight = lim(k.t / tears, 0, 1); w->sag = .10f * l * (1 - w->tight); w->thick = (.42f - .30f * w->tight) * (.55f + .75f * num(3)); w->torn = lim(torn, 0, 1); w->age = k.t; w->kind = 1; w->glow = 1; w->seed = k.seed + 1000u + (uint32_t)i; } }
    for (const auto& b : s_pzb_bit) if (b.on) if (rsx_pie* w = more(a.pie, a.pies)) { a3(w->at, b.at); a3(w->x, b.x); a3(w->y, b.y); a3(w->z, b.z); w->r = b.r; w->turn = b.turn; w->baked = b.baked; w->fire = .35f; w->age = b.age + 1; a3(w->vel, b.vel); w->burnt = b.burnt; w->slices = b.slices; w->wide = 0; w->seed = b.seed; }
    for (int i = 0; i < s_pzb_splats; i++) { rsx_splat* w = more(a.splat, a.splats); if (!w) break; const PzbSplat& p = s_pzb_splat[i]; a3(w->at, p.at); a3(w->up, p.up); a3(w->vel, p.vel); w->size = p.size; w->age = p.age; w->kind = p.kind; w->seed = p.seed; }
    if (a.saws + a.slashes + a.pies + a.splats > 0) s_pzb_after = 14; if (s_pzb_after > 0) s_pzb_seen = rsx_live_draw_pizza(rd(FRAME), &a) != 0;
}
void pzb_frame() { if (s_pzb_after > 0) s_pzb_after--; }
void pzb_drawn(Game&, Special& s) { if (s_pzb_after > 0 && (!s_five_on || pzb_saws_out(s) || pzb_flying(s))) { static rsx_five none; none.rings = none.cuts = none.strands = none.ghosts = none.swarms = 0; pzb_draw(none); } }
void pzb_gone(Game& f, uint32_t v)
{
    for (auto& s : s_all) if (s.veh == v) for (uint32_t i = 0; i < 3; i++) if (s.car == PIZZA) hush(f, pzb_point(s, i)); for (auto& q : s_pzb) if (q.v == v) q = Pzb{}; for (auto& c : s_pzb_slash) if (c.v == v) c = PzbSlash{}; for (auto& c : s_pzb_roof) if (c.v == v) c = PzbRoof{};
    for (auto& k : s_pzb_pie) if (k.is && (k.of == v || (k.is == PZB_ON && k.car == v))) pzb_pie_ends(f, k);
}
void pzb_prepare() { rsx_live_draw_five_prepare(); rsx_live_draw_pizza_prepare(); }
float pzb_locked(const Special& s) { return s.over || !s.target ? -1.f : s.st == PZB_SAWS || s.st == PZB_DOUGH || s.st == PZB_DISC || s.st == PZB_STUCK ? 1.f : -1.f; }
/* The computer driver: is there use in it now? The saws at whoever does not race across, the pizza at one who is quick (it slows him down) or near. */
bool pzb_worth(Game&, const Special& s, const Man&, const Sight& o, int next, float& hold)
{
    hold = 0; if (next > 1 || o.l < 30 || o.c < .72f) return false; const V3 way = unit(flat(o.r)); const float beside = len(flat(o.vel) - way * dot(o.vel, way)); if (std::fabs(o.r.z) > (next ? 40.f : 14.f)) return false; (void)s;
    return next ? flees(o) < PZB_FLIES - 15 && beside < 75 : flees(o) < PZB_REACH - 15 && beside < 60;
}
constexpr Kind PZB_KIND = {
    .says = "Pizza Boy", .ready = PZB_READY, .reach = PZB_REACH, .has = pzb_has, .enter = pzb_enter, .tick = pzb_tick, .input = pzb_input, .aim = pzb_aim, .word = pzb_word, .may = pzb_may, .runs_on = pzb_runs_on,
    .off = pzb_off, .follows = 0, .look = pzb_look, .shows = [](const Special& s) { return !pzb_saws_out(s); } /* his cutters (switch 197): gone while they run over the road */, .locked = pzb_locked, .free_shot = 3, .drawn = pzb_drawn,
    .on = pzb_on, .frame = pzb_frame, .draw = pzb_draw, .gone = pzb_gone, .prepare = pzb_prepare,
    .worth = pzb_worth, .rear = false };      /* the times and distances of the computer drivers are Minion's (the defaults) */

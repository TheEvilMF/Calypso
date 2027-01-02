// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Mr. Slam (part of tm_newcars_special.cpp) ----
 *   Grand Slam     the bucket drops to the road and he lunges; the first car that touches it is scooped into it, hauled up before the cab and beaten on the road three times, then flung ahead. One too heavy to lift
 *                  (or a shape of its own) is beaten with the bucket three times. Nobody caught: one weak blow, and he is kicked back.
 *   Road Breaker   (alternate) the arms go up, the bucket comes down as a fist, and a crack tears 120 ft ahead in a second; whoever stands on it is thrown up when the front reaches HIM.
 * WHO DECIDES. The PC of Mr. Slam's driver: whom the bucket takes, high or under a roof, each new blow, when he lets go, where the crack begins and which way it goes. Every PC works out the rest by its own clock from the
 * message on: where boom and bucket are (tm_newcars_slam_moves.inc, the same table as his clips), so where the car in it hangs, blows, throws, the front of the crack. The PC of the victim takes his points.
 * A copy goes on from blow to blow by itself; a blow it has not reached when the next one is told is made up for, so no points are lost with a message.
 * HE DRIVES ON (the owner's order of 2027-01-01; until 1.1.12 he rolled at 25 mph at most and stood before every wall and every ramp): gas, brake, turbo and wheels are his driver's the whole time, a computer's too. hold_drive() only takes
 * back what the lunge has lent him, and lets the two no nearer to a wall than the one in the bucket is long: he slides along it. Everything that is measured between the two grows with his speed, for what comes over the line is late.
 * THE HELD CAR. Its body gets the speed that takes it to its place in the bucket (every PC moves its own copy), so walls, ground and other cars still count. What is SEEN is put exactly into the bucket after the physics and taken
 * back before the next frame's work, so nothing shakes, at any number of pictures and any latency. It is worked out in Mr. Slam's own space: from where it was when it was caught into the bucket within SCOOP.
 * Who is not taken: team mates, wrecks, whoever has his shield up (the teeth slip off; put up later it frees him), who is held already (a skull, a storm, a magnet, another bucket: the lower player number wins),
 * Twister in her own storm, whoever lay in a bucket less than SLAM_LET_BE ago. He is free at once when Mr. Slam dies, freezes, is moved away by the program or is himself taken. */
#include "tm_newcars_slam_moves.inc"
constexpr float LUNGE_TIME = .8f, LUNGE_KICK = 66 /* so much faster than he was, feet a second */, LUNGE_HARD = 380, LUNGE_TOP = 250, LUNGE_CATCH = .11f /* the bucket is down */, SCOOP = .22f, SHED = 130 /* so fast goes what the lunge has lent him, when it has caught somebody */, SHED_TO = 36.7f /* never below that */, LAG = .6f /* seconds: what the line and two PCs take, for a distance at his speed */, WALL_OFF = 30 /* out of a wall, feet a second */, ON_ROOF = .35f,
                SLAM_DMG = 15, FLING_DMG = 25, FLING_FAST = 74, FLING_UP = 24, BY_DMG = 8, BY_REACH = 14 /* 10 ft, and half a car */, MISS_DMG = 10, MISS_REACH = 12, KICKED_BACK = 26, SLAM_LET_BE = 3, SLAM_LOST = 45, NEAR = 80 /* whose view shakes */,
                CRACK_STEP = 7.5f, CRACK_WIDE = 12, CRACK_DMG[2] = { 45, 30 } /* near, far */, CRACK_HIGH[2] = { 13, 19 } /* they fly so high */, CRACK_STAYS = 17;
constexpr uint32_t WALL_N = 0x50;      /* in the ray's result, beside the place: which way the wall looks */
constexpr float BEAT_DMG[3] = { 17, 17, 16 };
constexpr uint32_t SLAM_START = 0x1928AE4u /* tank_car_slam_launch_start */, HYDRAULICS = 0x1928A94u /* tank_car_slam_power_up_lp */, WIND_UP = 0x1928A6Cu /* tank_car_crush_power_up */, CRUSH_BANG = 0x1928B0Cu /* tank_car_crush_explo */, CAR_HARD = 0x1927B40u /* v_impact_car_h */;
/* HIS SIZE (the owner, 2027-01-01: "Mr slam can be 15% bigger"): 1 = the loader of 1.1.12. Places on him in feet as they were drawn once go through sl_big, as Minion's through mn_big; his files went through tests/carsize with the same number, his rows
 * through our notes. What he reaches BEYOND his teeth, how long, how hard: as before. LONGEST, WIDEST, who is too heavy: the cars he can lift are the same ones. */
constexpr float SLAM_BIG = 147 / 128.f /* 1.148 */, SLAM_ROAD = -3.5f /* under his own middle */;
constexpr float sl_height(float z) { return (z - SLAM_ROAD) * SLAM_BIG + SLAM_ROAD; }
constexpr V3 sl_big(float x, float y, float z) { return { x * SLAM_BIG, y * SLAM_BIG, sl_height(z) }; }
constexpr V3 BOOM_PIN = sl_big(0, 4, 2.95f), BUCKET_PIN = sl_big(0, 9.2f, -1.35f), TEETH = sl_big(0, 13, -3.33f); constexpr float BACK_WALL = 10.35f * SLAM_BIG, PLATE = sl_height(-2.95f), LIP = 14.2f * SLAM_BIG, HALF_BUCKET = 4.95f * SLAM_BIG;
constexpr uint32_t HELD_HIGH = 0, HELD_LOW = 1u << 7, HELD_HEAVY = 1u << 8, HELD_MARK = 1u << 9;      /* the word of HOLD: player | blow << 5 | these */

struct Pose { V3 x{ 1, 0, 0 }, y{ 0, 1, 0 }, z{ 0, 0, 1 }, p; };      /* a car: its side, front, up and place */
Pose pose_of(uint32_t v) { return { side(v), front(v), up(v), place(v) }; }
Pose into(const Pose& s, const Pose& v) { const auto in = [&](V3 a) { return V3{ dot(a, s.x), dot(a, s.y), dot(a, s.z) }; }; return { in(v.x), in(v.y), in(v.z), in(v.p - s.p) }; }
Pose outof(const Pose& s, const Pose& l) { const auto to = [&](V3 a) { return s.x * a.x + s.y * a.y + s.z * a.z; }; return { to(l.x), to(l.y), to(l.z), s.p + to(l.p) }; }
struct Quat { float w = 1, x = 0, y = 0, z = 0; };
Quat quat(const Pose& a)
{
    const float m00 = a.x.x, m10 = a.x.y, m20 = a.x.z, m01 = a.y.x, m11 = a.y.y, m21 = a.y.z, m02 = a.z.x, m12 = a.z.y, m22 = a.z.z, t = m00 + m11 + m22; Quat q; float s;
    if (t > 0) { s = std::sqrt(t + 1) * 2; q = { .25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s }; }
    else if (m00 > m11 && m00 > m22) { s = std::sqrt(1 + m00 - m11 - m22) * 2; q = { (m21 - m12) / s, .25f * s, (m01 + m10) / s, (m02 + m20) / s }; }
    else if (m11 > m22) { s = std::sqrt(1 + m11 - m00 - m22) * 2; q = { (m02 - m20) / s, (m01 + m10) / s, .25f * s, (m12 + m21) / s }; }
    else { s = std::sqrt(1 + m22 - m00 - m11) * 2; q = { (m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, .25f * s }; }
    const float l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z); return l > .001f ? Quat{ q.w / l, q.x / l, q.y / l, q.z / l } : Quat{};
}
Pose turned_by(Quat q, V3 p)
{ const float x = q.x, y = q.y, z = q.z, w = q.w; return { { 1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y) }, { 2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x) }, { 2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y) }, p }; }
Quat mix(Quat a, Quat b, float k)
{
    const float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z, s = d < 0 ? -1.f : 1.f; const Quat q{ a.w + (s * b.w - a.w) * k, a.x + (s * b.x - a.x) * k, a.y + (s * b.y - a.y) * k, a.z + (s * b.z - a.z) * k };
    const float l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z); return l > .001f ? Quat{ q.w / l, q.x / l, q.y / l, q.z / l } : b;
}
V3 spin_to(const Pose& from, const Pose& to)      /* the turn from one to the other, radians, in the world */
{
    const Quat a = quat(from), b = quat(to); Quat q{ b.w * a.w + b.x * a.x + b.y * a.y + b.z * a.z, -b.w * a.x + b.x * a.w - b.y * a.z + b.z * a.y, -b.w * a.y + b.y * a.w - b.z * a.x + b.x * a.z, -b.w * a.z + b.z * a.w - b.x * a.y + b.y * a.x };
    if (q.w < 0) q = { -q.w, -q.x, -q.y, -q.z }; const V3 n{ q.x, q.y, q.z }; const float s = len(n); return s < 1e-5f ? V3{} : n * (2 * std::atan2(s, q.w) / s);
}
/* The car's hard shape: half its size, and its middle seen from its origin. One convex body says it itself, and so do the two long trucks, whose shape is of another class: with the size that suits for the rest the bucket
 * passed under Darkside from behind without a catch (2026-12-25). Sweet Tooth's box holds the flames of his head, 13 ft up: he keeps the size that suits. */
struct Hull { V3 half, mid; };
Hull hard(uint32_t v)      /* the shape itself: on it one stands */
{
    const uint32_t t = rd(v + V_TYPE), b = rigid(v), s = b ? rd(b + 0x10u) : 0, c = s ? rd(s) : 0; const bool truck = t == 900 || t == 909; if (const uint32_t at = c == 0xEF92E8u ? s + 0x20u : truck && c == 0xEF8DB0u ? s + 0x30u : 0) { const Hull h{ rv(at), rv(at + 0x10u) }; if (h.half.x > 1 && h.half.x < 9 && h.half.y > 2 && h.half.y < 24 && h.half.z > .5f && h.half.z < 9 && len(h.mid) < 8) return h; }
    return t == 921 ? Hull{ { 4.8f, 3.9f, 3.9f }, {} } : truck ? Hull{ { 6.5f, 20.5f, 5.5f }, { 0, 0, 3 } } : Hull{ { 4.4f, 9.2f, 3 }, { 0, 0, .8f } };
}
Hull hull(uint32_t v)
{
    /* Minion's wheels and plates stand out over his hard shape, which is no wider than Darkside's so that he gets through where Darkside does: whoever measures him for a bucket, a web, a coat, a hit goes by what one sees of him. */
    if (const TmNewCar* c = tm_newcar_body(v); c && c->entry->special == MINION) { constexpr float low = mn_height(-2.2f), top = mn_height(5.9f); return { { 4.85f * MINION_BIG, 11.1f * MINION_BIG, .5f * (top - low) }, { 0, .9f * MINION_BIG, .5f * (top + low) } }; }
    return hard(v);
}
float half_of(uint32_t v, V3 way) { const Hull h = hull(v); return std::fabs(dot(side(v), way)) * h.half.x + std::fabs(dot(front(v), way)) * h.half.y; }      /* half the car along a level direction */
/* So many reaches are measured to a car's middle, for cars that are 15 to 25 ft long: of Minion (46 ft), Darkside and Dark Tooth (42 ft) 20 ft could stand in it, and nothing happened. How much further than the longest (24.8 ft) and the widest (14.4 ft)
 * of the others this one stands out in the direction `way`: it comes on top of such a reach. 0 for all the others: for them nothing is different (tests/reach). */
constexpr float LONGEST = 12.6f, WIDEST = 7.4f;
float longer(uint32_t v, V3 way) { const Hull h = hull(v); return std::fabs(dot(side(v), way)) * std::fmax(h.half.x - WIDEST, 0.f) + std::fabs(dot(front(v), way)) * std::fmax(h.half.y - LONGEST, 0.f); }
/* Do the two boxes lie over each other, seen from above? Two hard bodies beside each other never do. */
bool over_him(uint32_t v, uint32_t c)
{
    const Hull a = hull(v), b = hull(c); const V3 r = flat(out_there(c, { b.mid.x, b.mid.y, 0 }) - out_there(v, { a.mid.x, a.mid.y, 0 }));
    for (const V3 w : { side(v), front(v), side(c), front(c) }) if (const V3 way = unit(flat(w)); std::fabs(dot(r, way)) > half_of(v, way) + half_of(c, way)) return false; return true;
}
bool too_heavy(uint32_t v) { const uint32_t t = rd(v + V_TYPE); return !on_wheels(v) || t == 900 || t == 903 || t == 904 || t == 907 || t == 909 || t == 911 || t == 922; }

struct Grip {      /* what one Mr. Slam does with boom and bucket, and who lies in it */
    int part; float at; bool struck; int blows;                /* the piece of the movement and the time in it; its blow has fallen; so many blows are done */
    uint32_t prey; bool heavy, gone; float since, x; int quarter; float skew; V3 from; Quat turn; Hull hull;      /* gone: he is let go. since the catch; how he lies: off the middle, by which quarter turned, and a little; where he was, in Mr. Slam's space */
    float road, look, flash; V3 was; V3 flash_at; bool shown; uint32_t straight[16], wrote[16];      /* the road before the bucket, against his own; until the next look; the light of a blow; his own place in the last frame; the held car is drawn in the bucket, and where it really is */
    V3 had, spun; float lost = 0, fly = -1; Pose from_; V3 out;      /* Mr. Slam's own speed and turning a tick ago; how long he has been far from the bucket; since he was thrown (another PC's car, < 0: no), from where and how fast: his picture flies on from the bucket until his own PC's word is here */
    float want /* the road before the bucket as last looked at; road follows it */, tipped /* so long on his roof */, bang /* until the next knock against a wall is heard */; bool shed /* the lunge's speed is gone */, hung /* one too heavy to lift goes as fast as he does: from then on the hook alone holds the two together, and they do not push each other */;
    float start; uint32_t slipped; int crack; };      /* how fast he was; whose shield has turned the teeth away, by player; the crack of this use */
int s_grips; Grip s_grip[SLOTS]; double s_slam_had[32];
rsx_blow s_blows[12]; int s_nblows; bool s_quake /* the renderer draws them */;
struct Crack { uint32_t of; rsx_crack c; int n, puffed; float long_, was; uint32_t had, loud; bool on; } s_cracks[6];

Grip& grip(const Special& s) { return s_grip[slot_of(s)]; }
void bucket_angles(const Grip& g, float at, float& boom, float& bucket)
{
    boom = 5; bucket = 6; if (g.part < 0) return; const Part& p = PART[g.part]; const int most = (int)std::lround(p.lasts * MOVE_RATE); const float x = lim(at * MOVE_RATE, 0, (float)most); const int i = std::min((int)x, most - 1); const float k = x - (float)i;
    const auto &a = MOVES[p.row + i], &b = MOVES[p.row + i + 1]; boom = ((float)a[0] + (float)(b[0] - a[0]) * k) * .01f; bucket = ((float)a[1] + (float)(b[1] - a[1]) * k) * .01f;
}
V3 about_x(V3 p, V3 pin, float degrees) { const float a = degrees * .0174533f, c = std::cos(a), s = std::sin(a), y = p.y - pin.y, z = p.z - pin.z; return { p.x, pin.y + c * y - s * z, pin.z + s * y + c * z }; }
V3 on_bucket(const Grip& g, float at, V3 p) { float a, b; bucket_angles(g, at, a, b); return about_x(about_x(p, BUCKET_PIN, b), BOOM_PIN, a); }      /* a point of the bucket, on the car */
Pose lies(const Grip& g, float at)      /* where the car lies, in Mr. Slam's space: against the back wall, on the plate, half of it out over the edge */
{
    float boom, bucket; bucket_angles(g, at, boom, bucket); const float a = 1.570796f * (float)g.quarter + g.skew, s = std::sin(a), c = std::cos(a); const Hull& h = g.hull; Pose r{ { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 }, {} };
    const V3 mid = r.x * h.mid.x + r.y * h.mid.y + r.z * h.mid.z; r.p = V3{ g.x, BACK_WALL + std::fabs(s) * h.half.x + std::fabs(c) * h.half.y, PLATE + .9f + h.half.z } - mid;
    r.p = about_x(about_x(r.p, BUCKET_PIN, bucket), BOOM_PIN, boom); const auto dir = [&](V3 q) { return about_x(q, {}, boom + bucket); }; r.x = dir(r.x); r.y = dir(r.y); r.z = dir(r.z); return r;
}
float lowest(const Pose& w, const Hull& h) { return w.p.z + w.x.z * h.mid.x + w.y.z * h.mid.y + w.z.z * h.mid.z - std::fabs(w.x.z) * h.half.x - std::fabs(w.y.z) * h.half.y - std::fabs(w.z.z) * h.half.z; }
Pose held_at(const Special& s, const Grip& g, const Pose& me, float at, float since, float over)      /* the same in the world; over: his hard shape stays so far above the road */
{
    Pose l = lies(g, at); const float t = SCOOP + lim((len(l.p - g.from) - 8) * .012f, 0, .12f), k = lim(since / t, 0, 1), q = k * k * (3 - 2 * k); if (k < 1) l = turned_by(mix(g.turn, quat(l), q), g.from + (l.p - g.from) * q + V3{ 0, 0, 1.1f * std::sin(3.14159f * k) });
    Pose w = outof(me, l); const V3 road = outof(me, { {}, {}, {}, { 0, l.p.y, SLAM_ROAD } }).p; const float low = lowest(w, g.hull) - (road.z + g.road + over); if (low < 0) w.p.z -= low; (void)s; return w;
}
bool on_road(Game& f, uint32_t v) { Ground g; return ground(f, place(v), 9, g) && lowest(pose_of(v), hull(v)) - g.z < 3.4f; }      /* and not in the air */
Special* special_of(int slot) { Special& s = s_all[slot]; return s.veh && s.car == SLAM ? &s : nullptr; }
Pose engine_pose(uint32_t v) { const uint32_t b = rigid(v); return b ? Pose{ rv(b + 0xF0), rv(b + 0x100), rv(b + 0x110), rv(b + 0x120) } : pose_of(v); }      /* where the physics has him NOW: what is drawn is a step older, and a pull measured there swings for ever */
/* The program has put him somewhere else (a teleporter, a new start): asked of the body, for the picture always hangs in the bucket. He is not dragged back over the map (2026-12-25: 300 ft at 280 ft/s). */
float far_off(const Special& s) { return SLAM_LOST + LAG * len(speed(s.veh)); }      /* farther than that is no lag */
bool astray(const Special& s) { const Grip& g = grip(s); return g.prey && !g.heavy && g.since > .5f && len(engine_pose(g.prey).p - outof(pose_of(s.veh), lies(g, g.at)).p) > far_off(s); }
/* Two Mr. Slams on two PCs take each other before they know of it: the higher player number lets go. Without this both did, and both specials were gone. */
bool outbid(const Special& s) { const Grip& g = grip(s); const Special* q = g.prey ? find(g.prey) : nullptr; return q && q->car == SLAM && q->st == S_HOLD && !q->over && player(q->veh) < player(s.veh) && grip(*q).prey == s.veh && !grip(*q).gone && !grip(*q).heavy && alive(q->veh); }
bool grips(const Special& s) { const Grip& g = grip(s); return s.car == SLAM && s.st == S_HOLD && !s.over && g.prey && !g.gone && !g.heavy && alive(s.veh) && alive(g.prey) && rf(g.prey + V_SHIELD) <= 0 && !outbid(s) && !astray(s); }
Special* slam_of(uint32_t v)      /* who has him in his bucket: of two the lower player number */
{ Special* q = nullptr; if (v && s_grips) for (int i = 0; i < SLOTS; i++) if (Special* s = special_of(i); s && grip(*s).prey == v && grips(*s) && (!q || player(s->veh) < player(q->veh))) q = s; return q; }
bool lifted(uint32_t v) { return slam_of(v) != nullptr; }

/* ---- to the renderer ---- */
void show_quakes()
{
    rsx_crack c[6]; int m = 0; for (const auto& k : s_cracks) if (k.on) c[m++] = k.c; s_quake = rsx_live_draw_quakes(rd(FRAME), s_blows, s_nblows, c, m) != 0;
}
void quakes_frame() { static int after; bool any = s_nblows > 0; for (const auto& k : s_cracks) any |= k.on; if (any) after = 8; if (after > 0) { after--; show_quakes(); } }

/* ---- what is felt and heard ---- */
void near_shake(Game& f, V3 at, float how, float reach = NEAR) { each_car([&](uint32_t v) { if (!person(v)) return; const float l = len(place(v) - at); if (l < reach) { shake(f, v, how * (1 - l / reach)); if (l < .6f * reach) rumble(f, v); } }); }
void flash(Grip& g, V3 at, float how) { g.flash = how; g.flash_at = at; }
uint32_t seed_of(const Special& s, int n) { const Grip& g = grip(s); (void)g; return ((uint32_t)(int32_t)std::lround(place(s.veh).x * .25f) * 7919u + (uint32_t)(int32_t)std::lround(place(s.veh).y * .25f) * 104729u + player(s.veh) * 31u + (uint32_t)n * 2654435761u) | 1u; }
int ground_kind(Game& f, V3 p);
float shade_at(Game& f, V3 p) { const V3 sun = unit(rv(SUN_WAY) * -1), q = p + V3{ 0, 0, 2 }; return free_line(f, q, q + sun * 170) ? 0.f : 1.f; }      /* 0 the sun gets there .. 1 not */
/* The road breaks: for the renderer a star of cracks, else the program's dust and sparks. how: .3 the empty bucket .. 1 with a car in it */
void quake(Game& f, V3 at, V3 up_, V3 way, float how, uint32_t seed)
{
    if (s_nblows == 12) { for (int i = 1; i < 12; i++) s_blows[i - 1] = s_blows[i]; s_nblows--; } rsx_blow& b = s_blows[s_nblows++]; b = {}; b.at[0] = at.x; b.at[1] = at.y; b.at[2] = at.z; b.up[0] = up_.x; b.up[1] = up_.y; b.up[2] = up_.z; b.way[0] = way.x; b.way[1] = way.y; b.way[2] = way.z; b.strength = how; b.seed = seed; b.ground = ground_kind(f, at); b.shade = shade_at(f, at); show_quakes();
    puff(f, 0x12, at + V3{ 0, 0, 1 }, 1.6f * how); if (s_quake) return; const V3 a = at + V3{ 0, 0, .4f };
    puff(f, how > .6f ? 0x53 : 0x52, a, .5f + .5f * how); puff(f, 0x7A, a, .6f + .7f * how); puff(f, 0x14, a + V3{ 0, 0, .8f }, .8f + 1.8f * how); if (how > .5f) { puff(f, 0x5D, a, .9f * how); puff(f, 0x2A, a, 1.2f * how); puff(f, 0x7E, a, 1.6f * how); }
}
/* Where a blow falls: the road under the teeth. */
bool under_teeth(Game& f, const Special& s, V3& at, V3& up_)
{ const Pose me = pose_of(s.veh); Pose l; l.p = V3{ 0, LIP, 0 }; const V3 p = outof(me, l).p; Ground q; up_ = { 0, 0, 1 }; if (!ground(f, p, 14, q)) { at = p + V3{ 0, 0, SLAM_ROAD }; return false; } at = { p.x, p.y, q.z }; const V3 n = up(s.veh); if (n.z > .7f) up_ = n; return true; }
void hop(Game& f, uint32_t v, float up_, float nose) { if (own(v)) speeds(f, v, speed(v) + V3{ 0, 0, up_ }, turning(v) + side(v) * nose); }      /* nose < 0: his rear wheels leave the road */
bool open_way(Game& f, uint32_t a, uint32_t b) { return free_line(f, place(a) + V3{ 0, 0, 4 }, place(b) + V3{ 0, 0, 2.5f }) || free_line(f, place(a) + V3{ 0, 0, 7 }, place(b) + V3{ 0, 0, 5 }); }      /* no wall between them; a kerb or a parked car does not count */
/* Everybody else near a blow. */
void bystanders(Game& f, Special& s, V3 at, uint32_t but, float points, float reach)
{
    each_car([&](uint32_t v) {
        if (v == but || !enemy(s.veh, v) || copter(v)) return; V3 r = place(v) - at; if (len(r) > reach + longer(v, unit(flat(r))) || std::fabs(r.z) > 9 || lifted(v) || !open_way(f, s.veh, v)) return; hurt(f, s.veh, v, T_WIND, points, at); if (rf(v + V_SHIELD) > 0) return;
        r.z = 0; move(f, v, speed(v) + unit(r) * 26 + V3{ 0, 0, 15 }, turning(v) + V3{ 0, 0, 1.5f }); rumble(f, v); shake(f, v, .5f); noise(f, s.veh, storm_sound(CLASHES), body(v) + 0x40, true); });
}
/* ---- one blow with the car ---- */
void blow_sounds(Game& f, const Special& s, int n, V3 at)      /* three different ones, each heavier; heard over the street */
{
    const uint32_t v = s.veh; noise_at(f, v, CAR_HARD, at, 1, -.5f + .5f * (float)n);
    if (n == 0) { noise_at(f, v, storm_sound(ERUPTS), at, 1, .2f); noise_at(f, v, CRUNCH, at, 1, -.2f); }
    else if (n == 1) { noise_at(f, v, CRUSH_BANG, at, 1, 0); noise_at(f, v, storm_sound(BLOW), at, 1, -.3f); }
    else { noise_at(f, v, storm_sound(ERUPTS), at, 1, -.8f); noise_at(f, v, storm_sound(STRIKES), at, 1, -.5f); noise_at(f, v, BANG, at, .9f, -.4f); noise_at(f, v, storm_sound(BLOW), at, 1, .3f); }
}
void strike(Game& f, Special& s, int n, bool late)      /* late: made up for, its moment is over: only the points */
{
    Grip& g = grip(s); const uint32_t v = g.prey; if (g.heavy) {
        bool there = v && alive(v); if (there) { const Pose l = into(pose_of(s.veh), pose_of(v)); const float ey = std::fabs(l.x.y) * g.hull.half.x + std::fabs(l.y.y) * g.hull.half.y; there = l.p.y - ey < LIP + 7 && l.p.y + ey > 4 && std::fabs(l.p.x) < 6 + std::fabs(l.x.x) * g.hull.half.x + std::fabs(l.y.x) * g.hull.half.y; }
        if (!there) return; const V3 at = outof(pose_of(s.veh), { {}, {}, {}, on_bucket(g, PART[g.part].hit, TEETH) }).p; hurt(f, s.veh, v, T_WIND, BEAT_DMG[n], at); if (late) return;
        if (V3 a, b; under_teeth(f, s, a, b)) quake(f, a, b, front(s.veh), .45f + .1f * (float)n, seed_of(s, n));      /* what stands on the road presses it in */
        puff(f, 0x14, at, 2.2f); puff(f, 0x12, at, 1.2f); puff(f, 0x15, at, 1.5f); puff(f, 0x51, at - V3{ 0, 0, 3 }, 1); flash(g, at, .8f); blow_sounds(f, s, n, at); near_shake(f, at, .7f); hop(f, s.veh, 5, -.7f); rumble(f, v); shake(f, v, .9f);
        if (rf(v + V_SHIELD) <= 0 && on_wheels(v)) { const V3 u = speed(v), w = speed(s.veh); move(f, v, V3{ w.x + (u.x - w.x) * .45f, w.y + (u.y - w.y) * .45f, u.z - 6 }, turning(v) * .5f); } return; }
    if (late) { if (v && alive(v)) hurt(f, s.veh, v, T_WIND, SLAM_DMG, place(s.veh)); return; }
    V3 at, up_; const bool road = under_teeth(f, s, at, up_), has = v && grips(s) && slam_of(v) == &s;
    if (road) { quake(f, at, up_, front(s.veh), has ? .75f + .125f * (float)n : .35f, seed_of(s, n)); if (has) blow_sounds(f, s, n, at); else noise_at(f, s.veh, storm_sound(ERUPTS), at, .5f, .3f); flash(g, at, has ? 1.f : .4f); }
    hurt_things(f, s.veh, at, BY_REACH, T_WIND, SLAM_DMG);
    near_shake(f, at, has ? .8f + .15f * (float)n : .3f); hop(f, s.veh, has ? 9.f + 1.5f * (float)n : 4.f, has ? -1.5f - .2f * (float)n : -.6f); if (!has) return;
    hurt(f, s.veh, v, T_WIND, SLAM_DMG, at); shake(f, v, 1.1f); rumble(f, v); puff(f, 0x7E, place(v) + V3{ 0, 0, 1.5f }, 1.3f); puff(f, 0x15, place(v) + V3{ 0, 0, 1 }, 1.4f); if (alive(v) && road) bystanders(f, s, at, v, BY_DMG, BY_REACH);
}
/* What he gives the other when he lets go: his speed, but not a knock he got in this very tick (hold_drive() takes such a leap back, later in the tick: one who was freed just then flew off with 1,890 ft/s, 2027-01-01). */
V3 his_speed(const Special& s, const Grip& g)
{
    V3 u = speed(s.veh); const float is = std::hypot(u.x, u.y), most = std::min(own(s.veh) ? std::hypot(g.had.x, g.had.y) + 50 : 300.f, 300.f); if (is > most) { const float k = most / is; u.x *= k; u.y *= k; } return u;
}
void let_fall(Game& f, Special& s, const char* why, bool fall = true)      /* he is free: what the body really does is seen again from the next frame on */
{ Grip& g = grip(s); if (!g.prey || g.gone) return; const bool outbid_ = outbid(s); g.gone = true; s_slam_had[player(g.prey) & 31u] = now(); if (fall && !g.heavy && !outbid_ && g.lost <= 0 && alive(g.prey) && g.since < 90) { const V3 u = his_speed(s, g), w = speed(g.prey); speeds(f, g.prey, { u.x * .8f, u.y * .8f, lim(w.z, -30, 8) }, turning(g.prey) * .3f);
  if (!own(g.prey) && g.fly < 0) { g.fly = 0; g.from_ = held_at(s, g, pose_of(s.veh), g.at, g.since, .25f); g.out = { u.x * .8f, u.y * .8f, lim(w.z, -8, 8) }; } }      /* his PC has him elsewhere by a way of the line: he glides there */
  tell("the bucket of player %u lets player %u go: %s", player(s.veh), player(g.prey), why); }
void fling(Game& f, Special& s)
{
    Grip& g = grip(s); const uint32_t v = g.prey; if (!v || !grips(s) || slam_of(v) != &s) { let_fall(f, s, "nobody there to throw"); return; }
    V3 y = front(s.veh); y.z = 0; y = unit(y); const V3 u = his_speed(s, g); const float on = std::max(dot(u, y), 0.f); const V3 a = place(v) + V3{ 0, 0, 1 }, b = a + y * (70 + .6f * on) - V3{ 0, 0, 3 }; float fast = FLING_FAST; if (!free_line(f, a, b)) fast = lim((dot(rv(f.local(0) + 0x40u) - a, y) - 13) * 1.35f - on, 6, FLING_FAST);      /* not into the wall before him; his own speed comes on top */
    const V3 out = V3{ u.x, u.y, 0 } + y * fast + V3{ 0, 0, FLING_UP }; if (!own(v)) { g.fly = 0; g.from_ = held_at(s, g, pose_of(s.veh), g.at, g.since, .25f); g.out = out; } hurt(f, s.veh, v, T_WIND, FLING_DMG, place(s.veh)); let_fall(f, s, "thrown", false);
    speeds(f, v, out, side(s.veh) * -5.5f + V3{ 0, 0, 1.6f }); burn(f, v, s.veh, 0); lasting(f, s, 3, 0x2C, body(v) + 0x10, { 0, 0, 1 }, .9f); puff(f, 0x14, place(v), 1.8f); puff(f, 0x12, place(v), 1.2f);
    noise(f, s.veh, TOSS, body(v) + 0x40, true); sound(f, s, SLAM_START, true); sound(f, s, SALVO, true); noise(f, s.veh, storm_sound(CLASHES), body(v) + 0x40, true); shake(f, s.veh, .5f); shake(f, v, 1); rumble(f, v); rumble(f, s.veh); hop(f, s.veh, 4, -.8f);
    tell("player %u throws player %u: %.0f %.0f %.0f ft/s", player(s.veh), player(v), out.x, out.y, out.z);
}
/* ---- the catch ---- */
constexpr uint32_t held_word(uint32_t player, int blow, bool low, bool heavy) { return HELD_MARK | (player & 31u) | (uint32_t)blow << 5 | (low ? HELD_LOW : 0u) | (heavy ? HELD_HEAVY : 0u); }
bool slips(Game& f, Special& s, uint32_t v)      /* the teeth do not hold him */
{
    if (rf(v + V_SHIELD) > 0) { Grip& g = grip(s); if (const uint32_t bit = 1u << (player(v) & 31u); !(g.slipped & bit)) { g.slipped |= bit; noise(f, s.veh, CLANK, body(v) + 0x40, true); puff(f, 0x15, place(v), 1); tell("the bucket of player %u slips off player %u: his shield", player(s.veh), player(v)); } return true; }
    const double ago = now() - s_slam_had[player(v) & 31u]; if ((ago >= 0 && ago < SLAM_LET_BE) || in_her_eye(v) || hangs(v) || f.go(0x1D167Cu, { v })) return true;
    for (const auto& q : s_all) if (q.veh && q.car == TWISTER) for (int i = 0; i < q.ngot; i++) if (q.got[i].veh == v && !q.got[i].done) return true;
    return !open_way(f, s.veh, v);
}
uint32_t in_the_bucket(Game& f, Special& s)      /* whoever has a good part of himself before or in the open bucket; the nearest to its middle */
{
    const Pose me = pose_of(s.veh); uint32_t best = 0; float least = 1e9f;
    each_car([&](uint32_t v) {
        if (!enemy(s.veh, v)) return; const Pose l = into(me, pose_of(v)); if (l.p.y < 2 || l.p.y > 60 || std::fabs(l.p.x) > 24) return; const Hull h = hull(v);
        const float ex = std::fabs(l.x.x) * h.half.x + std::fabs(l.y.x) * h.half.y + std::fabs(l.z.x) * h.half.z, ey = std::fabs(l.x.y) * h.half.x + std::fabs(l.y.y) * h.half.y + std::fabs(l.z.y) * h.half.z, ez = std::fabs(l.x.z) * h.half.x + std::fabs(l.y.z) * h.half.y + std::fabs(l.z.z) * h.half.z;
        const V3 c = l.p + l.x * h.mid.x + l.y * h.mid.y + l.z * h.mid.z; const float closing = dot(speed(s.veh) - speed(v), me.y), reach = LIP + 1.2f + lim(closing * .045f, 0, 9);
        if (std::fabs(c.x) > HALF_BUCKET + ex - 2.4f || c.y - ey > reach || c.y + ey < 7.5f * SLAM_BIG || c.z - ez > sl_height(2.2f) || c.z + ez < SLAM_ROAD) return;
        const float far_ = std::fabs(c.x) + .3f * std::fabs(c.y - ey - LIP); if (far_ < least && !slips(f, s, v)) least = far_, best = v; });
    return best;
}
int quarter_of(const Pose& l) { return (int)std::lround(std::atan2(l.y.x, l.y.y) / 1.570796f); }
void grab_him(Game& f, Special& s, uint32_t v, bool heavy)
{
    Grip& g = grip(s); g.prey = v; g.heavy = heavy; g.gone = false; g.since = 0; g.had = speed(s.veh); g.spun = turning(s.veh); g.hull = hull(v); const Pose l = into(pose_of(s.veh), pose_of(v)); g.from = l.p; g.turn = quat(l);
    const float a = std::atan2(l.y.x, l.y.y); g.quarter = quarter_of(l); g.skew = lim(a - 1.570796f * (float)g.quarter, -.16f, .16f); const bool across = g.quarter & 1; g.x = lim(l.p.x, across ? -1.6f : -1.f, across ? 1.6f : 1.f); g.road = g.want = 0; g.look = 0; g.shed = g.hung = false; g.tipped = g.bang = 0;
    tell("the bucket of player %u has player %u%s: %.1f %.1f %.1f before him, quarter %d", player(s.veh), player(v), heavy ? " (too heavy to lift)" : "", l.p.x, l.p.y, l.p.z, g.quarter); if (!heavy) pass_by(f);      /* at once: two ticks later the two had touched already, and he got the first push */
}
void go_part(Special& s, int part, float at = 0) { Grip& g = grip(s); g.part = part; g.at = at; g.struck = false; }
bool low_roof(Game& f, const Special& s, const Grip& g)      /* no room to lift him: here, or where he drives during this blow */
{
    const Pose me = pose_of(s.veh); const V3 u = flat(speed(s.veh)); const float need = (g.quarter & 1 ? 23.f : 23.f + 1.1f * (g.hull.half.y - 4)) + 2 * (g.hull.half.z - 1.65f) + 13.3f * (SLAM_BIG - 1);      /* the last: his longer arms, worked out from MOVES */
    for (int i = 0; i < (len(u) > 8 ? 4 : 1); i++) {
        const V3 on = u * (.3f * (float)i); float road = me.p.z + SLAM_ROAD; Ground q; if (i && ground(f, me.p + on, 20, q)) road = q.z;
        for (float y : { 7 * SLAM_BIG, 13 * SLAM_BIG }) { Pose l; l.p = { 0, y, 4 }; V3 a = outof(me, l).p + on; if (i) a.z = road - SLAM_ROAD + 4; V3 b = a; b.z = road + need; if (!free_line(f, a, b)) return true; } }
    return false;
}
void slam_loop(Game& f, Special& s, uint32_t rec) { quiet(f, s); if (rec) { s.loop = noise(f, s.veh, rec, body(s.veh) + 0x40, false); s.humming = true; } }
/* A blow of HOLD begins: blow 0..2, 3 = the throw. */
void next_blow(Game& f, Special& s, int n, bool low)
{
    Grip& g = grip(s); const float was = g.at; const int is = g.blows, old = g.part; while (g.blows < n && g.blows < 3) { strike(f, s, g.blows, !(g.blows == is && !g.struck && g.part >= 0 && g.at > PART[g.part].hit - .3f)); g.blows++; }      /* what this PC has missed: a moment too late it is still seen and heard */
    const bool same = is == n && old >= P_UP_1 && !g.struck && n; go_part(s, g.heavy ? P_BEAT_1 + std::min(n, 2) : n >= 3 ? (low ? P_LOW_THROW : P_THROW) : (low ? P_LOW_1 : P_UP_1) + n, same ? was : 0); g.blows = std::max(g.blows, n); if (same) return;      /* only the roof is another one than this PC thought */
    slam_loop(f, s, HYDRAULICS); if (s.loop) louder(f, s.loop, 1.2f, -.4f + .35f * (float)n); if (n) sound(f, s, WIND_UP, true);
}
/* ---- the crack ---- */
float dice(uint32_t seed, int i) { uint32_t x = seed + 0x9E3779B9u * (uint32_t)(i + 1); x ^= x >> 15; x *= 0x85EBCA6Bu; x ^= x >> 13; x *= 0xC2B2AE35u; x ^= x >> 16; return (float)(x >> 8) / 16777216.f; }
int ground_kind(Game& f, V3 p);
void crack_starts(Game& f, Special& s, V3 from, float yaw)
{
    Crack* k = &s_cracks[0]; for (auto& q : s_cracks) if (!q.on) { k = &q; break; } else if (q.c.age > k->c.age) k = &q; *k = Crack{}; k->on = true; k->of = s.veh; rsx_crack& c = k->c; c.width = CRACK_WIDE; grip(s).crack = (int)(k - s_cracks);
    c.seed = (s.place[0] * 7919u + s.place[1] * 104729u + s.target * 31u + player(s.veh)) | 1u; const V3 d{ std::sin(yaw), std::cos(yaw), 0 }, e{ d.y, -d.x, 0 }; Ground g; V3 was = from; if (ground(f, from, 14, g)) was.z = g.z; float zig = dice(c.seed, 90) < .5f ? 1.f : -1.f; int n = 0; const char* why = "its whole length"; V3 up_{ 0, 0, 1 };
    const auto set = [&](int i, V3 p, V3 u) { c.path[i][0] = p.x; c.path[i][1] = p.y; c.path[i][2] = p.z; c.up[i][0] = u.x; c.up[i][1] = u.y; c.up[i][2] = u.z; }; set(0, was, up_);
    for (int i = 1; i < 17; i++) {
        zig = -zig; V3 q = from + d * (CRACK_STEP * (float)i) + e * (zig * (1.1f + 2.6f * dice(c.seed, i))); q.z = was.z;
        if (!ground(f, q, 20, g)) { why = "there is no ground"; break; } if (g.moves) { why = "the ground moves"; break; } if (was.z - g.z > 6) { why = "it goes down there"; break; } if (g.z - was.z > 4.5f) { why = "a step up"; break; } if (g.up < .62f) { why = "too steep"; break; }
        q.z = g.z; if (deadly(f, q + V3{ 0, 0, 2 })) { why = "a volume that kills"; break; } if (!free_line(f, was + V3{ 0, 0, 3 }, q + V3{ 0, 0, 3 }) && !vm_read16(f.local(0) + 0x2Au)) { why = "a wall"; break; }
        const V3 t = unit(q - was); up_ = unit(V3{ -t.z * d.x, -t.z * d.y, std::sqrt(d.x * t.x * d.x * t.x + d.y * t.y * d.y * t.y) + .3f }); set(i, q, up_); was = q; n = i; }
    for (int i = n + 1; i < 17; i++) set(i, was, up_); k->n = n; k->long_ = CRACK_STEP * (float)n; c.ground = ground_kind(f, from); for (int i = 0; i < 17; i++) c.shade[i] = i <= n ? shade_at(f, V3{ c.path[i][0], c.path[i][1], c.path[i][2] }) : c.shade[n]; show_quakes();
    tell("the crack of player %u from %.0f %.0f %.0f, %.0f degrees, %.0f ft: %s; ground %d", player(s.veh), from.x, from.y, from.z, yaw * 57.3f, k->long_, why, c.ground);
}
V3 crack_at(const Crack& k, float l) { const float x = lim(l / CRACK_STEP, 0, 15.999f); const int i = (int)x; const float q = x - (float)i; const auto &a = k.c.path[i], &b = k.c.path[i + 1]; return { a[0] + (b[0] - a[0]) * q, a[1] + (b[1] - a[1]) * q, a[2] + (b[2] - a[2]) * q }; }
bool crack_to_see(const Special& s) { if (alive(s.veh)) for (const auto& k : s_cracks) if (k.on && k.of == s.veh && k.c.age < 2.6f && len(crack_at(k, 0) - place(s.veh)) < 45 && s.st < LINK_A) return true; return false; }      /* the view stays up a moment longer, while the slabs stand and he has not driven on */
void crack_throws(Game& f, Crack& k, float from, float to)      /* everybody whom the front passes now */
{
    const V3 a{ k.c.path[0][0], k.c.path[0][1], k.c.path[0][2] }; V3 d = crack_at(k, k.long_) - a; d.z = 0; if (len(d) < 1) return; d = unit(d); const V3 e{ d.y, -d.x, 0 }; const uint32_t me = k.of; if (!find(me)) return;
    each_car([&](uint32_t v) {
        if (!enemy(me, v) || !on_wheels(v) || k.had >> (player(v) & 31u) & 1u || lifted(v) || hangs(v)) return; const Hull h = hull(v); const Pose p = pose_of(v); const V3 r = p.p - a; const float along = dot(r, d), ey = std::fabs(dot(p.x, d)) * h.half.x + std::fabs(dot(p.y, d)) * h.half.y, ex = std::fabs(dot(p.x, e)) * h.half.x + std::fabs(dot(p.y, e)) * h.half.y;
        if (along - .5f * ey > to || along + ey < from || along < -4 || along - .5f * ey > k.long_ + 1) return; const V3 c = crack_at(k, along); if (std::fabs(dot(p.p - c, e)) > .5f * CRACK_WIDE + .8f * ex) return; if (lowest(p, h) - c.z > 3.6f || p.p.z < c.z - 4) return;      /* in the air: it goes through under him */
        k.had |= 1u << (player(v) & 31u); const float far_ = lim(along / 120, 0, 1), rnd = dice(k.c.seed, 40 + (int)player(v)); hurt(f, me, v, T_WIND, CRACK_DMG[0] + (CRACK_DMG[1] - CRACK_DMG[0]) * far_, c); if (rf(v + V_SHIELD) > 0) { tell("the crack of player %u does nothing to player %u: his shield", player(me), player(v)); return; }
        const float high = (CRACK_HIGH[0] + (CRACK_HIGH[1] - CRACK_HIGH[0]) * rnd) * (rd(v + V_TYPE) == 909 ? .12f : too_heavy(v) ? .4f : 1.f), off_ = dot(p.p - c, e) < 0 ? -1.f : 1.f; const V3 u = speed(v), out{ u.x * .7f, u.y * .7f, 0 };
        move(f, v, out + d * 16 + e * (off_ * 9) + V3{ 0, 0, std::sqrt(256 * high) }, too_heavy(v) ? V3{ .3f, .3f, .4f } : V3{ e.x * off_ * 1.2f + d.x * off_ * 2.2f, e.y * off_ * 1.2f + d.y * off_ * 2.2f, (rnd - .5f) * 5 });
        rumble(f, v); shake(f, v, 1.1f); noise(f, me, CAR_HARD, body(v) + 0x40, true); noise(f, me, storm_sound(CLASHES), body(v) + 0x40, true); if (!s_quake) { puff(f, 0x2A, c, 1); puff(f, 0x14, c + V3{ 0, 0, 1 }, 1.6f); }
        tell("the crack of player %u throws player %u up: %.0f ft along, %.0f ft high", player(me), player(v), along, high); });
}
/* Time goes on for cracks and blows: once a frame, not while the game is paused. */
void slams_on(Game& f, float d)
{
    s_grips = 0; for (int i = 0; i < SLOTS; i++) if (const Special* s = special_of(i)) { const Grip& g = grip(*s); s_grips += (g.prey && !s->over) || g.shown; } s_holding += s_grips;
    int n = 0; for (int i = 0; i < s_nblows; i++) { s_blows[i].age += d; if (s_blows[i].age < CRACK_STAYS) { if (n != i) s_blows[n] = s_blows[i]; n++; } } s_nblows = n;
    for (auto& k : s_cracks) if (k.on) {
        k.c.age += d; k.c.gone = lim((k.c.age - 5.2f) / 1.4f, 0, 1); if (k.c.age > CRACK_STAYS) { k = Crack{}; continue; } if (k.c.age > 1.4f) continue;
        k.was = k.c.reach; k.c.reach = lim(TEAR * k.c.age, 0, k.long_); if (k.c.reach > k.was || k.c.age <= d * 1.5f) crack_throws(f, k, k.was, k.c.reach), hurt_things(f, k.of, crack_at(k, k.c.reach) + V3{ 0, 0, 3 }, 9, T_WIND, CRACK_DMG[0], 4);
        const V3 at = crack_at(k, k.c.reach); Special* s = find(k.of); if (s && s->st == S_ROAD) wv(PLACE + 0x40u * slot_of(*s) + 0x30, at, 1);
        while (k.puffed * CRACK_STEP <= k.c.reach && k.puffed <= k.n) { const V3 p = crack_at(k, CRACK_STEP * (float)k.puffed); if (!s_quake) { puff(f, 0x52, p + V3{ 0, 0, .5f }, .55f); if (k.puffed & 1) puff(f, 0x2A, p + V3{ 0, 0, .5f }, .9f); else puff(f, 0x14, p + V3{ 0, 0, 1 }, 1.2f); }
            if (k.puffed % 4 == 2) { noise_at(f, k.of, storm_sound(LANDS), p, .8f, .6f * dice(k.c.seed, k.puffed) - .5f); near_shake(f, p, .35f, 60); } k.puffed++; } }
}
/* ---- the held car: at its own turn in the frame, before its physics; and once more after the physics, only for the eye ---- */
void unlift(uint32_t v)
{ if (s_grips) for (int i = 0; i < SLOTS; i++) if (Grip& g = s_grip[i]; g.shown && g.prey == v) { g.shown = false; if (const uint32_t o = body(v)) for (uint32_t k = 0; k < 16; k++) wr(o + 0x10 + 4 * k, g.straight[k]); if (g.part < 0) g.prey = 0; } }
bool in_grip(uint32_t a, uint32_t b)      /* these two bodies: Mr. Slam and the car in his bucket? */
{ for (int i = 0; i < SLOTS; i++) if (const Grip& g = s_grip[i]; g.prey && !g.gone && g.part >= 0 && (!g.heavy || (g.hung && g.part <= P_BEAT_3 && !(g.part == P_BEAT_3 && g.struck)))) if (const Special* s = special_of(i); s && s->st == S_HOLD) { const uint32_t x = rigid(s->veh), y = rigid(g.prey); if ((x == a && y == b) || (x == b && y == a)) return true; } return false; }
void lift(Game& f, uint32_t v, float d)
{
    Special* s = slam_of(v); if (!s || d <= 0) return; Grip& g = grip(*s); Pose me = engine_pose(s->veh); me.p = me.p + speed(s->veh) * d;
    const Pose to = held_at(*s, g, me, g.at + d, g.since + d, 1.1f), is = engine_pose(v); V3 u = (to.p - is.p) * (1 / d), w = spin_to(is, to) * (1 / d); if (const V3 with = speed(s->veh), r = u - with; len(r) > 280) u = with + r * (280 / len(r)); if (const float l = len(w); l > 25) w = w * (25 / l);
    if (own(v) && bot(v)) if (const uint32_t pad = rd(v + V_PAD)) { wf(pad + 0x5C, 0); wf(pad + 0x60, 0); wf(pad + 0x68, 1); }
    speeds(f, v, u, w);
}
/* One too heavy to lift hangs in the teeth until the third blow: he pulls, and gets away slowly (seen in the game 2026-12-25: a Warthog drove off after the first blow, 17 of 50). Every frame, for whoever's PC moves him. */
constexpr float HOOKED = 5, HOOK_PULL = 220, HUNG_PULL = 420, HUNG_REACH = 16, TORN = 45;      /* ft/s he gets away with while he stands where he belongs, less for every foot he has won; ft/s in a second until he goes with him, and then; so far from the teeth he is still pulled; so much slower or faster than he should be: something holds him, the two touch again */
void hooked(Game& f, uint32_t v, float d)
{
    for (int i = 0; i < SLOTS; i++) if (Grip& g = s_grip[i]; g.prey == v && g.heavy && !g.gone && g.part >= P_BEAT_1 && g.part <= P_BEAT_3 && !(g.part == P_BEAT_3 && g.struck)) if (const Special* s = special_of(i); s && s->st == S_HOLD && !s->over && alive(s->veh) && !shocked(s->veh) && rf(v + V_SHIELD) <= 0 && on_wheels(v)) {
        const Pose l = into(engine_pose(s->veh), engine_pose(v)); const float ex = std::fabs(l.x.x) * g.hull.half.x + std::fabs(l.y.x) * g.hull.half.y, ey = std::fabs(l.x.y) * g.hull.half.x + std::fabs(l.y.y) * g.hull.half.y;
        if (l.p.y < 0 || l.p.y > ey + TEETH.y + HUNG_REACH || std::fabs(l.p.x) > std::max(16.f, ex + 4) || std::fabs(l.p.z) > 10) continue; const float aside = l.p.x - lim(l.p.x, std::min(0.f, 9 - ex), std::max(0.f, ex - 9));      /* a long truck may lie off his middle: he is not dragged along his whole length */
        /* The teeth stand a foot in him. He may be a little faster than Mr. Slam, never slower where he touches: pressed on the bucket he was a brake (a Darkside from the front, 2 to 15 mph with full gas, 2027-01-01). */
        const Pose me = engine_pose(s->veh); const float gap = l.p.y - ey - TEETH.y, by = (g.hung ? HUNG_PULL : HOOK_PULL) * d; V3 y = me.y, x = me.x; y.z = x.z = 0; y = unit(y); x = unit(x);
        const V3 u = speed(v), w = speed(s->veh); const float ry = dot(u - w, y), rx = dot(u - w, x), lo = lim(-6 * gap, -20, 14), wy = lim(ry, lo, std::max(lo, lim(HOOKED - 3 * gap, -14, 20))), wx = lim(rx, lim(-HOOKED - 2 * aside, -10, 10), lim(HOOKED - 2 * aside, -10, 10));
        if (const float off = std::hypot(wy - ry, wx - rx); g.hung ? off > TORN : off < 8 && gap > -4 && gap < 5) g.hung = !g.hung;
        V3 turn = turning(v); if (g.hung) turn.z += lim(turning(s->veh).z - turn.z, -9 * d, 9 * d); else if (wy == ry && wx == rx) continue;
        speeds(f, v, u + y * lim(wy - ry, -by, by) + x * lim(wx - rx, -by, by), turn); return; }
}
void lay(Grip& g, const Pose& w, bool take)      /* his picture at this place; take: what stands there now is his body's own */
{
    const uint32_t o = body(g.prey); if (!o) return; bool ours = g.shown; for (uint32_t k = 0; ours && k < 16; k++) ours = rd(o + 0x10 + 4 * k) == g.wrote[k];      /* some classes draw through a second function: it must not take our own place for his body's */
    if (!ours && (take || !g.shown)) for (uint32_t k = 0; k < 16; k++) g.straight[k] = rd(o + 0x10 + 4 * k);
    wv(o + 0x10, w.x); wv(o + 0x20, w.y); wv(o + 0x30, w.z); wv(o + 0x40, w.p, 1); for (uint32_t k = 0; k < 16; k++) g.wrote[k] = rd(o + 0x10 + 4 * k); g.shown = true;
}
constexpr float FLY_ON = .5f;
void lift_drawn(uint32_t v)
{
    if (!s_grips) return; Special* s = slam_of(v); const bool him = s;
    if (!s) for (int i = 0; i < SLOTS; i++) if (Grip& g = s_grip[i]; g.prey == v && g.gone && g.fly >= 0 && g.fly < FLY_ON && special_of(i) && alive(v)) {      /* thrown, and driven on another PC: there he is still in the bucket for the time of the way, here he would jump back 7 ft */
        const Pose is = pose_of(v); const float t = g.fly, q = t / FLY_ON, k = q * q * (3 - 2 * q); const V3 p = g.from_.p + g.out * t - V3{ 0, 0, std::min(64 * t * t, std::max(g.from_.p.z - is.p.z, 0.f) + .5f * t) }; if (len(p - is.p) > far_off(*special_of(i))) return; lay(g, turned_by(mix(quat(g.from_), quat(is), k), p + (is.p - p) * k), true); return; }
    if (!s) { s = find(v); if (!s || s->car != SLAM || !grips(*s) || slam_of(grip(*s).prey) != s) return; } Grip& g = grip(*s); lay(g, held_at(*s, g, pose_of(s->veh), g.at, g.since, .25f), him);
}
/* ---- states ---- */
void sl_enter(Game& f, Special& s, int was)
{
    Grip& g = grip(s); const uint32_t v = s.veh;
    if (s.st < LINK_A) { if (g.prey) let_fall(f, s, "it is over"); const bool shown = g.shown; const uint32_t prey = g.prey; uint32_t keep_[16]; for (int i = 0; i < 16; i++) keep_[i] = g.straight[i]; g = Grip{}; g.part = -1; if (shown) { g.shown = true; g.gone = true; g.prey = prey; for (int i = 0; i < 16; i++) g.straight[i] = keep_[i]; } return; }
    if (s.st == S_LUNGE || s.st == S_FIST) { if (g.prey) let_fall(f, s, "a new use"); if (g.shown) unlift(g.prey); g = Grip{}; g.was = place(v); }
    if (s.st == S_LUNGE) {
        go_part(s, P_LUNGE); g.start = dot(speed(v), front(v)); sound(f, s, SLAM_START, true); sound(f, s, WIND_UP, true); slam_loop(f, s, storm_sound(SCRAPE)); if (s.loop) louder(f, s.loop, .9f, .2f); shake(f, v, .2f); rumble(f, v); return; }
    if (s.st == S_HOLD) {
        const uint32_t prey = car_of(s.target & 31u); const int n = (int)(s.target >> 5 & 3u); const bool low = s.target & HELD_LOW;
        if (g.prey != prey || g.gone || was != S_HOLD) { if (g.shown) unlift(g.prey); g.blows = 0; if (!prey) { g.prey = 0; g.gone = true; } else grab_him(f, s, prey, s.target & HELD_HEAVY); ended(f, s, 0); ended(f, s, 1);
            if (prey) { const V3 at = out_there(v, { 0, 12, 0 }); noise(f, v, CRUNCH, body(prey) + 0x40, true); noise(f, v, storm_sound(CLASHES), body(prey) + 0x40, true); noise(f, v, CLANK, body(prey) + 0x40, true); puff(f, 0x14, at, 1.6f); puff(f, 0x15, at, 1.4f); rumble(f, v); rumble(f, prey); shake(f, v, .4f); shake(f, prey, .8f); } }
        next_blow(f, s, n, low); return; }
    if (s.st == S_MISS) { go_part(s, P_MISS); ended(f, s, 0); ended(f, s, 1); slam_loop(f, s, HYDRAULICS); return; }
    if (s.st == S_FIST) { go_part(s, P_FIST); sound(f, s, WIND_UP, true); slam_loop(f, s, HYDRAULICS); if (s.loop) louder(f, s.loop, 1.4f, .3f); return; }
    if (s.st == S_ROAD) {
        if (g.part != P_FIST || g.at < PART[P_FIST].hit) go_part(s, P_FIST, PART[P_FIST].hit); g.struck = true; const V3 at = skull_place(s); const float yaw = (float)(s.target & 0xFFFu) * (6.28319f / 4096); const V3 d{ std::sin(yaw), std::cos(yaw), 0 };
        quiet(f, s); crack_starts(f, s, at, yaw); quake(f, at, { 0, 0, 1 }, d, 1, s_cracks[g.crack].c.seed ^ 0x5A5Au); flash(g, at, 1.3f);
        noise_at(f, v, storm_sound(ERUPTS), at, 1, -.5f); noise_at(f, v, CRUSH_BANG, at, 1, -.3f); noise_at(f, v, storm_sound(BLOW), at, 1, -.5f); noise_at(f, v, SHOCK, at, .9f); const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, at); s.humming = true; for (uint32_t rec : { storm_sound(SCRAPE), storm_sound(TRAIN), storm_sound(DEEP) }) noise(f, v, rec, m + 0x30, false);
        near_shake(f, at, 1.1f); rumble(f, v); hop(f, v, 11, 1.5f); return; }
    if (s.st == S_DROP) { if (g.prey) let_fall(f, s, "his driver's PC says so"); if (g.part < 0) { s.over = true; return; } ended(f, s, 0); ended(f, s, 1); }
}
bool slam_may(const Special& s, int st, uint32_t target)      /* a message says so: is it possible? */
{
    if (st == S_ROAD) return len(skull_place(s) - place(s.veh)) < 200; if (st != S_HOLD) return true; const uint32_t v = car_of(target & 31u); if (!(target & HELD_MARK) || !v || v == s.veh || !enemy(s.veh, v) || len(place(v) - place(s.veh)) > 400) return false;
    const Grip& g = grip(s); return !(s.st == S_HOLD && g.prey == v && !s.over && (int)(target >> 5 & 3u) < g.blows + (g.struck ? 1 : 0) && (int)(target >> 5 & 3u) + 2 > g.blows);      /* a blow that is over here already */
}
void slam_drops(Game& f, Special& s, const char* why) { let_fall(f, s, why); enter(f, s, S_DROP); }
/* What his driver's PC decides with somebody in the bucket. */
bool still_held(Game& f, Special& s)
{
    Grip& g = grip(s); const uint32_t v = g.prey; if (g.gone) return true; const char* why = nullptr;
    if (!v || !alive(v)) why = "there is nobody any more"; else if (g.lost > .15f) why = "he is somewhere else"; else if (rf(v + V_SHIELD) > 0 && !g.heavy) why = "his shield"; else if (shocked(s.veh)) why = "Mr. Slam is frozen"; else if (lifted(s.veh) || (s_holding && holds(s.veh))) why = "somebody has Mr. Slam"; else if (!g.heavy && g.lost <= 0 && slam_of(v) != &s) why = "another bucket has him";
    else if (g.tipped > ON_ROOF) why = "Mr. Slam lies on his roof"; else if (len(place(s.veh) - g.was) > SLAM_LOST) why = "Mr. Slam is somewhere else";
    if (!why) return true; slam_drops(f, s, why); return false;
}
void hold_drive(Game& f, Special& s, float d)      /* his driver drives; what is looked at is the lunge's speed, a leap, and a wall before the car in the bucket */
{
    const uint32_t v = s.veh; Grip& g = grip(s); V3 u = speed(v); bool new_ = false; g.tipped = up(v).z < -.2f ? g.tipped + d : 0; g.bang -= d;
    /* Where the two touch in the very tick of the catch, that contact lives on and counts once more, with the whole pull behind it: he was shot away with 75 to 260 ft/s (4 of 140 holds, 2026-12-25). Such a leap is taken back; a jump upwards is none. */
    if (const float is = std::hypot(u.x, u.y), had = std::hypot(g.had.x, g.had.y); is > had + (g.since < .3f ? 15 : 50)) { tell("player %u, Mr. Slam: %.0f ft/s at one blow from %.0f, taken back", player(v), is, had); u = g.had; new_ = true; } else g.spun = turning(v);
    if (!g.shed) { const float fast = std::hypot(u.x, u.y), to = std::max(SHED_TO, g.start); if (fast <= to) g.shed = true; else { const float k = std::max(to, fast - SHED * d) / fast; u.x *= k; u.y *= k; new_ = true; } }      /* as fast as he was before the lunge */
    if (g.prey && alive(g.prey) && (!g.heavy || g.hung)) {
        /* Three lines from before his cab to the far end of the one in the bucket, each tick, as far on as he comes in it. A slope is no wall, nor is what moves. */
        const Pose me = engine_pose(v); const bool across = g.quarter & 1; float deep = BACK_WALL + 2 * (across ? g.hull.half.x : g.hull.half.y), wide = .8f * (across ? g.hull.half.y : g.hull.half.x), knock = 0; V3 where;
        if (g.heavy) { const Pose l = into(me, engine_pose(g.prey)); deep = l.p.y + std::fabs(l.x.y) * g.hull.half.x + std::fabs(l.y.y) * g.hull.half.y; wide = .8f * (std::fabs(l.x.x) * g.hull.half.x + std::fabs(l.y.x) * g.hull.half.y); if (deep < BACK_WALL) deep = BACK_WALL; }      /* as he hangs there */
        for (float x : { 0.f, -wide, wide }) {
            const float high = BOOM_PIN.z + 1; const V3 a = outof(me, { {}, {}, {}, { 0, BOOM_PIN.y - 1, high } }).p, e = outof(me, { {}, {}, {}, { x, deep, high } }).p, way = e - a; const float l = len(way), on = l + 3 + len(u) * d; if (free_line(f, a, a + way * (on / l)) || vm_read16(f.local(0) + 0x2Au)) continue;
            V3 n = rv(f.local(0) + WALL_N); const V3 p = rv(f.local(0) + 0x40u); if (dot(n, way) > 0) n = n * -1; if (std::fabs(n.z) > .55f || !std::isfinite(dot(n, n))) continue; n.z = 0; n = unit(n); const float gap = dot(e - p, n), in = -dot(u, n), may = gap > 0 ? gap / d : -lim(-gap * 6, 0, WALL_OFF);
            if (in <= may) continue; if (in - may > knock) knock = in - std::max(may, 0.f), where = p; u = u + n * (in - may); new_ = true; }
        if (knock > 22 && g.bang <= 0) { g.bang = .5f; tell("player %u, Mr. Slam, drives the one in his bucket against a wall: %.0f ft/s are gone", player(v), knock); noise_at(f, v, CAR_HARD, where, lim(knock * .012f, .3f, 1), 0); puff(f, 0x15, where, 1.2f); rumble(f, v); rumble(f, g.prey); shake(f, v, lim(knock * .008f, .2f, .8f)); } }
    if (new_) speeds(f, v, u, g.spun); g.had = u;
}
void sl_looks(Game& f, Special& s, float d)
{
    Grip& g = grip(s); if (g.flash > 0) { lamp(f, s, g.flash_at + V3{ 0, 0, 5 }, V3{ 2.6f, 1.9f, 1.1f } * (g.flash * g.flash), 60); if ((g.flash -= d * 7) <= 0) dark(f, s, 0); }
    if (s.st == S_LUNGE && g.at > .11f && (s.spark -= d) <= 0) { s.spark = .055f; const float x = (chance() - .5f) * 9; Pose l; l.p = sl_big(x, 13.8f, -3.2f); puff(f, 0x15, outof(pose_of(s.veh), l).p, 1.3f); }
}
void sl_tick(Game& f, Special& s, float d)
{
    Grip& g = grip(s); const uint32_t v = s.veh; const V3 here = place(v); if (s.st < LINK_A || s.over || g.part < 0) { g.was = here; return; } const bool mine_ = own(v); g.since += d; g.lost = !g.gone && astray(s) ? g.lost + d : 0; if (g.fly >= 0) g.fly += d; sl_looks(f, s, d);
    if (s.st == S_LUNGE) {
        g.at = std::min(g.at + d, PART[P_LUNGE].lasts); if (!g.struck && g.at >= LUNGE_CATCH) { g.struck = true; sound(f, s, CLANK, true); noise(f, v, storm_sound(CLASHES), body(v) + 0x40, true); shake(f, v, .3f); rumble(f, v); }
        if (mine_) {
            if (shocked(v) || lifted(v) || (s_holding && holds(v))) { slam_drops(f, s, "Mr. Slam cannot"); return; }
            if (!(f.virt(v, 0x15C) & 0xFFu)) { const V3 y = front(v); V3 u = speed(v); const float l = dot(u, y), top = std::min(std::max(g.start, 0.f) + LUNGE_KICK, std::max(LUNGE_TOP, l)); if (l < top) { u = u + y * std::max(std::min(LUNGE_HARD * d, top - l), l > -2 && l < 14 ? 14 - l : 0.f); speeds(f, v, u, turning(v)); } }
            if (s.t >= LUNGE_CATCH) if (const uint32_t p = in_the_bucket(f, s)) { const bool heavy = too_heavy(p); g.quarter = quarter_of(into(pose_of(v), pose_of(p))); g.hull = hull(p); enter(f, s, S_HOLD, held_word(player(p), 0, !heavy && low_roof(f, s, g), heavy)); return; }
            if (s.t >= LUNGE_TIME) { enter(f, s, S_MISS); return; }
        } else if (s.t > LUNGE_TIME + 1.5f) { off(f, s); s.over = true; }
        g.was = here; return; }
    const Part& p = PART[g.part]; g.at += d; if ((s.wait_ -= d) <= 0 && s.st == S_HOLD && !g.gone) { s.wait_ = .13f; if (!g.struck) rumble(f, v); if (g.prey && !g.struck) rumble(f, g.prey); }
    if (s.st == S_HOLD) {
        if ((g.look -= d) <= 0 && g.prey && !g.heavy && !g.gone) {      /* the road under the blow, sixteen times a second */
            g.look = .06f; Pose l; l.p = { 0, LIP + .3f, SLAM_ROAD }; const V3 at = outof(pose_of(v), l).p; Ground q; g.want = ground(f, at + V3{ 0, 0, 3.5f }, 12, q) ? lim(q.z - at.z, -1, 4) : 0; }
        g.road += (g.want - g.road) * (1 - std::exp(-11 * d));
        if (mine_) { if (!still_held(f, s)) return; if (!g.gone) hold_drive(f, s, d); }
        if (!g.struck && p.hit >= 0 && g.at >= p.hit) { g.struck = true; strike(f, s, g.blows, false); g.blows++; quiet(f, s); if (s.st != S_HOLD) return; }
        if (!g.struck && p.let >= 0 && g.at >= p.let) { g.struck = true; fling(f, s); quiet(f, s); }
        if (g.at < p.lasts) { g.was = here; return; }
        const bool last = g.part == P_THROW || g.part == P_LOW_THROW || g.part == P_BEAT_3; if (last) { if (mine_) done(f, s); else { off(f, s); s.over = true; } return; }
        const int n = std::min(g.blows, 3); const float more = g.at - p.lasts; bool low = s.target & HELD_LOW; if (mine_ && !g.heavy) low = low_roof(f, s, g);
        const uint32_t word_ = held_word(s.target & 31u, n, low, g.heavy); if (mine_) enter(f, s, S_HOLD, word_); else { s.target = word_; next_blow(f, s, n, low); } g.at = lim(more, 0, .05f); g.was = here; return; }
    if (s.st == S_MISS) {
        if (!g.struck && g.at >= p.hit) { g.struck = true; quiet(f, s); V3 at, up_; if (under_teeth(f, s, at, up_)) { quake(f, at, up_, front(v), .35f, seed_of(s, 9)); noise_at(f, v, storm_sound(ERUPTS), at, .7f, .3f); noise_at(f, v, CLANK, at, 1, -.5f); bystanders(f, s, at, 0, MISS_DMG, MISS_REACH); } hurt_things(f, v, at, BY_REACH, T_WIND, 3 * SLAM_DMG);      /* a boss does not go into the bucket: what the three blows cost a car */ near_shake(f, at, .4f); if (mine_) { V3 y = front(v); y.z = 0; speeds(f, v, unit(y) * -KICKED_BACK + V3{ 0, 0, 7 }, turning(v) - side(v) * 1.1f); } }
        else if (mine_ && g.struck && g.at > p.hit + .2f) { V3 y = front(v); y.z = 0; y = unit(y); const V3 u = speed(v); if (const float l = dot(u, y); l < -1) speeds(f, v, u + y * std::min(-l, 95 * d), turning(v)); } }      /* and stands again after some 8 ft: a loader without gas rolled back 60 */
    if (s.st == S_FIST) {
        if (mine_ && (shocked(v) || lifted(v) || (s_holding && holds(v)))) { slam_drops(f, s, "Mr. Slam cannot"); return; }
        if ((s.spark -= d) <= 0) { s.spark = .12f; rumble(f, v); }
        if (mine_ && g.at >= p.hit) {
            V3 at, up_; if (!under_teeth(f, s, at, up_)) { tell("the fist of player %u finds no road", player(v)); done(f, s); return; } const V3 y = front(v); const uint32_t yaw = (uint32_t)(int32_t)std::lround(std::atan2(y.x, y.y) * (4096 / 6.28319f)) & 0xFFFu; skull_place(s, at); enter(f, s, S_ROAD, yaw); return; }
        if (!mine_ && g.at > p.lasts) { off(f, s); s.over = true; } g.was = here; return; }
    if (s.st == S_ROAD) { if (s.t > 1.15f && s.humming) quiet(f, s); if (s.t < 1.3f) { g.was = here; return; } }
    if (s.st == S_DROP) {      /* what has begun goes to its end, and the bucket home; nobody is hurt by it */
        if (!g.struck && p.hit >= 0 && g.at >= p.hit) { g.struck = true; V3 at, up_; if (under_teeth(f, s, at, up_) && g.part < P_BEAT_1) { quake(f, at, up_, front(v), .3f, seed_of(s, 11)); noise_at(f, v, storm_sound(ERUPTS), at, .5f, .3f); } quiet(f, s); }
        if (g.at < p.lasts) { g.was = here; return; } if (g.part <= P_UP_3 || (g.part >= P_LOW_1 && g.part <= P_LOW_3)) { go_part(s, P_HOME); return; } }
    if (g.at >= p.lasts) { if (mine_) done(f, s); else { off(f, s); s.over = true; } } g.was = here;
}
void sl_input(Game& f, Special& s, bool, bool edge, bool alt, bool)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || lifted(s.veh) || hangs(s.veh)) return; if (alt) { V3 a, b; if (!under_teeth(f, s, a, b)) { sound(f, s, FIZZLE, true); s.wait = .4f; return; } }      /* in the air there is nothing to break */
    take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? S_FIST : S_LUNGE);
}
/* Which clip of his file stands where, for the loader's joints; false: the driving pose. */
bool slam_clip(const Special& s, int& clip, float& phase)
{ const Grip& g = grip(s); if (s.car != SLAM || s.st < LINK_A || s.over || g.part < 0) return false; const Part& p = PART[g.part]; clip = p.clip; phase = ((float)p.first + lim(g.at * MOVE_RATE, 0, (float)std::lround(p.lasts * MOVE_RATE))) / (float)(p.frames - 1); return true; }
void no_slam(uint32_t v)      /* a car goes away, or a new one takes its place */
{ for (int i = 0; i < SLOTS; i++) { Grip& g = s_grip[i]; if (g.prey == v) { g.prey = 0; g.gone = true; g.shown = false; } if (s_all[i].veh == v) { if (g.shown && g.prey) unlift(g.prey); g = Grip{}; g.part = -1; } } for (auto& k : s_cracks) if (k.of == v) k.of = 0; }
int ground_kind(Game& f, V3 p)      /* the material of the level under this point: the ray's result +0xC. Looked at on Sunsprings, a picture of each: 0A road and pavement, 16 grass, 04 earth, 51 and 1A floors indoors and in the stadium. Sand has not been seen: it counts as road */
{ Ground g; if (!ground(f, p + V3{ 0, 0, 1 }, 14, g) || g.moves) return 0; const uint32_t m = vm_read16(f.local(0) + 0xCu); return m == 0x16 ? 3 : m == 0x04 ? 1 : m == 0x51 || m == 0x1A ? 4 : 0; }

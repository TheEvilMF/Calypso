// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Thumper, 932: Bass Drop and Scorcher (part of tm_newcars_special.cpp) ----
 *   Bass Drop   his hydraulics beat the road three times: the front wheels, the rear wheels, and after a breath on three wheels all four. From each blow a ring runs out over the ground. Whom it passes on his wheels it
 *               makes hop; the last one throws everybody 15 ft up and over his nose. Whoever is in the air when the ring comes by is not touched: one jumps over it.
 *   Scorcher    (alternate) four columns of fire under the wheels throw him 38 ft up, he tips over, the burner on his hood breathes fire at the car under him, and he comes down on it, belly first, in a ring of fire. The
 *               button again: he dives at once. The stick shifts the place a little.
 * WHO DECIDES. The three beats fall by the clock of the use, on every PC; the ring runs on every PC, and each works out for the cars it sees whether they stood on the ground: only the victim's own PC takes points, so a jump
 * that he sees counts. The leap: Thumper's PC flies the car (the others see it move), says where he comes down and on whom; the ring of fire then is one like the others.
 * All by seconds, nothing by pictures. What it shall be: our notes 6. */
constexpr bool THM_READY = true;      /* false: he fires his lender's special and nothing in here runs but on, draw and gone */
constexpr const char *THM_MAIN = "Bass Drop", *THM_ALT = "Scorcher";      /* the line that names a hit */
enum { THM_BASS = 0x17 /* three beats, by the time in the state */, THM_LEAP = 0x18 /* he leaps; word: his prey, or 0 */, THM_LAND = 0x19 /* he comes down; the place; word: on whom, or 0 */ };
/* Where his parts are, feet on the car (a tool of ours): the middle of the wheels as he stands, the mouth of the burner on his hood. */
constexpr V3 THM_WHEEL[4] = { { -2.944f, 5.412f, -2.394f }, { 2.944f, 5.412f, -2.394f }, { -2.905f, -5.412f, -2.394f }, { 2.905f, -5.412f, -2.394f } }, THM_BURNER{ 0, 7.2f, .12f };
constexpr float THM_TYRE = 1.105f, THM_FALLS = 185 /* ft/s in a second, a car in the air (measured) */;
/* The rings: the three beats, and the fire where he lands. They hurt to `reach` (from its middle to theirs), fully to 60 % of it, half at its edge; the fire everywhere the same. */
struct ThmRing { float at, reach, runs /* ft/s */, points, high /* so high they fly */, push, width, stands; V3 rgb; };
constexpr ThmRing THM_RING[4] = { { .55f, 60, 150, 15, 1.4f, 5, 5, .7f, { 1.7f, .35f, 1.05f } }, { 1.10f, 80, 165, 19 /* below 20: a hit of 20 breaks the charged waves of Crimson Fury, Kamikaze and Axel and fells Twister */, 2.6f, 8, 6.5f, 1.1f, { 1.9f, .85f, .55f } }, { 1.95f, 110, 190, 36, 15, 14, 10, 3, { 3.2f, .75f, 1.65f } }, { 0, 22, 95, 20, 5, 22, 6, 3, { 2.6f, 1.1f, .3f } } };
constexpr float THM_MAIN_TIME = 2.6f, THM_QUIET = 1.24f /* the breath begins */, THM_ROLLS = 58.7f /* 40 mph: above it the last beat is weaker */, THM_OVER_IT = 3.4f /* so high over the ground the ring goes through under a car */,
                THM_WAKES = 26 /* ft/s: less does not lift a car that stands off its wheels (measured: 24) */, THM_JUMPS = .35f, THM_HIGH = 38, THM_NEAR = 15, THM_FAR = 150, THM_NOBODY = 90, THM_ON_HIM = 40 /* and the 20 of the fire on top */, THM_NOSE = 38 /* degrees down */, THM_DIVES = 150, THM_LAND_TIME = .95f, THM_GLOWS = 1.5f /* so long the cracks behind a front glow */, THM_STEERS = 34 /* ft/s the place moves under the stick */;
struct ThmView { V3 look, stand; float over, in; };      /* to the title's own two points on the car (right, ahead, up), feet; so high over the ground his eye stays at least; so fast it is there */
constexpr ThmView THM_VIEW_BASS = { { 0, 4, 1 }, { 0, -15, 9 }, 16, .4f } /* the slabs of the last beat stand 3 to 4 ft high */, THM_VIEW_LEAP = { { 6, 24, -6 }, { 14, -11, 8 }, 13, .35f };      /* the leap: from beside him, so that the place where he comes down is not behind his own boot */

struct Thm {      /* what one of them has going */
    uint32_t v; int said;                                             /* which of the two hits now, 0 or 1 */
    float clock = -1; int beat; bool still;                           /* the use of the bass: since it began, below 0: none; how many beats have fallen; the breath has begun */
    float flash; V3 flash_at, flash_rgb, ground, up_; uint32_t bass;               /* the light of a beat; the noise that winds up */
    bool up, dived, tips; float air, high, wheels, burner, age, stuck; V3 to, was;      /* the leap: he is off the ground, ..; since then; so high it goes; how the columns and the burner burn, 0..1; where he comes down, on the ground */
    uint32_t prey; int bounce; float lean;             /* lean: how far he stands on three wheels, 0..1 */
    bool jets; float beside, lifts, over; V3 look, stand, under, slope; double till; uint32_t on; } s_thm[SLOTS];      /* the renderer has his columns and his burner; the view of who drives him: 1 from the right side, -1 from the left, so much higher because of the ground now, the ground it asks; till: no ram of his counts, by now(); on: whom he has come down on */
struct ThmWave { uint32_t of, had /* players it has met, by bit */, seed; int kind, dust; V3 at, up; float age, was, front, k; } s_thm_waves[32];      /* eight at once: three each, and the fire */
struct ThmFlip { uint32_t v; float t, air; Pose from; } s_thm_flips[32];      /* whom the last beat has thrown: he goes once over his nose and comes down on his wheels, by player */
bool s_thm_jets;
V3 thm_mouth(int k) { return k < 4 ? THM_WHEEL[k] - V3{ 0, 0, .9f } : k == 4 ? THM_BURNER : V3{ 0, 0, THM_WHEEL[0].z - .9f }; }      /* where jet k begins: a wheel, the burner, 5: one broad column for all four wheels */
Thm& thm_of(const Special& s) { Thm& q = s_thm[slot_of(s)]; if (q.v != s.veh) { q = Thm{}; q.v = s.veh; } return q; }

/* The title's shake of a view (0x75290) gives its last offset back into the next picture, times strength x .8 x seconds left / 2, and turned by the camera: from a strength of 1.25 on it GROWS with every picture until .3 s have gone. On the PS3 that
 * were 10 pictures (at most 8 degrees), at 120 a second it is 40, at 240 80: the view went round by 60 to 180 degrees and under the road (measured with the title's own camera). So the hardest blows ask for what the frame rate bears:
 * at most 7 degrees at 30 to 240 pictures a second, whichever way he stands. The title's own great hits ask for 1. */
void jolt(Game& f, uint32_t v, float how) { shake(f, v, std::fmin(how, lim(.48f + 50 * dt(), .6f, 1))); }
void near_jolt(Game& f, V3 at, float how, float reach) { each_car([&](uint32_t v) { if (!person(v)) return; const float l = len(place(v) - at); if (l < reach) { jolt(f, v, how * (1 - l / reach)); if (l < .6f * reach) rumble(f, v); } }); }      /* near_shake with it */

bool thm_has(int st) { return st >= THM_BASS && st <= THM_LAND; }
bool thm_placed(int st) { return st == THM_LAND; }      /* skull_place(s, p) before enter(); the others read skull_place(s) */
uint32_t thm_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(THUMPER, thm_of(s).said) : 0; }
/* Points: only by this, on every PC the same moment: a hit that the owner's PC has said, or a ring, that each PC works out (the victim's own one counts). */
void thm_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) thm_of(*s).said = what; five_words(THUMPER, THM_MAIN, THM_ALT); hurt(f, from, v, T_WIND, points, at); }
uint32_t thm_aim(Game& f, const Special& s, bool alt, bool) { return alt ? nearest(f, s.veh, THM_FAR, .5f) : 0; }
/* Nobody in sight, but he leaps 38 ft high: whoever hides ahead behind a wall that he can clear is his prey, too. Asked for only as he fires, so no mark shows a man behind a house. */
uint32_t thm_over_wall(Game& f, uint32_t v)
{
    const V3 p = place(v), y = front(v), top = p + V3{ 0, 0, 27 }; if (!free_line(f, p + V3{ 0, 0, 5 }, top)) return 0; uint32_t best = 0; float least = 115;
    each_car([&](uint32_t e) { if (!enemy(v, e)) return; const V3 q = place(e) - p; const float l = len(q); if (l < least && l > 16 && dot(q, y) > .6f * l && std::fabs(q.z) < 20 && free_line(f, top, place(e) + V3{ 0, 0, 5 })) least = l, best = e; }); return best;
}
bool thm_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so */
{
    const uint32_t v = target ? object(f, target) : 0; if (target && !(v && v != s.veh)) return false;
    return st == THM_LEAP ? !v || len(place(v) - place(s.veh)) < 2 * THM_FAR : st != THM_LAND || len(skull_place(s) - place(s.veh)) < 200;
}
bool thm_stands(Game& f, uint32_t v, float* z = nullptr) { Ground g; if (!ground(f, place(v), 12, g)) return false; if (z) *z = g.z; return lowest(pose_of(v), hull(v)) - g.z < THM_OVER_IT; }

/* ---- the rings ---- */
void thm_ring(Special& s, int kind, V3 at, V3 up_, float k, uint32_t had = 0)
{
    ThmWave* w = &s_thm_waves[0]; for (auto& q : s_thm_waves) if (!q.of) { w = &q; break; } else if (q.age > w->age) w = &q;
    *w = ThmWave{}; w->of = s.veh; w->kind = kind; w->at = at; w->up = up_; w->k = k; w->had = had; w->seed = seed_of(s, 17 + kind);
}
void thm_passed(Game& f, ThmWave& w, uint32_t v, float l)      /* it goes by under his wheels */
{
    const ThmRing& r = THM_RING[w.kind]; const float edge = w.kind == 3 ? 0 : lim((l / r.reach - .6f) / .4f, 0, 1), k = (w.kind == 2 ? w.k : 1) * (1 - .5f * edge); thm_hurt(f, w.of, v, w.kind == 3, r.points * k, w.at);
    if (rf(v + V_SHIELD) > 0) { tell("the ring %d of player %u does nothing to player %u: his shield", w.kind, player(w.of), player(v)); return; }
    if (w.kind == 3) burn(f, v, w.of, 0); rumble(f, v); jolt(f, v, w.kind == 2 ? 1.2f : w.kind == 1 ? .6f : .4f); noise(f, w.of, w.kind == 2 ? CAR_HARD : CRUNCH, body(v) + 0x40, true); if (w.kind >= 2) noise(f, w.of, storm_sound(CLASHES), body(v) + 0x40, true); if (hangs(v)) return;
    const bool heavy = too_heavy(v); const float high = r.high * k * (rd(v + V_TYPE) == 909 ? .12f : heavy ? .4f : 1.f), rise = std::max(std::sqrt(2 * THM_FALLS * high), rd(v + V_TYPE) == 909 ? 0.f : THM_WAKES), air = 2 * rise / THM_FALLS, odd = dice(w.seed, (int)player(v)) - .5f; const V3 u = speed(v), out = unit(flat(place(v) - w.at)) * (r.push * k);
    const V3 spin = w.kind == 2 ? side(v) * (heavy ? -.5f : -6.28319f / air) : side(v) * (w.kind == 3 ? odd * 2 : dot(place(v) - w.at, front(v)) > 0 ? -2.2f : 2.2f) + front(v) * (odd * 1.5f);      /* the last beat: once over his nose while he is in the air. The others: the end that it meets first comes up */
    move(f, v, V3{ u.x * .85f, u.y * .85f, 0 } + out + V3{ 0, 0, rise }, w.kind == 2 ? spin : turning(v) * .5f + spin);
    if (w.kind == 2 && !heavy && on_wheels(v)) s_thm_flips[player(v) & 31u] = { v, 0, air, pose_of(v) };
    puff(f, 0x51, place(v) - V3{ 0, 0, 3 }, w.kind == 2 ? 1.f : .5f); tell("the ring %d of player %u meets player %u: %.0f ft away, %.1f ft up", w.kind, player(w.of), player(v), l, high);
}
/* The air and the program's own damping would leave him on his roof (117 of 360 degrees, measured): his body gets the turn that it needs in every frame, on every PC. */
void thm_flip(Game& f, ThmFlip& q, float d)
{
    const uint32_t v = q.v; q.t += d; if (!alive(v) || hangs(v) || q.t > q.air + .1f || (q.t > .3f && thm_stands(f, v))) { q = ThmFlip{}; return; } if (d <= 0) return;
    const float a = 6.28319f * lim((q.t + d) / q.air, 0, 1), c = std::cos(a), i = std::sin(a); Pose to = q.from; to.y = q.from.y * c - q.from.z * i; to.z = q.from.z * c + q.from.y * i; V3 spin = spin_to(engine_pose(v), to) * (1 / d); if (const float l = len(spin); l > 15) spin = spin * (15 / l); move(f, v, speed(v), spin);
}
void thm_runs(Game& f, ThmWave& w, float d)      /* one of them, one frame on */
{
    const ThmRing& r = THM_RING[w.kind]; w.was = w.front; w.age += d; w.front = std::min(r.reach + 12, r.runs * w.age); if (!find(w.of) || w.age > (r.reach + 12) / r.runs + THM_GLOWS) { w = ThmWave{}; return; }
    if (w.was < r.reach + 12) each_car([&](uint32_t v) {
        const uint32_t bit = 1u << (player(v) & 31u); if (w.had & bit || copter(v) || !enemy(w.of, v)) return; const V3 q = place(v) - w.at; const float l = std::hypot(q.x, q.y); if (l > r.reach + longer(v, unit(flat(q))) || l - 4.5f > w.front) return; if (l + 9.5f < w.was) { w.had |= bit; tell("the ring %d of player %u has gone through under player %u", w.kind, player(w.of), player(v)); return; }
        float z; if (!thm_stands(f, v, &z)) return; w.had |= bit; if (std::fabs(z - w.at.z) > 7 + .45f * l) return;      /* on a roof, in a pit */
        if (!free_line(f, w.at + V3{ 0, 0, 5 }, place(v) + V3{ 0, 0, 2.5f }) && !free_line(f, w.at + V3{ 0, 0, 10 }, place(v) + V3{ 0, 0, 5.5f })) { tell("the ring %d of player %u: a wall before player %u", w.kind, player(w.of), player(v)); return; }
        thm_passed(f, w, v, l); });
    if (s_five_seen) return;      /* as long as the renderer has no rings: the program's dust, on circles 20 ft apart */
    for (float at; (at = 14 + 20 * (float)w.dust) <= std::min(w.front, r.reach); w.dust++) {
        const int n = std::min(18, 5 + 4 * w.dust); const float turned = 6.28319f * dice(w.seed, w.dust), big = (w.kind == 2 ? .95f : w.kind == 1 ? .7f : .55f) * (1 - .3f * at / r.reach);
        for (int i = 0; i < n; i++) { const float a = turned + 6.28319f * (float)i / (float)n; V3 p = w.at + V3{ std::cos(a), std::sin(a), 0 } * at; Ground g; if (!ground(f, p, 12, g) || std::fabs(g.z - w.at.z) > 4 + .45f * at) continue; p.z = g.z + .3f; puff(f, w.kind == 3 ? 0x2C : i % 3 ? 0x51 : 0x52, p, big); if (w.kind < 3 && i % 3 == 0) puff(f, SPARKS, p + V3{ 0, 0, .6f }, .9f); } }
}

/* ---- the bass ---- */
void thm_beat(Game& f, Special& s, Thm& q, int n)
{
    const uint32_t v = s.veh; Ground g; const V3 p = out_there(v, { 0, n == 0 ? 5.4f : n == 1 ? -5.4f : 0, 0 }); if (!ground(f, p, 12, g) || lowest(pose_of(v), hull(v)) - g.z > 7) { tell("beat %d of player %u: he is in the air", n + 1, player(v)); return; }
    const V3 at{ p.x, p.y, g.z }; V3 up_; hill_at(f, at, 9, up_); const V3 u = speed(v); const float fast = std::hypot(u.x, u.y), k = n == 2 ? 1 - .5f * lim((fast - THM_ROLLS) / 40, 0, 1) : 1; const ThmRing& r = THM_RING[n];
    thm_ring(s, n, at, up_, k); quake(f, at, up_, unit(flat(front(v))), (n == 0 ? .32f : n == 1 ? .45f : 1.f) * k, seed_of(s, 5 + n));
    bang(f, v, A_THUMP, at, n == 0 ? 1.1f : n == 1 ? 1.4f : 2, n == 0 ? -.7f : -1); bang(f, v, A_SLAB, at, n == 0 ? .6f : n == 1 ? .9f : 1.8f, -.6f - .2f * (float)n); if (n) bang(f, v, storm_sound(BLOW), at, .7f + .5f * (float)n, -.9f); if (n == 2) { bang(f, v, A_BOMB, at, 1.3f, -1); bang(f, v, A_AXEL, at, 1.2f, -1); }
    near_jolt(f, at, n == 0 ? .45f : n == 1 ? .7f : 1.5f, r.reach * 1.6f); rumble(f, v);
    for (int i = 0; i < 4; i++) if (n == 2 || (i < 2) == (n == 0)) { const V3 w = out_there(v, THM_WHEEL[i] - V3{ 0, 0, 1 }); puff(f, SPARKS, w, n == 2 ? 1.6f : 1); puff(f, 0x51, w, n == 2 ? .9f : .5f); if (n == 2) puff(f, 0x15, w, 1.2f); }
    hurt_things(f, v, at, r.reach, T_WIND, r.points * k, .3f); q.flash = 1; q.flash_at = at + V3{ 0, 0, 2.5f }; q.flash_rgb = r.rgb * (n == 2 ? 1.5f : 1.f);
    tell("beat %d of player %u at %.0f %.0f %.0f, %.0f ft/s, x %.2f", n + 1, player(v), at.x, at.y, at.z, fast, k);
}
void thm_bass(Game& f, Special& s, Thm& q, float d)
{
    const uint32_t v = s.veh; if (Ground g; ground(f, place(v), 12, g)) { q.ground = { place(v).x, place(v).y, g.z }; if (q.clock <= 0 || len(q.up_) < .5f) hill_at(f, q.ground, 7, q.up_); }
    const float was = q.clock; q.clock += d; const float t = q.clock; const auto now_ = [&](float at) { return was < at && t >= at; }; const bool stands = own(v) && !hangs(v) && thm_stands(f, v);
    if (own(v) && q.beat < 3 && shocked(v)) { q.clock = -1; q.lean = 0; if (s.st == THM_BASS && !s.over) done(f, s, IDLE); return; }      /* frozen: his hydraulics stand still. IDLE and not PAUSE: so the others end it, too */
    if (stands) {      /* his own springs: down, then one end after the other leaves the road, and all four. Each hop ends where its beat falls */
        /* measured: a car that stands keeps standing below 24 ft/s; 27 with 3.5 rad/s lifts one end by 18 degrees for .48 s, 38 all four for .47 s */
        if (now_(.07f)) hop(f, v, 27, 3.5f); if (now_(.62f)) hop(f, v, 27, -3.5f); if (now_(1.48f)) hop(f, v, 38, 0); }
    if (now_(.07f) || now_(.62f) || now_(1.48f)) noise(f, v, CLANK, body(v) + 0x40, true);
    while (q.beat < 3 && t >= THM_RING[q.beat].at) thm_beat(f, s, q, q.beat++);
    q.lean = smooth((t - 1.13f) / .13f) * (1 - smooth((t - 1.48f) / .2f));
    /* what winds up, and stops */
    if (!q.still) { upright(PLACE + 0x40u * slot_of(s), place(v)); const float w = t < .55f ? t / .55f : .5f + .5f * (t - .55f) / .55f; loop_set(f, q.bass, storm_sound(DEEP), .4f + 1.4f * w, -1 + .9f * w); if (s.loop) louder(f, s.loop, 1.3f, .5f * w); }
    if (!q.still && t >= THM_QUIET) { q.still = true; quiet(f, s); q.bass = 0; }
    const float beats = std::exp(-7 * std::fabs(t - THM_RING[0].at)) + std::exp(-7 * std::fabs(t - THM_RING[1].at)), low = t < THM_RING[2].at ? .35f + .65f * lim(t / .5f, 0, 1) + beats : 0;      /* the pink light under him */
    q.flash = std::max(q.flash - d * 4.5f, 0.f); if (q.flash > 0) lamp(f, s, q.flash_at + V3{ 0, 0, 1 + 3 * (1 - q.flash) }, q.flash_rgb * (2 * q.flash * q.flash), 75, 1); else dark(f, s, 1);
    if (low > 0) lamp(f, s, out_there(v, { 0, 0, -.8f }), V3{ 5.5f, .7f, 3.6f } * (low * (.86f + .14f * std::sin(t * 60))), 34, 0); else dark(f, s, 0);
    if (t < THM_MAIN_TIME) return; q.clock = -1; q.lean = 0; if (s.st == THM_BASS && !s.over) done(f, s); else { dark(f, s, 0); dark(f, s, 1); }
}

/* ---- the leap ---- */
V3 thm_blows(uint32_t v, const Thm& q, V3 mouth)      /* which way the burner blows: ahead; in the air at the place where he will come down, and never through his own hood */
{ const V3 y = front(v); if (!q.up || !q.tips) return y; const V3 r = unit(q.to + V3{ 0, 0, 2 } - mouth); return unit(r + y * (dot(r, y) < .3f ? .3f - dot(r, y) : 0.f)); }
bool thm_good(Game& f, V3 p, V3& at) { Ground g; if (!ground(f, p, 70, g) || g.up < .5f || deadly(f, V3{ p.x, p.y, g.z + 2 })) return false; at = { p.x, p.y, g.z }; return true; }      /* one can come down there */
float thm_left(float z, float vz) { const float q = vz * vz + 2 * THM_FALLS * z; return q > 0 ? std::max((vz + std::sqrt(q)) / THM_FALLS, .02f) : .02f; }      /* seconds until he is `z` ft lower */
/* Off the road: how high there is room, and to where the way through the air is free. */
void thm_leaps(Game& f, Special& s, Thm& q)
{
    const uint32_t v = s.veh, e = object(f, s.target); const V3 p = place(v); Ground g; const float z = ground(f, p, 14, g) ? g.z : p.z - 3.5f; const V3 from{ p.x, p.y, z }; V3 y = unit(flat(front(v))), to = from; q.up = true; q.dived = q.tips = false; q.air = q.stuck = 0; q.bounce = 0; q.was = p; q.prey = e;
    const float over = roof_over(f, from); q.high = over > 0 ? lim(over - 10, 3, THM_HIGH) : THM_HIGH; float rise = std::sqrt(2 * THM_FALLS * q.high), T = 2 * rise / THM_FALLS;
    const bool there = e && alive(e) && thm_good(f, place(e) + flat(speed(e)) * T, to); if (!there) to = from + y * (e && alive(e) ? std::min(len(flat(place(e) - p)), THM_NOBODY) : THM_NOBODY);
    for (int i = 0; i < 6; i++) {      /* a house, a ceiling in the way: shorter, and at last straight up */
        const V3 b = i < 5 ? to + (from - to) * (.2f * (float)i) : from; V3 at; if (!thm_good(f, V3{ b.x, b.y, i ? std::max(from.z, to.z) + 4 : to.z + 2 }, at)) continue; if (V3 more_; !there && i < 5 && (!thm_good(f, at + y * 18 + V3{ 0, 0, 3 }, more_) || more_.z < at.z - 18)) continue;      /* not to the edge of a pit */ const float o = roof_over(f, at), high = o > 0 ? lim(o - 10, 3, q.high) : q.high; T = 2 * std::sqrt(2 * THM_FALLS * high) / THM_FALLS;
        bool free_ = true; V3 a = from + V3{ 0, 0, 4 }; for (int k = 1; k <= 8 && free_; k++) { const float t = (float)k / 8; const V3 c = from + (at - from) * t + V3{ 0, 0, 4 + 4 * high * t * (1 - t) }; free_ = free_line(f, a, c) || vm_read16(f.local(0) + 0x2Au); a = c; }
        to = at; q.high = high; if (free_) break; }
    rise = std::sqrt(2 * THM_FALLS * std::max(q.high, to.z - z + 6)); q.to = to; T = thm_left(z - to.z, rise); const V3 go = flat(to - p) * (1 / T);
    if (own(v) || thm_stands(f, v)) speeds(f, v, V3{ go.x, go.y, rise }, side(v) * .5f);      /* a copy that hears of it late is in the air already */
    if (person(v)) { const auto side_ = [&](float x) { const V3 a = p + V3{ 0, 0, 5 }, b = a + unit(flat(side(v))) * (14 * x) - y * 30 + V3{ 0, 0, 12 }; return free_line(f, a, b); }; q.beside = side_(1) || !side_(-1) ? 1.f : -1.f; }      /* a house on the right: he is seen from the left */
    for (int i = 0; i < 4; i++) { const V3 w = out_there(v, THM_WHEEL[i] - V3{ 0, 0, 1 }); puff(f, 0x14, w, 1.6f); puff(f, 0x2C, w, 1.1f); puff(f, 0x51, w, .9f); puff(f, SPARKS, w, 1.2f); }
    puff(f, 0x12, from + V3{ 0, 0, 1 }, 1.6f); bang(f, v, IGNITE, from, 1.4f, -.5f); bang(f, v, A_LIT, from, 1.3f, -.8f); bang(f, v, A_THUMP, from, 1, -.6f); sound(f, s, JET); near_jolt(f, from, std::fmin(.6f, .36f + 34 * dt()) /* the view of the leap stands close to him */, 90); rumble(f, v); rumble(f, v);
    tell("player %u leaps: %.0f ft high%s, to %.0f %.0f %.0f, %.0f ft away, on %d", player(v), q.high, over > 0 ? " under a roof" : "", to.x, to.y, to.z, len(flat(to - p)), e ? (int)player(e) : -1);
}
/* On the roof of a high car he is more than 9 ft over the road (thm_flies), and more than 10 ft from its middle or 13 over it (thm_under): until 12-30 he came down on Dark Tooth (17 ft) and nothing happened. So a high car is asked for with its own roof
 * (hard: on that he stands) and its own length; all lower ones as before. */
constexpr float THM_TALL = 8.5f /* ft over the road: on a roof that high the 9 of thm_flies are not enough any more. A car's place is 3.5 over the road */;
float thm_top(uint32_t c) { const Hull k = hard(c); return k.mid.z + k.half.z; }
bool thm_tall(uint32_t c) { return thm_top(c) + 3.5f > THM_TALL; }
float thm_roof(uint32_t v, uint32_t c, float low) { return low > place(c).z - 4 && over_him(v, c) ? low - place(c).z - thm_top(c) : 99; }      /* so high his lowest point is over that roof; 99: he is not over it */
uint32_t thm_under(const Special& s, V3 at, float reach)      /* the enemy he comes down on */
{ const float low = lowest(pose_of(s.veh), hull(s.veh)); uint32_t tall = 0; each_car([&](uint32_t v) { if (enemy(s.veh, v) && thm_tall(v) && thm_roof(s.veh, v, low) < 4) tall = v; }); if (tall) return tall;      /* on his wheels he stands 2 ft over the roof */ uint32_t best = 0; float least = reach; each_car([&](uint32_t v) { if (!enemy(s.veh, v)) return; const V3 r = place(v) - at; const float l = std::hypot(r.x, r.y); if (std::fabs(r.z) < 13 && l < least) least = l, best = v; }); return best; }
void thm_lands(Game& f, Special& s, V3 at, uint32_t on)      /* his own PC */
{
    const uint32_t v = s.veh; Ground g; if (ground(f, at, 14, g)) at.z = g.z; skull_place(s, at); const V3 u = speed(v); speeds(f, v, V3{ u.x * .15f, u.y * .15f, on ? 30.f : 24.f }, turning(v) * .2f); tell("player %u comes down at %.0f %.0f %.0f after %.2f s, on %d", player(v), at.x, at.y, at.z, thm_of(s).air, on ? (int)player(on) : -1);
    enter(f, s, THM_LAND, handle(f, on));
}
void thm_flies(Game& f, Special& s, Thm& q, float d)      /* his own PC has him in the air */
{
    const uint32_t v = s.veh; const V3 p = place(v), u = speed(v); if (len(p - q.was) > 60) { tell("player %u: the program has put him somewhere else", player(v)); done(f, s, IDLE); return; } const float moved = len(p - q.was) / std::max(d, .001f); q.was = p;
    const Hull h = hull(v); const float low = lowest(pose_of(v), h); Ground g; const bool under = ground(f, V3{ p.x, p.y, p.z }, 60, g); const float gap = under ? low - g.z : 60, left = thm_left(std::max(p.z - 3 - q.to.z, 0.f), u.z); const uint32_t pad = rd(v + V_PAD);
    if (q.air > .2f && (u.z < 0 || q.tips)) {      /* on somebody, on the ground, or something has caught him */
        uint32_t on = 0; if (gap < 9 || !under) { const float ahead_ = -u.z * d + 1.2f; each_car([&](uint32_t c) { if (c == v || !alive(c) || thm_tall(c)) return; const Pose l = into(pose_of(v), pose_of(c)); const Hull k = hull(c); const float top = place(c).z + k.mid.z + k.half.z; if (std::fabs(l.p.x) < h.half.x + k.half.x && std::fabs(l.p.y) < h.half.y + k.half.y - 3 && low - top < ahead_ && low > place(c).z - 4) on = c; }); }
        if (!on) each_car([&](uint32_t c) { if (c != v && alive(c) && thm_tall(c) && thm_roof(v, c, low) < -u.z * d + 1.2f) on = c; });      /* on a high roof, however far over the road */
        q.stuck = moved < 6 ? q.stuck + d : 0; const bool wheels = !(f.virt(v, 0x15C) & 0xFFu); if (on || gap < .7f + 1.2f * std::max(6 - u.z, 0.f) * d || wheels || q.stuck > .1f) { const uint32_t e = on && enemy(v, on) ? on : thm_under(s, p, 10.5f); thm_lands(f, s, e ? place(e) : p, e); return; } }
    if (q.air > 3.5f) { done(f, s, IDLE); return; }
    if (!q.tips && (u.z < 18 || q.dived)) { q.tips = true; sound(f, s, IGNITE); sound(f, s, JET); }      /* the top of it: from here on the place stands, only the stick moves it */
    V3 to = q.to; if (!q.tips && q.prey && alive(q.prey)) { V3 a; if (thm_good(f, place(q.prey) + flat(speed(q.prey)) * left, a)) { const V3 r = a - to; const float l = len(r), most = 90 * d; to = l > most ? to + r * (most / l) : a; } }
    if (person(v) && pad) { V3 x = flat(side(v)); const float stick = rf(pad + 0xC0); if (std::fabs(stick) > .15f) to = to + unit(x) * (lim(stick, -1, 1) * THM_STEERS * d); }
    if (V3 a; thm_good(f, V3{ to.x, to.y, to.z + 6 }, a)) q.to = a;
    V3 go = flat(q.to - p) * (1 / std::max(left, .06f)); if (const float l = len(go); l > 170) go = go * (170 / l); if (left < .09f) go = flat(u);
    V3 y = flat(q.to - p); y = len(y) > 14 ? unit(y) : unit(flat(front(v))); if (dot(y, unit(flat(front(v)))) < .2f) y = unit(flat(front(v)));
    const float down = (q.tips && left > .2f ? -THM_NOSE : q.tips ? 0.f : 9.f) * .0174533f; Pose want; const V3 z{ 0, 0, 1 }; want.y = y * std::cos(down) + z * std::sin(down); want.z = z * std::cos(down) - y * std::sin(down); want.x = cross(want.y, want.z);
    V3 spin = spin_to(pose_of(v), want) * 9; if (const float l = len(spin); l > 7) spin = spin * (7 / l); speeds(f, v, V3{ go.x, go.y, q.dived && u.z > -THM_DIVES ? -THM_DIVES : u.z }, spin);
}
void thm_leap(Game& f, Special& s, Thm& q, float d)
{
    const uint32_t v = s.veh; const bool mine_ = own(v); q.age += d;
    if (!q.up) {
        q.burner = lim(s.t / THM_JUMPS, 0, 1) * .75f; if (mine_ && (shocked(v) || hangs(v))) { done(f, s, IDLE); return; } if (mine_ && s.t - d < .05f && s.t >= .05f && thm_stands(f, v)) speeds(f, v, speed(v) - V3{ 0, 0, 10 }, turning(v));
        if (s.t >= THM_JUMPS) thm_leaps(f, s, q); }
    else {
        q.air += d; if (!mine_ && !q.tips && q.air > .2f && speed(v).z < 18) { q.tips = true; sound(f, s, IGNITE); sound(f, s, JET); } if (mine_) { thm_flies(f, s, q, d); if (s.st != THM_LEAP) return; }
        q.wheels = q.tips ? std::max(q.wheels - d * 9, 0.f) : 1; q.burner = q.tips ? std::min(q.burner + d * 7, 1.f) : std::max(q.burner - d * 4, .35f);
        const V3 mouth = out_there(v, THM_BURNER), fire = q.wheels > .1f ? out_there(v, { 0, 0, -5 }) : mouth + thm_blows(v, q, mouth) * 9; lamp(f, s, fire, V3{ 3.4f, 1.5f, .45f } * (std::max(q.wheels, q.burner) * (.88f + .12f * std::sin(q.age * 53))), 70, 0);
        lamp(f, s, place(v) - unit(flat(front(v))) * 11 + V3{ 0, 0, 8 }, V3{ 2.6f, 1.2f, .42f } * (.55f + .45f * q.burner), 30, 1);      /* the fire is before him: without this his own driver sees a black boot against it */
        if (!(s_bone && q.jets) && (s.spark -= d) <= 0) { s.spark = .06f; if (q.wheels > .1f) for (int i = 0; i < 4; i++) puff(f, 0x2C, out_there(v, THM_WHEEL[i] - V3{ 0, 0, 2 }), .8f); if (q.tips) for (int i = 0; i < 3; i++) puff(f, 0x2C, mouth + thm_blows(v, q, mouth) * (3 + 6 * (float)i), .7f + .3f * (float)i); }
        if (!mine_ && s.t > 4.5f) { off(f, s); s.over = true; } }
}
void thm_landed(Game& f, Special& s, Thm& q)      /* on every PC, when his own says so */
{
    const uint32_t v = s.veh; V3 at = skull_place(s), up_; Ground g; if (ground(f, at, 6, g)) at.z = g.z; hill_at(f, at, 9, up_); uint32_t on = object(f, s.target); if (on && (!enemy(v, on) || len(place(on) - at) > 60)) on = 0;
    dark(f, s, 1); q.up = false; q.bounce = 0; q.wheels = 0; q.till = now() + THM_LAND_TIME; q.on = on; q.flash = 1; q.flash_at = at + V3{ 0, 0, 4 }; q.flash_rgb = { 3.4f, 1.6f, .5f }; const uint32_t seed = seed_of(s, 40);
    thm_ring(s, 3, at, up_, 1, on ? 1u << (player(on) & 31u) : 0u); quake(f, at, up_, unit(flat(front(v))), 1, seed);
    rsx_hit& b = room_for(s_hits, s_nhits); a3(b.at, at); a3(b.up, up_); b.strength = 1; b.which = 0; b.seed = seed;
    if (on) {
        thm_hurt(f, v, on, 1, THM_ON_HIM + THM_RING[3].points, at); rumble(f, on); jolt(f, on, 1.4f); noise(f, v, CAR_HARD, body(on) + 0x40, true); noise(f, v, storm_sound(CLASHES), body(on) + 0x40, true); puff(f, 0x7E, place(on) + V3{ 0, 0, 1.5f }, 1.4f);
        if (rf(on + V_SHIELD) <= 0) { burn(f, on, v, 0); if (!hangs(on)) { const V3 u = speed(on); move(f, on, V3{ u.x * .35f, u.y * .35f, -14 }, turning(on) * .3f + side(on) * ((dice(seed, 3) - .5f) * 2)); } } }
    hurt_things(f, v, at, THM_RING[3].reach, T_WIND, on ? THM_RING[3].points : THM_ON_HIM, 1);
    for (int i = 0; i < 6; i++) { const float a = 1.0472f * (float)i + 6.28319f * dice(seed, 9); const V3 p = at + V3{ std::cos(a) * 6, std::sin(a) * 6, 1 }; puff(f, SPARKS, p, 1.8f); puff(f, i & 1 ? 0x14 : 0x2C, p, 1.4f); } puff(f, 0x15, at + V3{ 0, 0, 2 }, 2); puff(f, 0x12, at + V3{ 0, 0, 2 }, 1.8f);
    bang(f, v, A_SLAB, at, 1.8f, -.8f); bang(f, v, CRUSH_BANG, at, 1.6f, -.5f); bang(f, v, A_THUMP, at, 1.4f, -.8f); bang(f, v, A_BOMB, at, 1.1f, -.6f); near_jolt(f, at, 1.4f, 130); rumble(f, v); rumble(f, v);
}
void thm_land(Game& f, Special& s, Thm& q, float d)      /* he bounces twice on his hydraulics */
{
    const uint32_t v = s.veh; q.burner = std::max(q.burner - d * 3, 0.f); q.flash = std::max(q.flash - d * 2.6f, 0.f); if (q.flash > 0) lamp(f, s, q.flash_at + V3{ 0, 0, 3 * (1 - q.flash) }, q.flash_rgb * (1.8f * q.flash * q.flash), 85, 0); else dark(f, s, 0);
    if (q.bounce < 2 && s.t >= (q.bounce ? .62f : .3f) && thm_stands(f, v)) { hop(f, v, q.bounce ? 26.f : 30.f, q.bounce ? -2.f : 2.4f); noise(f, v, CLANK, body(v) + 0x40, true); if (const uint32_t fx = noise(f, v, WIND_UP, body(v) + 0x40, true)) louder(f, fx, .7f, .6f); for (int i = 0; i < 4; i++) puff(f, SPARKS, out_there(v, THM_WHEEL[i] - V3{ 0, 0, 1 }), .8f); q.bounce++; }
    if (s.t >= THM_LAND_TIME) done(f, s);
}

/* ---- states ---- */
void thm_enter(Game& f, Special& s, int was)
{
    Thm& q = thm_of(s); const uint32_t v = s.veh; q.up = false; if (s.st < LINK_A) { q.wheels = 0; if (s.st == IDLE) { q.clock = -1; q.lean = 0; } return; }      /* PAUSE: a copy that heard of it late lets the last beat fall all the same */
    five_words(THUMPER, THM_MAIN, THM_ALT); q.said = s.st >= THM_LEAP; q.lean = 0;
    if (s.st == THM_BASS) { q.clock = 0; q.beat = 0; q.still = false; q.flash = 0; hum(f, s, HYDRAULICS, WIND_UP); if (s.loop) louder(f, s.loop, 1.3f, -.2f); const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, place(v)); q.bass = loop_on(f, v, storm_sound(DEEP), m + 0x30, .4f, -1); rumble(f, v); return; }
    q.clock = -1; if (s.st == THM_LEAP) { q.age = q.wheels = q.burner = 0; q.tips = false; hum(f, s, HYDRAULICS, IGNITE); if (s.loop) louder(f, s.loop, 1.2f, .5f); const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, place(v)); loop_on(f, v, A_FIRE, body(v) + 0x40, 1.3f, -.5f); rumble(f, v); return; }
    (void)was; thm_landed(f, s, q);
}
void thm_tick(Game& f, Special& s, float d)
{
    Thm& q = thm_of(s); if (q.clock >= 0) thm_bass(f, s, q, d); if (s.over) { q.wheels = q.burner = 0; return; }
    if (s.st == THM_LEAP) thm_leap(f, s, q, d); else if (s.st == THM_LAND) thm_land(f, s, q, d); else q.wheels = std::max(q.wheels - d * 4, 0.f), q.burner = std::max(q.burner - d * 3, 0.f);
}
void thm_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st == THM_LEAP) { Thm& q = thm_of(s); if (edge && person(s.veh) && q.up && q.air > .15f && !q.dived) { q.dived = true; rumble(f, s.veh); tell("player %u dives", player(s.veh)); } return; }
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return;
    uint32_t e = aim(f, s, alt, rear); if (alt && !e) e = thm_over_wall(f, s.veh); take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? THM_LEAP : THM_BASS, handle(f, e));
}
/* The view of him who drives. The bass: higher and farther back, from shortly before the third blow until its ring is out. The leap: from beside him, on the place where he comes down. A second and a half at most. In both
 * his eye stays over the ground by so much (ThmView::over): the program's frame of a view (+0x220 its side, +0x230 front, +0x240 up, +0x250 the car) says where it will be. */
void thm_look(Special& s, float d)
{
    Thm& q = thm_of(s); const bool live = !s.over && alive(s.veh), leap = live && ((s.st == THM_LEAP && q.up && q.air < 1.4f) || (s.st == THM_LAND && s.t < .12f)), on = leap || (live && s.st == THM_BASS && s.t > .85f && s.t < 2.35f); const ThmView& k = leap || s.st >= THM_LEAP ? THM_VIEW_LEAP : THM_VIEW_BASS;
    if (!on && s.away <= 0) { q.lifts = 0; return; } const float x_ = leap || s.st >= THM_LEAP ? q.beside : 0, near_ = 1 - std::exp(-9 * d); const V3 look{ k.look.x * x_, k.look.y, k.look.z }, stand{ k.stand.x * x_, k.stand.y, k.stand.z };
    if (on && s.away <= 0) q.look = look, q.stand = stand; else if (on) q.look = q.look + (look - q.look) * near_, q.stand = q.stand + (stand - q.stand) * near_;      /* the leap right behind the bass: no jump */
    if (on) { q.over = k.over; q.under = leap ? q.to : q.ground; q.slope = !leap && q.up_.z > .5f ? q.up_ * (1 / q.up_.z) : V3{ 0, 0, 1 }; }
    s.away = d > 5 ? 0 : lim(s.away + d / (on ? k.in : -.7f), 0, 1); if (!person(s.veh)) return; const float x = smooth(s.away);
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        const uint32_t c = CAMERAS + 0x24A0u * i, at = vm_read8(c + 0x21u), view = rd(c + 0x174u); if (rd(c - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(c + 0x20u) || rd(BY_PLAYER + 4 * at) != s.veh || view < 1 || (view > 3 && view != 5)) continue;
        const uint32_t row = 0xF382B8u + 0xC0u * rd(s.veh + 0x6Cu) + 0x18u * view; const V3 to = rv(row) + q.look * x; V3 from = rv(row + 0xC) + q.stand * x;
        Pose e{ rv(c + 0x220), rv(c + 0x230), rv(c + 0x240), rv(c + 0x250) }; if (len(e.x) < .5f || len(e.y) < .5f || e.z.z < .5f || len(e.p - place(s.veh)) > 25) e = { unit(flat(side(s.veh))), unit(flat(front(s.veh))), { 0, 0, 1 }, place(s.veh) };
        const V3 eye = e.p + e.x * from.x + e.y * from.y + e.z * from.z, r = eye - q.under; const float need = lim(q.over - r.z - q.slope.x * r.x - q.slope.y * r.y, 0, 14);
        q.lifts += (need - q.lifts) * (1 - std::exp(-(need > q.lifts ? 14.f : 4.f) * d)); from.z += q.lifts * x / e.z.z; wv(c + 0x120, to); wv(c + 0x130, from); }
}
/* The title's own ram, on the PC of the victim and of who rams: he who comes down on somebody has said his 60 points already, and the ram of the two bodies would come on top of it (16, seen online). Neither takes any by it while he flies and lands. */
bool thm_no_ram(uint32_t at, uint32_t v)
{
    const auto falls = [](uint32_t a, uint32_t on) { const Special* s = find(a); if (!s || s->car != THUMPER) return false; const Thm& q = s_thm[slot_of(*s)]; return q.v == a && ((s->st == THM_LEAP && q.up && !s->over) || (q.till > now() && q.till < now() + 1 && (!on || q.on == on))); };      /* once he is down only the one under him rams him for nothing */
    if (!falls(at, 0) && !falls(v, at)) return false; tell("no ram: player %u and player %u, one of them comes down on the other", player(at), player(v)); return true;
}
/* Only for the eye, behind the physics: in the breath he stands on three wheels (the front left one is up), and the bass makes him tremble. */
void thm_drawn(Game&, Special& s)
{
    Thm& q = thm_of(s); const uint32_t v = s.veh, o = body(v); if (!o) return;
    if (q.clock >= 0 && alive(v) && !s.turned) {
        const float shakes = q.still ? .25f * q.lean : lim(q.clock * 2, 0, 1), lift = .32f * q.lean + .035f * shakes * std::sin(q.clock * 173), a = 17 * .0174533f * q.lean + .006f * shakes * std::sin(q.clock * 131);
        for (uint32_t i = 0; i < 16; i++) s.straight[i] = rd(o + 0x10 + 4 * i);
        const Pose p = pose_of(v); const V3 pin = out_there(v, THM_WHEEL[1] - V3{ 0, 0, THM_TYRE }), n = unit(pin - out_there(v, THM_WHEEL[2] - V3{ 0, 0, THM_TYRE })), z = p.z; const float sign = dot(cross(n, out_there(v, THM_WHEEL[0]) - pin), z) > 0 ? 1.f : -1.f, c = std::cos(a), i = std::sin(a) * sign;
        const auto round = [&](V3 r) { return r * c + cross(n, r) * i + n * (dot(n, r) * (1 - c)); }; wv(o + 0x10, round(p.x)); wv(o + 0x20, round(p.y)); wv(o + 0x30, round(p.z)); wv(o + 0x40, pin + round(p.p - pin) + z * lift, 1); s.turned = true; }
    if (s_thm_jets) { for (int i = 0; i < s_nmore_jets; i++) { rsx_jet& j = s_more_jets[i]; const uint32_t of = slot_of(s) * 8 + 0x7100; if (j.seed >> 3 != of >> 3) continue; const int k = (int)(j.seed & 7u); a3(j.at, out_there(v, thm_mouth(k))); a3(j.way, k != 4 ? up(v) * -1 : thm_blows(v, q, out_there(v, THM_BURNER))); } show_skulls(); }
}

/* ---- once a frame ---- */
void thm_on(Game& f, float d)
{
    for (auto& w : s_thm_waves) if (w.of) thm_runs(f, w, d); for (auto& q : s_thm_flips) if (q.v) thm_flip(f, q, d); s_thm_jets = false;
    for (int turn_ = 0; turn_ < 2; turn_++) for (int i = 0; i < SLOTS; i++) {      /* the renderer has 8 jets: who drives here first, with all five; then one for each of the others, the nearest as they come; who gets none keeps the program's fire (thm_leap) */
        Special& s = s_all[i]; if (!s.veh || s.car != THUMPER || !alive(s.veh)) continue; const bool here = person(s.veh); if (here == (turn_ == 1)) continue; Thm& q = thm_of(s); q.jets = false; if (q.wheels <= .02f && q.burner <= .02f) continue; Ground g; const V3 p = place(s.veh); const float gap = ground(f, p, 60, g) ? p.z - 3.5f - g.z : 60;
        const auto jet = [&](int k, float heat, float long_) { if (heat <= .02f || s_nmore_jets >= RSX_JETS) return; rsx_jet& j = s_more_jets[s_nmore_jets++]; j = {}; j.clean = k == 4 || here ? 1.f : 0.f; q.jets = true; a3(j.at, out_there(s.veh, thm_mouth(k))); a3(j.way, k != 4 ? up(s.veh) * -1 : thm_blows(s.veh, q, out_there(s.veh, THM_BURNER))); j.length = long_; j.heat = heat; j.age = q.age; j.seed = (uint32_t)i * 8 + 0x7100 + (uint32_t)k; s_thm_jets = true; };
        const bool all = here || s_nmore_jets + 5 <= RSX_JETS - 3; const float column = lim(gap + 4, 9, 26) * (.35f + .65f * q.wheels); if (all) for (int k = 0; k < 4; k++) jet(k, q.wheels, column); else jet(5, q.wheels, column); if (all || q.wheels <= .1f) jet(4, q.burner, q.up && q.tips ? lim(len(q.to - out_there(s.veh, THM_BURNER)) + 2, 12, 42) : 7); }
}
void thm_frame() { static int after; if (s_nhits && !minion_here()) after = 14; if (after > 0) { after--; if (!minion_here()) show_minions(); } }      /* the ring of fire is one of Minion's: without him in the match nobody else says it to the renderer */
void thm_draw(rsx_five& o)
{
    for (const auto& w : s_thm_waves) if (w.of) {
        const ThmRing& k = THM_RING[w.kind]; const bool fire = w.kind == 3; const float x = w.front / k.reach, far_ = fire ? 0 : lim(x, 0, 1) * (w.kind == 2 ? 1.f : .5f), gone = fire ? lim((x - .7f) / .4f, 0, 1) : lim((x - .85f) / .25f, 0, 1); if (gone >= 1) continue;      /* a beat gets wider and brighter on its way out: at 100 ft it must be seen as well as at 20 */
        rsx_ring* r = more(o.ring, o.rings); if (!r) break; a3(r->at, w.at); a3(r->up, w.up); r->radius = w.front; r->width = k.width * (1 + .3f * far_); r->high = k.stands * (1 - .5f * gone); r->strength = (1 - gone * gone) * (w.kind == 2 ? w.k : 1) * (1 + .5f * far_); r->age = w.age; a3(r->rgb, k.rgb * (1 + .6f * far_)); r->seed = w.seed; r->kind = fire; }
    /* what they leave: the road is broken, and its cracks glow for a second and a half. Where the next beat of the same car has gone over them only its own are left */
    for (const auto& w : s_thm_waves) if (w.of) {
        float over = 1; for (const auto& n : s_thm_waves) if (n.of == w.of && n.kind > w.kind && n.kind < 3 && n.age < w.age) over = std::min(over, 1 - smooth(n.age / .3f)); if (over <= 0) continue;
        const ThmRing& k = THM_RING[w.kind]; rsx_ring* r = more(o.ring, o.rings); if (!r) break; a3(r->at, w.at); a3(r->up, w.up); r->radius = k.runs * w.age; r->width = k.reach + (w.kind == 3 ? 6 : 0); r->high = 0; r->strength = over * (w.kind == 2 ? w.k : w.kind == 3 ? 1.f : .7f); r->age = w.age; a3(r->rgb, k.rgb); r->seed = w.seed; r->kind = 4; }
    /* where he has come down a pillar of fire shoots up, 80 ft, for two thirds of a second: the whole arena sees where, by day, too; short enough that his own driver has him back at once */
    for (const auto& w : s_thm_waves) if (w.of && w.kind == 3 && w.age < .7f) if (rsx_column* c = more(o.column, o.columns)) {
        const float x = 1 - lim(w.age / .18f, 0, 1); a3(c->at, w.at); c->radius = 7.5f - 4 * lim(w.age / .6f, 0, 1); c->high = 16 + 68 * (1 - x * x); c->strength = lim(w.age / .03f, 0, 1) * (1 - smooth((w.age - .2f) / .5f)); c->age = w.age; a3(c->rgb, V3{ 2.6f, .8f, .14f }); c->seed = w.seed; c->kind = 2; }
    /* the light under a lowrider: a pink line on the road round him, that beats with the bass */
    for (const auto& q : s_thm) if (q.v && q.clock >= 0 && q.clock < THM_RING[2].at + .1f && alive(q.v)) if (rsx_ring* r = more(o.ring, o.rings)) {
        float beats = 0; for (int i = 0; i < 2; i++) if (const float t = q.clock - THM_RING[i].at; t > 0) beats += std::exp(-6 * t); const float t = q.clock, k = (q.still ? .55f : .45f + .55f * lim(t / .5f, 0, 1)) * (1 - smooth((t - THM_RING[2].at) / .1f));
        const V3 at = q.ground; a3(r->at, at); a3(r->up, q.up_); r->radius = 6.6f + 1.6f * beats + .25f * std::sin(t * 44); r->width = 1.8f; r->high = 0; r->strength = std::min(k + .4f * beats, 1.f); r->age = t; a3(r->rgb, V3{ 2.6f, .35f, 1.7f }); r->seed = q.v; r->kind = 0; }
}
void thm_gone(Game&, uint32_t v) { for (auto& q : s_thm) if (q.v == v) q = Thm{}; else if (q.prey == v) q.prey = 0; for (auto& q : s_thm_flips) if (q.v == v) q = ThmFlip{}; for (auto& w : s_thm_waves) if (w.of == v) w = ThmWave{}; }
void thm_prepare() { rsx_live_draw_five_prepare(); rsx_live_draw_quakes_prepare(); rsx_live_draw_skulls_prepare(); rsx_live_draw_riders_prepare(); }
/* The computer driver: is there use in it now? next: 0 the bass, 1 the leap. The bass takes a second and a half to its best blow: he has to be still near then. */
bool thm_worth(Game& f, const Special& s, const Man&, const Sight& o, int next, float& hold)
{
    hold = 0; if (next > 1) return false; if (next) return o.l > 35 && o.l < 125 && o.c > .7f && len(o.vel) < 120 && std::fabs(o.r.z) < 25 && [&] { const float r = roof_over(f, place(s.veh) - V3{ 0, 0, 3.5f }); return r <= 0 || r > 24; }();
    int near_ = 0; each_car([&](uint32_t v) { near_ += enemy(s.veh, v) && len(place(v) - place(s.veh)) < 70; }); return near_ > 1 || (o.l < 60 && flees(o) < 85 && std::fabs(o.pace) < 90);
}
constexpr Kind THM_KIND = {
    .says = "Thumper", .ready = THM_READY, .reach = 110, .has = thm_has, .enter = thm_enter, .tick = thm_tick, .input = thm_input, .aim = thm_aim, .word = thm_word, .may = thm_may, .placed = thm_placed,
    .follows = 1, .look = thm_look, .free_shot = 3, .drawn = thm_drawn,
    .on = thm_on, .frame = thm_frame, .draw = thm_draw, .gone = thm_gone, .prepare = thm_prepare,
    .worth = thm_worth, .rear = false };      /* the times and distances of the computer drivers are Minion's (the defaults) */

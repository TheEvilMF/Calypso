// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Thumper, 932: Bass Drop and Sound Wave (part of tm_newcars_special.cpp) ----
 *   Bass Drop   his hydraulics beat the road three times: the front wheels, the rear wheels, and after a breath on three wheels all four. From each blow a ring runs out over the ground. Whom it passes on his wheels it
 *               makes hop; the last one throws everybody 15 ft up and over his nose. Whoever is in the air when the ring comes by is not touched: one jumps over it.
 *   Sound Wave  (alternate) two towers of speakers climb out of his trunk and stand up beside his rear corners; it gets quiet; then everything they have goes straight ahead: a wave as high as a house runs 220 ft down the street and grows to
 *               60 ft wide. Whom it meets it tears off the ground and carries along, head over heels; the second one, faster and tighter, smashes into him in the air. Houses stop it, a shield takes it. He may drive on meanwhile.
 * WHO DECIDES. The three beats fall by the clock of the use, on every PC; the ring runs on every PC, and each works out for the cars it sees whether they stood on the ground: only the victim's own PC takes points, so a jump
 * that he sees counts. The wave is one of that kind, too: Thumper's PC says from where and which way it leaves (THM_BLAST: the place, and 4096 steps to the full turn), every PC runs both waves from there by its own clock.
 * All by seconds, nothing by pictures. What it shall be: our notes 6. */
constexpr bool THM_READY = true;      /* false: he fires his lender's special and nothing in here runs but on, draw and gone */
constexpr const char *THM_MAIN = "Bass Drop", *THM_ALT = "Sound Wave";      /* the line that names a hit */
enum { THM_BASS = 0x17 /* three beats, by the time in the state */, THM_WINDS = 0x18 /* the towers come out */, THM_BLAST = 0x19 /* the first wave leaves; the place; word: which way, 4096 to the full turn */ };
/* Where his parts are, feet on the car (a tool of ours): the middle of the wheels as he stands. */
constexpr V3 THM_WHEEL[4] = { { -2.944f, 5.412f, -2.394f }, { 2.944f, 5.412f, -2.394f }, { -2.905f, -5.412f, -2.394f }, { 2.905f, -5.412f, -2.394f } };
constexpr float THM_TYRE = 1.105f, THM_FALLS = 185 /* ft/s in a second, a car in the air (measured) */;
/* The rings: the three beats. They hurt to `reach` (from its middle to theirs), fully to 60 % of it, half at its edge. */
struct ThmRing { float at, reach, runs /* ft/s */, points, high /* so high they fly */, push, width, stands; V3 rgb; };
constexpr ThmRing THM_RING[3] = { { .55f, 60, 150, 15, 1.4f, 5, 5, .7f, { 1.7f, .35f, 1.05f } }, { 1.10f, 80, 165, 19 /* below 20: a hit of 20 breaks the charged waves of Crimson Fury, Kamikaze and Axel and fells Twister */, 2.6f, 8, 6.5f, 1.1f, { 1.9f, .85f, .55f } }, { 1.95f, 110, 190, 36, 15, 14, 10, 3, { 3.2f, .75f, 1.65f } } };
constexpr float THM_MAIN_TIME = 2.6f, THM_QUIET = 1.24f /* the breath begins */, THM_ROLLS = 58.7f /* 40 mph: above it the last beat is weaker */, THM_OVER_IT = 3.4f /* so high over the ground the ring goes through under a car */,
                THM_WAKES = 26 /* ft/s: less does not lift a car that stands off its wheels (measured: 24) */, THM_GLOWS = 1.5f /* so long the cracks behind a front glow */;
/* The sound wave: speeds of the two in ft/s (the second one catches up with him .4 to .9 s after the first has met him, near and far), points, its size. */
constexpr float THM_WINDS_TIME = .7f, THM_HUSH = .54f /* it gets quiet */, THM_BLAST_TIME = 1.25f, THM_NEXT = .58f, THM_FAST[2] = { 150, 205 }, THM_BEGINS = -5, THM_RUN = 220, THM_ON = 75 /* the second one follows whom the first has carried away at its end */, THM_HALF = 15, THM_WIDE = 30, THM_TALL = 27,
                THM_TEARS = 25, THM_SMASH = 35, THM_CARRIES = 92 /* ft/s along with it */, THM_HOUSE = 13 /* so high over the road */, THM_HOLDS = 1.15f, THM_THROWN = 74, THM_SMASHED = 48 /* up */, THM_SEES = 185 /* the mark, the computer drivers */;
struct ThmView { V3 look, stand; float over, in; };      /* to the title's own two points on the car (right, ahead, up), feet; so high over the ground his eye stays at least; so fast it is there */
constexpr ThmView THM_VIEW_BASS = { { 0, 4, 1 }, { 0, -15, 9 }, 16, .4f } /* the slabs of the last beat stand 3 to 4 ft high */, THM_VIEW_WAVE = { { 0, 8, 1 }, { 0, -9, 5 }, 11, .3f };      /* both towers and the whole street */

struct Thm {      /* what one of them has going */
    uint32_t v; int said;                                             /* which of the two hits now, 0 or 1 */
    float clock = -1; int beat; bool still;                           /* the use of the bass: since it began, below 0: none; how many beats have fallen; the breath has begun */
    float flash; V3 flash_at, flash_rgb, ground, up_; uint32_t bass;               /* the light of a beat; the noise that winds up */
    float lids /* of the trunk: 0 shut .. 1 open */; bool lids_on; float out, pump, level, kick, dust, since, age;                   /* the towers: 0 in the trunk .. 1; how far the cones stand out; how loud; 1 at a blast, soon 0; how the stones dance; seconds since the last beat; of all of it */
    float lean;                                                       /* lean: how far he stands on three wheels, 0..1 */
    float lifts, over; V3 look, stand, under, slope; } s_thm[SLOTS];      /* the view of who drives him: so much higher because of the ground now, the ground it asks */
struct ThmWave { uint32_t of, had /* players it has met, by bit */, seed; int kind, dust; V3 at, up; float age, was, front, k; } s_thm_waves[32];      /* ten at once: three each */
struct ThmFlip { uint32_t v; float t, air; Pose from; } s_thm_flips[32];      /* whom the last beat has thrown: he goes once over his nose and comes down on his wheels, by player */
bool s_thm_seen;      /* the renderer draws towers and waves */
Thm& thm_of(const Special& s) { Thm& q = s_thm[slot_of(s)]; if (q.v != s.veh) { q = Thm{}; q.v = s.veh; } return q; }

/* The title's shake of a view (0x75290) gives its last offset back into the next picture, times strength x .8 x seconds left / 2, and turned by the camera: from a strength of 1.25 on it GROWS with every picture until .3 s have gone. On the PS3 that
 * were 10 pictures (at most 8 degrees), at 120 a second it is 40, at 240 80: the view went round by 60 to 180 degrees and under the road (measured with the title's own camera). So the hardest blows ask for what the frame rate bears:
 * at most 7 degrees at 30 to 240 pictures a second, whichever way he stands. The title's own great hits ask for 1. */
void jolt(Game& f, uint32_t v, float how) { shake(f, v, std::fmin(how, lim(.48f + 50 * dt(), .6f, 1))); }
void near_jolt(Game& f, V3 at, float how, float reach) { each_car([&](uint32_t v) { if (!person(v)) return; const float l = len(place(v) - at); if (l < reach) { jolt(f, v, how * (1 - l / reach)); if (l < .6f * reach) rumble(f, v); } }); }      /* near_shake with it */

bool thm_has(int st) { return st >= THM_BASS && st <= THM_BLAST; }
bool thm_placed(int st) { return st == THM_BLAST; }      /* skull_place(s, p) before enter(); the others read skull_place(s) */
uint32_t thm_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(THUMPER, thm_of(s).said) : 0; }
/* Points: only by this, on every PC the same moment: a hit that the owner's PC has said, or a ring, that each PC works out (the victim's own one counts). */
void thm_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) thm_of(*s).said = what; five_words(THUMPER, THM_MAIN, THM_ALT); hurt(f, from, v, T_WIND, points, at); }
uint32_t thm_aim(Game& f, const Special& s, bool alt, bool) { return alt ? nearest(f, s.veh, THM_SEES, .93f) : 0; }
bool thm_may(Game&, Special& s, int st, uint32_t) { return st != THM_BLAST || len(skull_place(s) - place(s.veh)) < 200; }      /* a message says so */
bool thm_stands(Game& f, uint32_t v, float* z = nullptr) { Ground g; if (!ground(f, place(v), 12, g)) return false; if (z) *z = g.z; return lowest(pose_of(v), hull(v)) - g.z < THM_OVER_IT; }

/* ---- the rings ---- */
void thm_ring(Special& s, int kind, V3 at, V3 up_, float k, uint32_t had = 0)
{
    ThmWave* w = &s_thm_waves[0]; for (auto& q : s_thm_waves) if (!q.of) { w = &q; break; } else if (q.age > w->age) w = &q;
    *w = ThmWave{}; w->of = s.veh; w->kind = kind; w->at = at; w->up = up_; w->k = k; w->had = had; w->seed = seed_of(s, 17 + kind);
}
void thm_passed(Game& f, ThmWave& w, uint32_t v, float l)      /* it goes by under his wheels */
{
    const ThmRing& r = THM_RING[w.kind]; const float edge = lim((l / r.reach - .6f) / .4f, 0, 1), k = (w.kind == 2 ? w.k : 1) * (1 - .5f * edge); thm_hurt(f, w.of, v, 0, r.points * k, w.at);
    if (rf(v + V_SHIELD) > 0) { tell("the ring %d of player %u does nothing to player %u: his shield", w.kind, player(w.of), player(v)); return; }
    rumble(f, v); jolt(f, v, w.kind == 2 ? 1.2f : w.kind == 1 ? .6f : .4f); noise(f, w.of, w.kind == 2 ? CAR_HARD : CRUNCH, body(v) + 0x40, true); if (w.kind == 2) noise(f, w.of, storm_sound(CLASHES), body(v) + 0x40, true); if (hangs(v)) return;
    const bool heavy = too_heavy(v); const float high = r.high * k * (rd(v + V_TYPE) == 909 ? .12f : heavy ? .4f : 1.f), rise = std::max(std::sqrt(2 * THM_FALLS * high), rd(v + V_TYPE) == 909 ? 0.f : THM_WAKES), air = 2 * rise / THM_FALLS, odd = dice(w.seed, (int)player(v)) - .5f; const V3 u = speed(v), out = unit(flat(place(v) - w.at)) * (r.push * k);
    const V3 spin = w.kind == 2 ? side(v) * (heavy ? -.5f : -6.28319f / air) : side(v) * (dot(place(v) - w.at, front(v)) > 0 ? -2.2f : 2.2f) + front(v) * (odd * 1.5f);      /* the last beat: once over his nose while he is in the air. The others: the end that it meets first comes up */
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
        for (int i = 0; i < n; i++) { const float a = turned + 6.28319f * (float)i / (float)n; V3 p = w.at + V3{ std::cos(a), std::sin(a), 0 } * at; Ground g; if (!ground(f, p, 12, g) || std::fabs(g.z - w.at.z) > 4 + .45f * at) continue; p.z = g.z + .3f; puff(f, i % 3 ? 0x51 : 0x52, p, big); if (i % 3 == 0) puff(f, SPARKS, p + V3{ 0, 0, .6f }, .9f); } }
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

/* ---- the sound wave ---- */
/* One use: the first wave leaves from where he stood, the second THM_NEXT s later from where he is by then. Each PC runs them by its own clock, asks the ground for their way ahead of them, and works out for the cars it sees whom they meet. */
struct ThmSound {
    uint32_t of, had[2] /* players each wave has met, by bit */, seed, loop; V3 at, way, side; float age, front[2], was[2], from /* where the second one began, feet */, things[2]; int rows, dust; bool second;
    float ground[RSX_WAVE_ROWS * RSX_WAVE_COLS], reach[RSX_WAVE_COLS]; } s_thm_sounds[5];
/* Whom it carries: what his body does, by player. `throws`: the second one has smashed into him, he flies and comes down on his wheels. */
struct ThmRide { uint32_t v, of; float t, turned /* radians, over his side */, air, odd, k, ahead, look; bool throws, stuck; V3 way, x, y; } s_thm_rides[32];
float thm_half(float y) { const float u = lim(y / THM_RUN, 0, 1); return THM_HALF + (THM_WIDE - THM_HALF) * u * (2 - u); }
float thm_low(const ThmSound& w, float x, float y)      /* how high the ground lies there over w.at, as far as it is known */
{ const int r = (int)lim(y / 10 + .5f, 0, (float)std::max(w.rows - 1, 0)), c = (int)lim((x / thm_half(y) * .5f + .5f) * (RSX_WAVE_COLS - 1) + .5f, 0, RSX_WAVE_COLS - 1); return w.rows ? w.ground[r * RSX_WAVE_COLS + c] : 0; }
float thm_reach(const ThmSound& w, float x, float y) { const float u = lim((x / thm_half(y) * .5f + .5f) * (RSX_WAVE_COLS - 1), 0, RSX_WAVE_COLS - 1.001f); const int i = (int)u; return std::max(w.reach[i], w.reach[i + 1]); }      /* he counts as in its way when it gets by on one side of him */
V3 thm_point(const ThmSound& w, float x, float y, float z) { return w.at + w.side * x + w.way * y + V3{ 0, 0, z }; }
void thm_measures(Game& f, ThmSound& w)      /* the next row: how high the ground lies, and what stops it on its way there: the level itself at 7 and at 14 ft. Cars, fences and what stands about do not */
{
    const int r = w.rows++; const float y = 10 * (float)r, W = thm_half(y); const auto shut = [&](V3 a, V3 b, float& share) { if (free_line(f, a, b) || vm_read16(f.local(0) + 0x2Au)) return false; const float l = len(b - a); share = l > .1f ? lim(len(rv(f.local(0) + 0x40u) - a) / l, 0, 1) : 0; return true; };
    for (int c = 0; c < RSX_WAVE_COLS; c++) {
        const float x = ((float)c / (RSX_WAVE_COLS - 1) * 2 - 1) * W, was = r ? w.ground[(r - 1) * RSX_WAVE_COLS + c] : 0; float& now_ = w.ground[r * RSX_WAVE_COLS + c]; now_ = was; if (w.reach[c] < y - 10) continue;
        Ground g; if (ground(f, thm_point(w, x, y, was + 1), 26, g) && std::fabs(g.z - w.at.z - was) < 14) now_ = g.z - w.at.z;
        const float x0 = r ? x * thm_half(y - 10) / W : 0, y0 = r ? y - 10 : 0; float a = 1, b = 1; if (shut(thm_point(w, x0, y0, was + 7), thm_point(w, x, y, now_ + 7), a) && shut(thm_point(w, x0, y0, was + 14), thm_point(w, x, y, now_ + 14), b)) w.reach[c] = r ? y0 + 10 * std::max(a, b) : -20; }
}
void thm_bangs(Game& f, const Special& s, Thm& q, const ThmSound& w, int n);
void thm_blast(Game& f, Special& s, Thm& q)      /* on every PC, when his own says so */
{
    const uint32_t v = s.veh; ThmSound* w = &s_thm_sounds[0]; for (auto& o : s_thm_sounds) if (!o.of) { w = &o; break; } else if (o.age > w->age) w = &o; if (w->loop) hush(f, five_point(THUMPER, (uint32_t)(w - s_thm_sounds)));
    *w = ThmSound{}; w->of = v; w->seed = seed_of(s, 60); w->at = skull_place(s); Ground g; if (ground(f, w->at, 8, g)) w->at.z = g.z; const float a = (float)(s.target & 0xFFFu) * (6.2831853f / 4096); w->way = { std::cos(a), std::sin(a), 0 }; w->side = { w->way.y, -w->way.x, 0 }; w->front[0] = w->was[0] = THM_BEGINS; w->front[1] = w->was[1] = -99;
    for (float& r : w->reach) r = 999; for (int i = 0; i < 3; i++) thm_measures(f, *w); const uint32_t p = five_point(THUMPER, (uint32_t)(w - s_thm_sounds)); wv(p, w->at, 1); w->loop = loop_on(f, v, storm_sound(TRAIN), p, 1.6f, -1); thm_bangs(f, s, q, *w, 0);
    tell("player %u: the first wave leaves from %.0f %.0f %.0f, way %.2f %.2f; free for %.0f %.0f %.0f ft", player(v), w->at.x, w->at.y, w->at.z, w->way.x, w->way.y, w->reach[0], w->reach[3], w->reach[6]);
}
void thm_bangs(Game& f, const Special& s, Thm& q, const ThmSound& w, int n)      /* what one hears and feels of the one and of the other */
{
    const uint32_t v = s.veh; const V3 at = place(v) + front(v) * 3; q.kick = 1; q.since = 0; q.flash = 1; if (!n) { const float l[3] = { at.x, at.y, at.z }; tm_beat_start(v, l); }
    bang(f, v, A_AXEL, at, n ? 1.7f : 1.9f, n ? -.35f : -1); bang(f, v, A_THUMP, at, 2, n ? -.5f : -1); bang(f, v, A_BOMB, at, n ? 1.3f : 1.7f, -1); bang(f, v, storm_sound(BLOW), at, 1.2f, n ? -.2f : -1); if (n) bang(f, v, CRUSH_BANG, at, 1.2f, -.6f); else bang(f, v, A_SLAB, at, 1.7f, -1);
    near_jolt(f, at, n ? .9f : 1.2f, 120); rumble(f, v); rumble(f, v); if (own(v) && !hangs(v)) speeds(f, v, speed(v) - w.way * (n ? 7.f : 9.f), turning(v) + side(v) * .8f);      /* it throws him back a little, his nose comes up */
}
void thm_ride_ends(ThmRide& r, const char* why) { tell("player %u is let go: %s, after %.2f s, %.0f ft", player(r.v), why, r.t, r.ahead); r = ThmRide{}; }
/* His body, every frame, on every PC (the victim's own decides where he really is): held in the crest, a house high, head over heels the way it runs; then the second one. Never into a wall, over an edge or to where the level kills him. */
void thm_rides(Game& f, ThmRide& r, float d)
{
    const uint32_t v = r.v; if (!alive(v)) { thm_ride_ends(r, "a wreck"); return; } if (hangs(v)) { thm_ride_ends(r, "somebody else has him"); return; } if (d <= 0) return; r.t += d; const V3 p = place(v), u = speed(v); Ground g; const bool under = ground(f, p, 45, g); const float high = under ? p.z - 3.5f - g.z : 20;
    if (r.throws && (r.t > r.air + .15f || (r.t > .3f && high < 1.5f))) { thm_ride_ends(r, "he is down"); return; } if (!r.throws && r.t > THM_HOLDS) { thm_ride_ends(r, "no second wave"); return; }
    if ((r.look -= d) <= 0) { r.look = .04f; const float far_ = 15 + .1f * len(flat(u)); const V3 a = p + V3{ 0, 0, 1 }, b = p + r.way * far_; Ground h; const bool wall_ = !free_line(f, a, a + r.way * far_) && !vm_read16(f.local(0) + 0x2Au), on = ground(f, b, 60, h) && !deadly(f, V3{ b.x, b.y, h.z + 2 }), was = r.stuck; r.stuck = wall_ || !on; if (r.stuck && !was && wall_) { noise(f, r.of, CAR_HARD, body(v) + 0x40, true); tell("player %u: a wall before him", player(v)); } }
    const V3 over = cross(V3{ 0, 0, 1 }, r.way); V3 go = r.way * (r.stuck ? 0.f : (r.throws ? THM_THROWN : THM_CARRIES) * r.k); float up_;
    if (r.throws) { up_ = u.z; r.turned += r.ahead * d; if (r.t < .05f) up_ = std::max(up_, THM_SMASHED * r.k); } else { const float want = THM_HOUSE * r.k * smooth((r.t + .04f) / .34f); up_ = lim((want - high) * 11, -35, 52); r.turned += 7.2f * r.k * d; r.ahead += len(go) * d; }
    const float wob = .45f * r.odd * std::sin(r.turned * .5f), c = std::cos(r.turned), i = std::sin(r.turned); const auto turn = [&](V3 a) { a = a * c + cross(over, a) * i + over * (dot(over, a) * (1 - c)); const float cw = std::cos(wob), sw = std::sin(wob); return a * cw + cross(r.way, a) * sw + r.way * (dot(r.way, a) * (1 - cw)); };
    Pose to; to.x = turn(r.x); to.y = turn(r.y); to.z = turn(V3{ 0, 0, 1 }); V3 spin = spin_to(engine_pose(v), to) * (.8f / d); if (const float l = len(spin); l > 15) spin = spin * (15 / l); move(f, v, V3{ go.x, go.y, up_ }, spin);
}
void thm_met(Game& f, ThmSound& w, int n, uint32_t v, float y)
{
    thm_hurt(f, w.of, v, 1, n ? THM_SMASH : THM_TEARS, place(v) - w.way * 12); if (rf(v + V_SHIELD) > 0) { tell("wave %d of player %u does nothing to player %u: his shield", n + 1, player(w.of), player(v)); return; }
    rumble(f, v); rumble(f, v); jolt(f, v, n ? 1.3f : .9f); noise(f, w.of, n ? CAR_HARD : CRUNCH, body(v) + 0x40, true); noise(f, w.of, storm_sound(n ? STRIKES : CLASHES), body(v) + 0x40, true); if (n) bang(f, w.of, A_THUMP, place(v), 1.6f, -.4f); puff(f, SPARKS, place(v) + V3{ 0, 0, 1 }, n ? 2.f : 1.2f); if (n) { puff(f, 0x12, place(v), 1.3f); puff(f, 0x15, place(v), 1.1f); }
    tell("wave %d of player %u meets player %u, %.0f ft from where it began, %.1f ft over the ground", n + 1, player(w.of), player(v), y, place(v).z - 3.5f - w.at.z - thm_low(w, dot(place(v) - w.at, w.side), y)); if (!alive(v) || !on_wheels(v) || hangs(v)) return;
    ThmRide& r = s_thm_rides[player(v) & 31u]; const float k = rd(v + V_TYPE) == 909 ? .3f : too_heavy(v) ? .62f : 1;
    if (r.v != v) { r = ThmRide{}; r.v = v; r.k = k; r.y = unit(flat(front(v))); r.x = { r.y.y, -r.y.x, 0 }; r.odd = dice(w.seed, (int)player(v)) * 2 - 1; } r.of = w.of; r.way = w.way; r.t = 0; r.look = 0;
    if (n) {      /* the smash: up again and away, and over so often that he comes down on his wheels */
        r.throws = true; Ground g; const float high = ground(f, place(v), 45, g) ? std::max(place(v).z - 3.5f - g.z, 0.f) : 12, rise = THM_SMASHED * k; r.air = (rise + std::sqrt(rise * rise + 2 * THM_FALLS * high)) / THM_FALLS; const float turns = std::ceil((r.turned + 3) / 6.2831853f) * 6.2831853f; r.ahead = (turns - r.turned) / std::max(r.air, .3f); }
}
void thm_sounds(Game& f, ThmSound& w, float d)      /* one use, one frame on */
{
    Special* const s = find(w.of); const uint32_t p = five_point(THUMPER, (uint32_t)(&w - s_thm_sounds)); const auto ends = [&] { if (w.loop) hush(f, p); w = ThmSound{}; }; if (!s) { ends(); return; } w.age += d; w.was[0] = w.front[0]; w.was[1] = w.front[1]; w.front[0] = THM_BEGINS + THM_FAST[0] * w.age;
    if (!w.second && w.age >= THM_NEXT) { w.second = true; const V3 r = place(w.of) - w.at; w.from = alive(w.of) && std::fabs(dot(r, w.side)) < 40 ? lim(dot(r, w.way), 0, 60) : 0; if (alive(w.of)) thm_bangs(f, *s, thm_of(*s), w, 1); tell("player %u: the second wave leaves, %.0f ft on", player(w.of), w.from); }
    if (w.second) { if (w.was[1] < -90) w.was[1] = THM_BEGINS + w.from; w.front[1] = THM_BEGINS + w.from + THM_FAST[1] * (w.age - THM_NEXT); }
    const float lead = std::max(w.front[0], w.front[1]); for (int i = 0; i < 4 && w.rows < RSX_WAVE_ROWS && 10 * (float)w.rows < lead + 30; i++) thm_measures(f, w);
    if (w.front[w.second ? 1 : 0] > THM_RUN + THM_ON + 30) { ends(); return; } wv(p, thm_point(w, 0, lim(w.front[0] < THM_RUN ? w.front[0] : w.front[1], 0, THM_RUN), 6), 1); loop_set(f, w.loop, storm_sound(TRAIN), 1.8f * lim((THM_RUN + 40 - w.front[1]) / 80, 0, 1), -1 + .5f * lim(w.age, 0, 1));
    for (int n = 0; n < (w.second ? 2 : 1); n++) {
        const float far_ = THM_RUN + (n ? THM_ON : 0); if (w.was[n] > far_ + 15) continue;
        if (const float y = w.things[n]; y < std::min(w.front[n], THM_RUN)) { w.things[n] += 22; if (thm_reach(w, 0, y) > y) hurt_things(f, w.of, thm_point(w, 0, y, thm_low(w, 0, y) + 7), thm_half(y), T_WIND, n ? THM_SMASH : THM_TEARS, .4f); }
        each_car([&](uint32_t v) {
            const uint32_t bit = 1u << (player(v) & 31u); if (w.had[n] & bit || !enemy(w.of, v)) return; const V3 r = place(v) - w.at; const float y = dot(r, w.way), x = dot(r, w.side), hl = half_of(v, w.way), bow = x * x / 100; if (y < 3 || y - hl > far_ || w.front[n] - bow < y - hl - 1) return;
            if (w.was[n] - bow > y + hl + 8) { w.had[n] |= bit; return; } if (std::fabs(x) > thm_half(y) + .6f * half_of(v, w.side)) return; const float h = r.z - thm_low(w, x, y); if (h < -9 || h > THM_TALL) return; if (thm_reach(w, x, y) < y - hl - 3) { w.had[n] |= bit; tell("wave %d of player %u: a house before player %u", n + 1, player(w.of), player(v)); return; }
            const float back = std::min(y - 1, 24.f), low = thm_low(w, x, y - back); if (y > 12 && !free_line(f, thm_point(w, x, y - back, low + 6), place(v) + V3{ 0, 0, 2 }) && !vm_read16(f.local(0) + 0x2Au) && !free_line(f, thm_point(w, x, y - back, low + 13), place(v) + V3{ 0, 0, 5 }) && !vm_read16(f.local(0) + 0x2Au)) { w.had[n] |= bit; tell("wave %d of player %u: a wall before player %u", n + 1, player(w.of), player(v)); return; }
            w.had[n] |= bit; thm_met(f, w, n, v, y); }); }
    if (s_thm_seen) return;      /* as long as the renderer has no waves: the program's dust and sparks, in rows 14 ft apart */
    for (float y; (y = 12 + 14 * (float)w.dust) <= std::min(w.front[0], THM_RUN); w.dust++) for (int i = -2; i <= 2; i++) { const float x = .45f * (float)i * thm_half(y); if (thm_reach(w, x, y) < y) continue; const V3 a = thm_point(w, x, y, thm_low(w, x, y) + .5f); puff(f, i & 1 ? 0x52 : 0x51, a, 1); puff(f, SPARKS, a + V3{ 0, 0, 1 }, 1.2f); }
}
/* His own part, on every PC: the towers climb out of the trunk, every cabinet that locks gives a clank and a beat; then it gets quiet; then he fires. */
void thm_winds(Game& f, Special& s, Thm& q, float d)
{
    const uint32_t v = s.veh; if (own(v) && (shocked(v) || hangs(v))) { done(f, s, IDLE); return; } const auto now_ = [&](float at) { return s.t - d < at && s.t >= at; };
    for (int i = 0; i < 4; i++) if (now_(.20f + .09f * (float)i)) { noise(f, v, CLANK, body(v) + 0x40, true); if (i < 3) bang(f, v, A_THUMP, place(v), .35f + .08f * (float)i, -.9f + .2f * (float)i); q.since = 0; if (i == 3) rumble(f, v); }
    if (s.t < THM_HUSH) { upright(PLACE + 0x40u * slot_of(s), place(v)); const float w = s.t / THM_HUSH; loop_set(f, q.bass, storm_sound(DEEP), .3f + .8f * w, -1 + 1.3f * w); if (s.loop) louder(f, s.loop, .8f, .6f * w); } else if (!q.still) { q.still = true; quiet(f, s); q.bass = 0; }      /* it holds its breath */
    lamp(f, s, out_there(v, { 0, -9, 6 }), V3{ 4, .5f, 2.6f } * (.7f * q.level), 34, 0); if (!own(v)) { if (s.t > THM_WINDS_TIME + 1.5f) { off(f, s); s.over = true; } return; } if (s.t < THM_WINDS_TIME) return;
    const V3 p = place(v), y = unit(flat(front(v))); Ground g; skull_place(s, { p.x, p.y, ground(f, p, 30, g) ? g.z : p.z - 3.5f }); enter(f, s, THM_BLAST, (uint32_t)(int32_t)std::lround(std::atan2(y.y, y.x) * (4096 / 6.2831853f)) & 0xFFFu);
}
void thm_blasts(Game& f, Special& s, Thm& q)
{
    const ThmSound* w = nullptr; for (const auto& o : s_thm_sounds) if (o.of == s.veh && (!w || o.age < w->age)) w = &o; const float low = .5f + .5f * std::sin(s.t * 47);
    lamp(f, s, out_there(s.veh, { 0, -5, 6 }), V3{ 5, .65f, 3.3f } * (q.kick * q.kick * 1.2f + .16f * low * q.level), 50, 0); if (w && w->front[0] < THM_RUN) lamp(f, s, thm_point(*w, 0, std::max(w->front[0] - 2, 0.f), thm_low(*w, 0, w->front[0]) + 8), V3{ 6.5f, .9f, 5.2f }, 70, 1); else dark(f, s, 1); if (s.t >= THM_BLAST_TIME) done(f, s);
}
/* The towers, for the eye alone: out while he winds up and fires, then back into the trunk. Also for a wreck and while somebody else has the word. */
void thm_towers(const Special& s, Thm& q, float d)
{
    const bool live = alive(s.veh) && !s.over, winds = live && s.st == THM_WINDS, blasts = live && s.st == THM_BLAST; q.age += d; q.since += d; q.kick *= std::exp(-7.5f * d); q.lids = live && (winds || blasts) ? std::min(q.lids + d / .15f, 1.f) : q.out > .12f ? q.lids : std::max(q.lids - d / .22f, 0.f);
    q.out = winds ? lim((s.t - .09f) / .48f, 0, 1) : blasts ? 1 : std::max(q.out - d / (alive(s.veh) ? .5f : .15f), 0.f);
    const float beat = std::exp(-9 * q.since); if (winds) { const float hush_ = smooth((s.t - THM_HUSH) / .07f); q.level = (1 - hush_) * (.25f + .45f * s.t / THM_HUSH + .5f * beat) + .06f * hush_; q.pump = (1 - hush_) * std::sin(s.t * 62) * (.35f + .6f * beat) - 1.2f * hush_; q.dust = lim(s.t / .25f, 0, 1) * (1 - .8f * hush_); }
    else if (blasts) { q.level = .35f + 1.1f * std::exp(-3.2f * q.since); q.pump = 1.5f * std::exp(-4.5f * q.since) * std::cos(q.since * 46); q.dust = std::max(q.dust - d * 4, 0.f); } else { q.level = std::max(q.level - d * 3, 0.f); q.pump *= std::exp(-8 * d); q.dust = std::max(q.dust - d * 4, 0.f); }
}

/* ---- states ---- */
void thm_enter(Game& f, Special& s, int)
{
    Thm& q = thm_of(s); const uint32_t v = s.veh; if (s.st < LINK_A) { if (s.st == IDLE) { q.clock = -1; q.lean = 0; } return; }      /* PAUSE: a copy that heard of it late lets the last beat fall all the same */
    five_words(THUMPER, THM_MAIN, THM_ALT); q.said = s.st >= THM_WINDS; q.lean = 0; if (s.st == THM_BLAST) { q.clock = -1; thm_blast(f, s, q); return; }
    const bool bass = s.st == THM_BASS; q.clock = bass ? 0 : -1; q.beat = 0; q.still = false; q.flash = 0; q.since = 9; hum(f, s, HYDRAULICS, WIND_UP); if (s.loop) louder(f, s.loop, 1.3f, -.2f); const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, place(v)); q.bass = loop_on(f, v, storm_sound(DEEP), m + 0x30, bass ? .4f : .6f, -1); rumble(f, v);
    if (!bass) for (int i = 0; i < 2; i++) { const V3 p = out_there(v, { i ? 1.8f : -1.8f, -7.5f, -.3f }); puff(f, SPARKS, p, .4f); }      /* the latches of the trunk give way; no dust: one must see the flaps */
}
void thm_tick(Game& f, Special& s, float d)
{
    Thm& q = thm_of(s); if (q.clock >= 0) thm_bass(f, s, q, d); if (s.over) return; if (s.st == THM_WINDS) thm_winds(f, s, q, d); else if (s.st == THM_BLAST) thm_blasts(f, s, q);
}
void thm_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return;
    const uint32_t e = aim(f, s, alt, rear); take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? THM_WINDS : THM_BASS, handle(f, e));      /* the wave needs nobody: it goes where his nose points */
}
/* The view of him who drives. The bass: higher and farther back, from shortly before the third blow until its ring is out. The wave: the same, so that a tower stands at each side of the picture and the street lies free between them. In both
 * his eye stays over the ground by so much (ThmView::over): the program's frame of a view (+0x220 its side, +0x230 front, +0x240 up, +0x250 the car) says where it will be. */
void thm_look(Special& s, float d)
{
    Thm& q = thm_of(s); const bool live = !s.over && alive(s.veh), wave = live && (s.st == THM_WINDS || (s.st == THM_BLAST && s.t < 1.1f)), on = wave || (live && s.st == THM_BASS && s.t > .85f && s.t < 2.35f); const ThmView& k = wave || s.st >= THM_WINDS ? THM_VIEW_WAVE : THM_VIEW_BASS;
    if (!on && s.away <= 0) { q.lifts = 0; return; } const float near_ = 1 - std::exp(-9 * d);
    if (on && s.away <= 0) q.look = k.look, q.stand = k.stand; else if (on) q.look = q.look + (k.look - q.look) * near_, q.stand = q.stand + (k.stand - q.stand) * near_;      /* the one right behind the other: no jump */
    if (on) { q.over = k.over; if (wave) { q.under = place(s.veh) - V3{ 0, 0, 3.5f }; q.slope = { 0, 0, 1 }; } else { q.under = q.ground; q.slope = q.up_.z > .5f ? q.up_ * (1 / q.up_.z) : V3{ 0, 0, 1 }; } }
    s.away = d > 5 ? 0 : lim(s.away + d / (on ? k.in : -.7f), 0, 1); if (!person(s.veh)) return; const float x = smooth(s.away);
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        const uint32_t c = CAMERAS + 0x24A0u * i, at = vm_read8(c + 0x21u), view = rd(c + 0x174u); if (rd(c - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(c + 0x20u) || rd(BY_PLAYER + 4 * at) != s.veh || view < 1 || (view > 3 && view != 5)) continue;
        const uint32_t row = 0xF382B8u + 0xC0u * rd(s.veh + 0x6Cu) + 0x18u * view; const V3 to = rv(row) + q.look * x; V3 from = rv(row + 0xC) + q.stand * x;
        Pose e{ rv(c + 0x220), rv(c + 0x230), rv(c + 0x240), rv(c + 0x250) }; if (len(e.x) < .5f || len(e.y) < .5f || e.z.z < .5f || len(e.p - place(s.veh)) > 25) e = { unit(flat(side(s.veh))), unit(flat(front(s.veh))), { 0, 0, 1 }, place(s.veh) };
        const V3 eye = e.p + e.x * from.x + e.y * from.y + e.z * from.z, r = eye - q.under; const float need = lim(q.over - r.z - q.slope.x * r.x - q.slope.y * r.y, 0, 14);
        q.lifts += (need - q.lifts) * (1 - std::exp(-(need > q.lifts ? 14.f : 4.f) * d)); from.z += q.lifts * x / e.z.z; wv(c + 0x120, to); wv(c + 0x130, from); }
}
/* ---- to the renderer ---- said anew as show_five is: when a frame starts, when the rules have worked, and as he is drawn */
void thm_show()
{
    static int after; static rsx_waves a; a.waves = a.towers = 0;
    for (const auto& w : s_thm_sounds) if (w.of && a.waves < RSX_WAVES) {
        rsx_wave& o = a.wave[a.waves++]; o = {}; a3(o.at, w.at); a3(o.way, w.way); o.half[0] = THM_HALF; o.half[1] = THM_WIDE; o.run = THM_RUN; o.high = THM_TALL - 1; o.age = w.age; o.seed = w.seed; std::memcpy(o.ground, w.ground, sizeof o.ground); for (int r = w.rows; r < RSX_WAVE_ROWS; r++) std::memcpy(o.ground + r * RSX_WAVE_COLS, o.ground + (r - 1) * RSX_WAVE_COLS, sizeof(float) * RSX_WAVE_COLS); std::memcpy(o.reach, w.reach, sizeof o.reach);
        for (int n = 0; n < (w.second ? 2 : 1); n++) { o.front[n] = w.front[n]; o.speed[n] = THM_FAST[n]; o.strength[n] = (1 - smooth((w.front[n] - THM_RUN + 25) / (n ? 60.f : 40.f))) * lim((w.front[n] - THM_BEGINS - (n ? w.from : 0.f)) / 9, 0, 1); } }
    for (const auto& s : s_all) if (s.veh && s.car == THUMPER && find(s.veh) && body(s.veh) && a.towers < RSX_TOWERS) { const Thm& q = s_thm[slot_of(s)]; if (q.v != s.veh || q.out + q.dust <= 0) continue;
        rsx_tower& o = a.tower[a.towers++]; o = {}; const uint32_t v = s.veh; const Pose p = pose_of(v); a3(o.at, p.p); a3(o.x, p.x); a3(o.y, p.y); a3(o.z, p.z); o.out = q.out; o.pump = q.pump; o.level = q.level; o.kick = q.kick; o.dust = q.dust; o.ground = -3.5f; o.age = q.age; o.seed = player(v) * 7919u + 11; }
    if (a.waves + a.towers > 0) after = 14; if (after > 0) { after--; s_thm_seen = rsx_live_draw_wave(rd(FRAME), &a) != 0; }
}
/* Only for the eye, behind the physics: in the breath he stands on three wheels (the front left one is up), and the bass makes him tremble, and so do the towers on his back. */
void thm_drawn(Game&, Special& s)
{
    Thm& q = thm_of(s); const uint32_t v = s.veh, o = body(v); if (!o) return;
    if ((q.clock >= 0 || q.level > .02f) && alive(v) && !s.turned) {
        const float shakes = q.clock < 0 ? 1.3f * q.level : q.still ? .25f * q.lean : lim(q.clock * 2, 0, 1), t = q.clock < 0 ? q.age : q.clock, lift = .32f * q.lean + .035f * shakes * std::sin(t * 173), a = 17 * .0174533f * q.lean + .006f * shakes * std::sin(t * 131);
        for (uint32_t i = 0; i < 16; i++) s.straight[i] = rd(o + 0x10 + 4 * i);
        const Pose p = pose_of(v); const V3 pin = out_there(v, THM_WHEEL[1] - V3{ 0, 0, THM_TYRE }), n = unit(pin - out_there(v, THM_WHEEL[2] - V3{ 0, 0, THM_TYRE })), z = p.z; const float sign = dot(cross(n, out_there(v, THM_WHEEL[0]) - pin), z) > 0 ? 1.f : -1.f, c = std::cos(a), i = std::sin(a) * sign;
        const auto round = [&](V3 r) { return r * c + cross(n, r) * i + n * (dot(n, r) * (1 - c)); }; wv(o + 0x10, round(p.x)); wv(o + 0x20, round(p.y)); wv(o + 0x30, round(p.z)); wv(o + 0x40, pin + round(p.p - pin) + z * lift, 1); s.turned = true; }
    if (q.out > 0) thm_show();      /* so the towers sit on the car as it is drawn now */
}

/* The trunk opens before the towers come: the four outer flaps of the lid that the missiles have (a tool of ours), by the first third of their clips: the flaps stand open, the launchers are still down in their wells. A weapon that is chosen keeps its own. */
void thm_late(ppu_context* ctx, Game&, Special& s, float)
{
    Thm& q = thm_of(s); const uint32_t v = s.veh, list = v + 0x168u; if (q.v != v || (q.lids <= 0 && !q.lids_on)) return; q.lids_on = q.lids > 0;
    const uint32_t at = rd(list + 8), n = rd(list + 4), has = at < n && at < 24 ? rd(list + 0x20u + 4 * at) - v : 0; constexpr struct { int clip; uint32_t a, b; } LID[] = { { 51, 0x6C0, 0 }, { 52, 0x510, 0 }, { 53, 0x870, 0xA20 }, { 54, 0xEC0, 0 } };
    bool ok = true; for (const auto& l : LID) if (!has || (has != l.a && has != l.b)) ok &= tm_newcar_clip(ctx, v, l.clip, .30f * q.lids);
    static int said; if (said < 3 && q.lids_on) { said++; tell("Thumper of player %u: his trunk %s", player(v), ok ? "opens" : "has no flaps"); }
}
/* ---- once a frame ---- */
void thm_on(Game& f, float d)
{
    for (auto& w : s_thm_waves) if (w.of) thm_runs(f, w, d); for (auto& q : s_thm_flips) if (q.v) thm_flip(f, q, d); for (auto& w : s_thm_sounds) if (w.of) thm_sounds(f, w, d); for (auto& r : s_thm_rides) if (r.v) thm_rides(f, r, d);
    for (auto& s : s_all) if (s.veh && s.car == THUMPER) { thm_towers(s, thm_of(s), d); const V3 p = place(s.veh); const float l[3] = { p.x, p.y, p.z }; tm_beat_frame(s.veh, l); } tm_beat_time(d); thm_show();
}
void thm_draw(rsx_five& o)
{
    for (const auto& w : s_thm_waves) if (w.of) {
        const ThmRing& k = THM_RING[w.kind]; const float x = w.front / k.reach, far_ = lim(x, 0, 1) * (w.kind == 2 ? 1.f : .5f), gone = lim((x - .85f) / .25f, 0, 1); if (gone >= 1) continue;      /* a beat gets wider and brighter on its way out: at 100 ft it must be seen as well as at 20 */
        rsx_ring* r = more(o.ring, o.rings); if (!r) break; a3(r->at, w.at); a3(r->up, w.up); r->radius = w.front; r->width = k.width * (1 + .3f * far_); r->high = k.stands * (1 - .5f * gone); r->strength = (1 - gone * gone) * (w.kind == 2 ? w.k : 1) * (1 + .5f * far_); r->age = w.age; a3(r->rgb, k.rgb * (1 + .6f * far_)); r->seed = w.seed; r->kind = 0; }
    /* what they leave: the road is broken, and its cracks glow for a second and a half. Where the next beat of the same car has gone over them only its own are left */
    for (const auto& w : s_thm_waves) if (w.of) {
        float over = 1; for (const auto& n : s_thm_waves) if (n.of == w.of && n.kind > w.kind && n.age < w.age) over = std::min(over, 1 - smooth(n.age / .3f)); if (over <= 0) continue;
        const ThmRing& k = THM_RING[w.kind]; rsx_ring* r = more(o.ring, o.rings); if (!r) break; a3(r->at, w.at); a3(r->up, w.up); r->radius = k.runs * w.age; r->width = k.reach; r->high = 0; r->strength = over * (w.kind == 2 ? w.k : .7f); r->age = w.age; a3(r->rgb, k.rgb); r->seed = w.seed; r->kind = 4; }
    /* the light under a lowrider: a pink line on the road round him, that beats with the bass */
    for (const auto& q : s_thm) if (q.v && q.clock >= 0 && q.clock < THM_RING[2].at + .1f && alive(q.v)) if (rsx_ring* r = more(o.ring, o.rings)) {
        float beats = 0; for (int i = 0; i < 2; i++) if (const float t = q.clock - THM_RING[i].at; t > 0) beats += std::exp(-6 * t); const float t = q.clock, k = (q.still ? .55f : .45f + .55f * lim(t / .5f, 0, 1)) * (1 - smooth((t - THM_RING[2].at) / .1f));
        const V3 at = q.ground; a3(r->at, at); a3(r->up, q.up_); r->radius = 6.6f + 1.6f * beats + .25f * std::sin(t * 44); r->width = 1.8f; r->high = 0; r->strength = std::min(k + .4f * beats, 1.f); r->age = t; a3(r->rgb, V3{ 2.6f, .35f, 1.7f }); r->seed = q.v; r->kind = 0; }
}
void thm_gone(Game& f, uint32_t v)
{
    for (auto& q : s_thm) if (q.v == v) q = Thm{}; for (auto& q : s_thm_flips) if (q.v == v) q = ThmFlip{}; for (auto& q : s_thm_rides) if (q.v == v) q = ThmRide{}; for (auto& w : s_thm_waves) if (w.of == v) w = ThmWave{};
    for (auto& w : s_thm_sounds) if (w.of == v) { if (w.loop) hush(f, five_point(THUMPER, (uint32_t)(&w - s_thm_sounds))); w = ThmSound{}; }
}
void thm_prepare() { rsx_live_draw_five_prepare(); rsx_live_draw_quakes_prepare(); rsx_live_draw_wave_prepare(); }
/* The computer driver: is there use in it now? next: 0 the bass, 1 the wave. The bass takes a second and a half to its best blow: he has to be still near then. */
bool thm_worth(Game& f, const Special& s, const Man&, const Sight& o, int next, float& hold)
{
    hold = 0; if (next > 1) return false;
    if (next) { const V3 y = unit(flat(front(s.veh))), r = flat(o.r) + flat(o.vel - speed(s.veh)) * THM_WINDS_TIME + flat(o.vel) * (o.l / THM_FAST[0]); const float there = dot(r, y), off_ = std::fabs(cross(y, r).z); return o.l > 22 && there > 20 && there < 180 && off_ < .8f * thm_half(there) && std::fabs(o.r.z) < 12 + .12f * o.l && free_line(f, place(s.veh) + V3{ 0, 0, 6 }, place(o.v) + V3{ 0, 0, 4 }); }      /* still before him when it gets there */
    int near_ = 0; each_car([&](uint32_t v) { near_ += enemy(s.veh, v) && len(place(v) - place(s.veh)) < 70; }); return near_ > 1 || (o.l < 60 && flees(o) < 85 && std::fabs(o.pace) < 90);
}
constexpr Kind THM_KIND = {
    .says = "Thumper", .ready = THM_READY, .reach = 110, .has = thm_has, .enter = thm_enter, .tick = thm_tick, .input = thm_input, .aim = thm_aim, .word = thm_word, .may = thm_may, .placed = thm_placed,
    .follows = 1, .look = thm_look, .late = thm_late, .free_shot = 3, .drawn = thm_drawn,
    .on = thm_on, .frame = thm_show, .draw = thm_draw, .gone = thm_gone, .prepare = thm_prepare,
    .worth = thm_worth, .rear = false };      /* the times and distances of the computer drivers are Minion's (the defaults) */

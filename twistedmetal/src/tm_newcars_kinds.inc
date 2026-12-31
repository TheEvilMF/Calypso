// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- the kinds of special attacks, one row each (part of tm_newcars_special.cpp; what the names mean: struct Kind there) ----
 * The six older cars; the rows of cars 929 to 933 stand at the end of their own files: DKT_KIND, PZB_KIND, SPE_KIND, THM_KIND, WWD_KIND. */
bool on_use(const Special& s, uint32_t type) { return s.st >= LINK_A && (type == T_ARC || type == T_WIND); }      /* these three hit only while they run */
uint32_t old_word(const Special& s, uint32_t type) { return !on_use(s, type) ? 0 : word(type == T_ARC ? (s.st >= CHARGE ? SURGE : STATIC_FIELD) : s.st == DEVIL ? DUST_DEVIL : s.st >= CYCLONE ? TWISTING : TORNADO); }
uint32_t c8_aim(Game& f, const Special& s, bool alt, bool rear) { return s.st == CHARGE ? nearest(f, s.veh, SURGE_REACH, SURGE_CONE, s.rear ? -1.f : 1.f) : alt ? nearest(f, s.veh, SURGE_REACH, SURGE_CONE, rear ? -1.f : 1.f) : nearest(f, s.veh, LINK_REACH); }
void slam_joints(ppu_context* ctx, Game&, Special& s, float d) { int clip = 0; float phase = 0; slam_clip(s, clip, phase); tm_newcar_loader(ctx, s.veh, d, clip, phase); }
void storms_frame() { static int after; bool any = false; for (const auto& w : s_tornado) any |= w.of != 0; if (any) after = 8; if (after > 0) { after--; show_storms(); } }

constexpr Kind C8_KIND = {
    .says = "Crazy 8", .reach = LINK_REACH,
    .has = [](int st) { return st >= LINK_A && st <= BURST_WEAK; },
    .enter = [](Game& f, Special& s, int) { c8_enter(f, s); }, .tick = c8_tick, .input = c8_input, .aim = c8_aim, .word = old_word,
    .may = [](Game& f, Special& s, int st, uint32_t target) { return !(st == CHARGE ? target > 1u : st >= LINK_A && object(f, target) == s.veh); },      /* CHARGE: 0 ahead, 1 to the rear; the lightning never goes to his own car */
    .again = [](Game& f, Special& s) { surge(f, s); }, .held = [](int st) { return st == CHARGE; }, .follows = 0,
    .late = [](ppu_context*, Game& f, Special& s, float) { if (s_drivers) measured(f, s.veh); },
    .gauge = [](const Special& s) { return s.st == CHARGE ? lim(s.t / MAX_FROM, 0, 1) : 0; },
    .worth = c8_worth, .rear = false, .busy = [](int st) { return st == CHARGE; },
    .rest = 1, .alone = 2.2f, .from = 260, .longer = 1, .ease = { .8f, 1.8f, 2 }, .much = { 46, 52, 55 } };      /* his field reaches far enough without taking the wheel often */
constexpr Kind YJ_KIND = {
    .says = "Yellow Jacket", .reach = STAR_REACH,
    .has = [](int st) { return st >= LINK_A && st <= RAMMED; },
    .enter = yj_enter, .tick = yj_tick, .input = yj_input, .aim = [](Game& f, const Special& s, bool alt, bool) { return alt ? 0u : nearest(f, s.veh, STAR_REACH, STAR_CONE); }, .word = old_word,
    .held = [](int st) { return st == READY || st == HOLD; }, .follows = 0,
    .shows = [](const Special& s) { return s.st == READY; }, .gauge = [](const Special& s) { return s.st == HOLD ? lim(s.t / HOLD_MAX, 0, 1) : 0; }, .free_shot = 1,
    .worth = yj_worth, .busy = [](int st) { return st == HOLD; },
    .rest = 2.7f, .alone = 2.5f, .from = 260, .longer = 1, .ease = { 1.1f, 1.5f, 1.8f }, .much = { 40, 34, 24 } };      /* hits with every use; his other weapons and his weight do most of it */
constexpr Kind TW_KIND = {
    .says = "Twister", .reach = SPIN_REACH,
    .has = [](int st) { return st >= LINK_A && st <= DEVIL; },
    .enter = [](Game& f, Special& s, int) { tw_enter(f, s); }, .tick = tw_tick, .input = tw_input, .aim = [](Game& f, const Special& s, bool alt, bool) { return alt ? nearest(f, s.veh, CYC_AHEAD + CYC_REACH, .8f) : nearest(f, s.veh, SPIN_REACH); }, .word = old_word,
    .again = [](Game& f, Special& s) { tap(f, s); }, .off = blow_out, .look = look_far,
    .on = storms_on, .frame = storms_frame, .gone = [](Game&, uint32_t v) { for (auto& q : s_tornado) if (q.of == v) q = {}; }, .prepare = rsx_live_draw_storms_prepare,
    .worth = tw_worth, .busy = [](int st) { return link(st) || st == CYCLONE; },
    .rest = 1.4f, .alone = .25f, .from = 340, .longer = 1.6f, .ease = { 1.2f, 1.4f, 1.4f }, .much = { 42, 42, 40 } };      /* has to come close first */
constexpr Kind DG_KIND = {
    .says = "Dragula", .reach = SKULL_MOST + WHIP,
    .has = [](int st) { return st >= SKULL && st <= TURBINE; },
    .enter = dg_enter, .tick = dg_tick, .input = dg_input, .aim = [](Game& f, const Special& s, bool alt, bool rear) { return alt ? 0u : skull_prey(f, s, rear); },
    .word = [](const Special& s, uint32_t type) { return on_use(s, type) ? word(s.st == TURBINE ? HELL_TURBINE : SOUL_DRAGGER) : 0u; },
    .may = skull_may, .placed = [](int st) { return st >= SKULL && st <= BURSTS; }, .runs_on = [](int was, int st) { return was == SKULL && st == DRAG; }, .follows = 3, .look = look_far,
    .shows = [](const Special& s) { return s.st == TURBINE && !s.over; }, .free_shot = 1,
    .on = skulls_on, .frame = skulls_frame, .gone = [](Game&, uint32_t v) { no_skull(v); }, .prepare = rsx_live_draw_skulls_prepare,
    .worth = dg_worth, .busy = [](int st) { return st == TURBINE; },
    .rest = 1.6f, .alone = 1.6f, .from = 320, .longer = 1.2f, .ease = { 1.1f, 1.5f, 1.7f }, .much = { 44, 42, 40 } };      /* wants him ahead */
constexpr Kind SL_KIND = {
    .says = "Mr. Slam",
    .has = [](int st) { return st >= S_LUNGE && st <= S_DROP; },
    .enter = sl_enter, .tick = sl_tick, .input = sl_input, .aim = [](Game& f, const Special& s, bool alt, bool) { return alt ? nearest(f, s.veh, 120, .93f) : nearest(f, s.veh, 50, .9f); },
    .word = [](const Special& s, uint32_t type) { return on_use(s, type) ? word(s.st == S_FIST || s.st == S_ROAD ? ROAD_BREAKER : GRAND_SLAM) : 0u; },
    .may = [](Game&, Special& s, int st, uint32_t target) { return slam_may(s, st, target); }, .placed = [](int st) { return st == S_ROAD; }, .runs_on = [](int was, int st) { return was >= LINK_A && st >= LINK_A; }, .look = look_far, .late = slam_joints,
    .on = slams_on, .frame = quakes_frame, .gone = [](Game&, uint32_t v) { no_slam(v); }, .prepare = rsx_live_draw_quakes_prepare,
    .worth = sl_worth, .rear = false, .busy = [](int st) { return st == S_LUNGE; } };      /* he has to come close, and straight */
constexpr Kind MN_KIND = {
    .says = "Minion",
    .has = [](int st) { return st >= M_RIDE && st <= M_STAR; },
    .enter = mn_enter, .tick = mn_tick, .input = mn_input, .aim = [](Game& f, const Special& s, bool alt, bool) { return nearest(f, s.veh, alt ? 260.f : 300.f); },
    .word = [](const Special& s, uint32_t type) { return type == T_WIND ? mn_word(s) : 0u; },      /* his riders and his mark hit long after the use is over */
    .may = [](Game&, Special& s, int st, uint32_t) { return mn_may(s, st); }, .placed = [](int st) { return st == M_STAR; }, .follows = 0, .look = mn_look, .late = turret,
    .on = minions_on, .frame = minions_frame, .gone = no_minion, .prepare = rsx_live_draw_riders_prepare,
    .worth = [](Game& f, const Special& s, const Man&, const Sight& o, int next, float& hold) { hold = 0; return mn_worth(f, s, o.v, o.l, next); } };

constexpr Kind KINDS[KINDS_] = { C8_KIND, YJ_KIND, TW_KIND, DG_KIND, SL_KIND, MN_KIND, DKT_KIND, PZB_KIND, SPE_KIND, THM_KIND, WWD_KIND };      /* in the order of the enum: what they do once a frame, they do in this order */
constexpr bool whole() { for (const Kind& k : KINDS) if (!k.says || !k.has || !k.enter || !k.tick || !k.input || !k.aim || !k.word || !k.worth) return false; return true; } static_assert(whole(), "a kind without one of the functions it must have");
const Kind& kind_of(const Special& s) { return KINDS[s.car]; }
void forget(Game& f, uint32_t v) { for (const Kind& k : KINDS) if (k.gone) k.gone(f, v); }      /* a car goes away, or a new one takes its place */
bool s_ready;      /* TM_NEWCAR_READY=1, only in our own builds: every kind counts as built (Kind::ready) */

/* ---- who passes through everybody (Kind::passes) ---- */
int s_ghosts;      /* so many now */
bool passes(const Special& s) { const auto p = s.veh ? kind_of(s).passes : nullptr; return p && find(s.veh) && alive(s.veh) && p(s); }
bool ghost(uint32_t v) { const Special* s = find(v); return s && passes(*s); }
bool ghosts_touch(uint32_t a, uint32_t b)      /* these two bodies: such a one, and another car? */
{
    for (const auto& s : s_all) if (passes(s)) if (const uint32_t is = rigid(s.veh); is == a || is == b) { bool car = false; each_car([&](uint32_t v) { car |= v != s.veh && rigid(v) == (is == a ? b : a); }); if (car) return true; }
    return false;
}

/* ---- the forms of rsx_five.h ---- */
/* Said anew three times: when a frame starts (then the game may be paused), when the rules have worked, and as each car is drawn, behind the physics: so the forms sit on the cars. Some frames longer than there are any. */
void show_five()
{
    rsx_five a; a.rings = a.cuts = a.strands = a.ghosts = a.swarms = 0; for (const Kind& k : KINDS) if (k.draw) k.draw(a);
    s_five_on = a.rings + a.cuts + a.strands + a.ghosts + a.swarms + a.columns + a.coats > 0; if (s_five_on) s_five_after = 14; if (s_five_after > 0) s_five_seen = rsx_live_draw_five(rd(FRAME), &a) != 0;
}

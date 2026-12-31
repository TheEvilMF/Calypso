// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Minion's two specials (part of tm_newcars_special.cpp, behind tm_newcars_minion.inc) ---- our notes says what they are, GAME_LOOK.md how they are drawn.
 *   Four Horsemen      the turret swings to the nearest enemy, four shots; out of each a horseman of fire that rides the street down into him: white, red, black, Death.
 *   Mark of the Beast  (alternate) one shell straight up; under the enemy a pentagram burns itself into the road, and 1.2 s after its first line hell opens there.
 * WHO DECIDES. The PC of Minion's driver: that he fires, at whom, and where the mark lies (its place goes out in the three words of message 0x5B, its word is the way one point of the star shows). Every PC works out the rest by its own
 * clock from the message on: shots, the ways of the riders, where the mark stands in its time, whom they meet. The PC of the victim takes his points.
 * What has left the barrel no longer belongs to the car: a dead or frozen Minion's riders ride on and his mark opens; what he has not fired yet is not fired.
 * Who is not hurt: the driver, his team mates, whoever has his shield up (the points and the throw). By time, never by picture. While the game is paused everything stands still and stays drawn. */
#include "rsx_riders_path.h"
constexpr float SHOT_AT[4] = { .40f, .78f, 1.16f, 1.75f }, AIMED = .34f /* the turret stands */, VOLLEY = 2.2f /* the whole use */, RIDE_DMG[4] = { 12, 12, 12, 24 }, RIDE_BY[4] = { 6, 6, 6, 12 }, BY_NEAR = 10 /* ft from the hit to his side */, RIDE_FAST = 230, RIDE_FAR = 400, RIDE_TURN = .698f /* 40 degrees a second */, RIDE_REACH = 300,
                MARK_AT = .7f, MARK_SUCKS = 1.7f, MARK_OPENS = 1.9f, MARK_SHUTS = 2.9f, MARK_GONE = 9, MARK_WIDE = 18, MARK_HIGH = 90, MARK_REACH = 260, MARK_AHEAD = 70, MARK_DMG[2] = { 60, 40 } /* middle, edge */, MARK_UP[2] = { 25, 35 }, MARK_PUSH = 35 /* ft round the ring */;
constexpr V3 MUZZLE[2] = { mn_big(0, 11.8f, 5.05f), mn_big(0, 11.8f, 4.26f) }, PIPE = mn_big(2.72f, -7.12f, 7.31f);      /* the car's space, turret ahead, barrels level; the mouths of the exhausts */
constexpr uint32_t MN = 0x00EE9400u /* ..EE97FF, REGISTER.md 4: free for the cars */, MN_WORDS = MN, MN_RIDER = MN + 0x80 /* a point for each rider: his noise goes with him */, MN_MARK = MN + 0x140 /* two for each mark: its middle, the shell */;
/* Sounds of the program by their records; all of them come out in every map (audio.md 13). */
constexpr uint32_t A_SERVO = HYDRAULICS, A_THUMP = 0x19483E8u /* swt_shockwave_launch */, A_SLAB = 0x1947A48u /* tank_car_slam_launch_hit_ground */, A_ROCKET = 0x1946468u /* rpg_launch */, A_AXEL = 0x19454A8u /* axel_shockwave_launch */, A_FIREWAVE = 0x1944CC8u, A_BOMB = 0x192865Cu /* weapon-re-bomb-stg2-explode */,
                   A_SCREAM = 0x1944E88u /* COFFIN-LNCH */, A_SCREAM_HIT = 0x1944ED8u /* COFFIN-EXPLO-NEAR */, A_HOOF = 0x1944F28u /* COFFIN-BOUNCE */, A_FIRE = 0x1945614u /* fireball_thrust_lp */, A_HIT = 0x1942238u /* missile-power-explode-near */, A_CRUSH = 0x19452E8u /* axel_crush_explo */, A_DEEP = 0x1942194u /* weapon-napalm-thrust-lp */, A_GROWL = 0x1928B84u /* axel_shockwave_charge_lp */,
                   A_BREATH = 0x1928B98u /* axel_shockwave_power_down */, A_LIT = 0x1945588u /* fireball_launch */, A_GRIND = 0x1928B34u /* tank_car_crush_grind_lp */;
struct Volley { uint32_t v, prey, him /* its car, this frame */, seed; int shots; float t, pipes /* so long fire comes out of them */, from[2] /* the turret when it began */, swing, seen, bright; bool on, aims, clank; V3 look; int said; } s_volley[SLOTS];      /* what one Minion fires; and his camera: how far it is turned, how long it still looks there */
struct Rider { bool on, aimed, air; uint32_t of, prey, seed, had, fire; int which, beats; float age, land, gone /* < 0: not */, look, slope[2], fall, dust; V3 from, to, at, way, up; } s_riders[12];
struct Mark { bool on, placed, open; uint32_t of, prey, seed, had, pushed; float t, yaw, roof; V3 at, up, from; int stones; uint32_t loop[4]; float loud; } s_marks[4];
rsx_muzzle s_muzzles[12]; rsx_hit s_hits[12]; int s_nmuzzles, s_nhits; bool s_riders_seen, s_marks_seen;      /* seen: the renderer draws them */

Volley& volley(const Special& s) { Volley& q = s_volley[slot_of(s)]; if (q.v != s.veh) { q = Volley{}; q.v = s.veh; q.said = -1; } return q; }
uint32_t mn_word(const Special& s) { return MN_WORDS + 0x40u * (volley(s).said == 1); }
void mn_words() { static const char* const W[2] = { "Four Horsemen", "Mark of the Beast" }; if (vm_read16(MN_WORDS + 0x40u) == 'M') return; for (uint32_t i = 0; i < 2; i++) { uint32_t a = MN_WORDS + 0x40u * i; const char* t = W[i]; do vm_write16(a, (uint16_t)(uint8_t)*t), a += 2; while (*t++); } }
void mn_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) volley(*s).said = what; mn_words(); hurt(f, from, v, T_WIND, points, at); }
void a3(float (&a)[3], V3 v) { a[0] = v.x; a[1] = v.y; a[2] = v.z; }
V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
float smooth(float x) { x = lim(x, 0, 1); return x * x * (3 - 2 * x); }
uint32_t mn_sound(uint32_t rec) { return rd(rec) == 0xCFB104u ? rec : CRUSH_BANG; }      /* the shots' own table is filled by the program's first shot */
void bang(Game& f, uint32_t who, uint32_t rec, V3 at, float loud, float bend) { noise_at(f, who, mn_sound(rec), at, loud, bend); }
uint32_t loop_on(Game& f, uint32_t who, uint32_t rec, uint32_t point, float loud, float bend) { const uint32_t fx = noise(f, who, mn_sound(rec), point, false); if (fx) louder(f, fx, loud, bend); return fx; }
void loop_set(Game& f, uint32_t& fx, uint32_t rec, float loud, float bend) { if (!fx) return; if (const uint32_t is = rd(fx + 4); is != rec && is != rec + 0x14 && is != CRUSH_BANG) { fx = 0; return; } louder(f, fx, loud, bend); }      /* it has ended, and another sound has its place */
void hush(Game& f, uint32_t point) { f.go(0x629DFCu, { SOUNDS, point, 0 }); }
/* The turret's place in the car's space -> the world: the mouth of a barrel, and where it points. */
V3 on_turret(uint32_t v, V3 p, float yaw, float up_) { p = about_x(p, T_PIN, up_); const float a = yaw * .0174533f, c = std::cos(a), s = std::sin(a); return { c * p.x - s * p.y, s * p.x + c * p.y, p.z }; (void)v; }
V3 muzzle(uint32_t v, int barrel, V3* way = nullptr) { const Turret& t = turret_of(v); const V3 a = on_turret(v, MUZZLE[barrel & 1], t.yaw, t.up), b = on_turret(v, MUZZLE[barrel & 1] - V3{ 0, 5 * MINION_BIG, 0 }, t.yaw, t.up); if (way) *way = unit(out_there(v, a) - out_there(v, b)); return out_there(v, a); }
void hill_at(Game& f, V3 p, float wide, V3& up_) { Ground g; const auto by = [&](V3 e) { return ground(f, p + e, 16, g) && !g.moves && std::fabs(g.z - p.z) < .7f * wide ? g.z : p.z; }; const float x = by({ wide, 0, 0 }) - by({ -wide, 0, 0 }), y = by({ 0, wide, 0 }) - by({ 0, -wide, 0 }); up_ = unit(V3{ -x, -y, 2 * wide }); }

/* ---- to the renderer: every frame while a Minion is in the match ---- */
void show_minions()
{
    rsx_rider r[12]; int n = 0; for (const auto& k : s_riders) if (k.on) { rsx_rider& q = r[n++]; q = {}; a3(q.at, k.at); a3(q.way, k.way); a3(q.up, k.up); q.age = k.age; q.gone = lim(k.gone, 0, 1); q.which = k.which; q.seed = k.seed; }
    rsx_mark m[4]; int o = 0; for (const auto& k : s_marks) if (k.on) { rsx_mark& q = m[o++]; q = {}; a3(q.at, k.at); a3(q.up, k.up); a3(q.from, k.from); q.heading = k.yaw; q.radius = MARK_WIDE; q.shell = k.t; q.drawn = lim((k.t - MARK_AT) / 1.f, 0, 1); q.suck = lim((k.t - MARK_SUCKS) / .2f, 0, 1); q.burst = k.t - MARK_OPENS; q.cool = lim((k.t - 2.9f) / 6.1f, 0, 1); q.roof = k.roof; q.seed = k.seed; }
    rsx_followed w[4]; int e = 0; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {      /* each view of this PC behind a car (+0x150 its place in the world, +0x21 whom it follows): he who is hit sees his own car before the fire */
        const uint32_t cam = CAMERAS + 0x24A0u * i, at = vm_read8(cam + 0x21u), v = at < TM_DRIVERS && rd(cam - 0x1E30u + 0x24A0u) == 1 ? rd(BY_PLAYER + 4 * at) : 0; if (v) { a3(w[e].eye, rv(cam + 0x150u)); a3(w[e++].car, place(v)); } }
    rsx_live_draw_followed(rd(FRAME), w, e);
    s_riders_seen = rsx_live_draw_riders(rd(FRAME), r, n, s_muzzles, s_nmuzzles, s_hits, s_nhits, nullptr, 0) != 0; s_marks_seen = rsx_live_draw_marks(rd(FRAME), m, o) != 0;
}
bool minion_here() { for (const auto& s : s_all) if (s.veh && s.car == MINION) return true; return false; }
void minions_frame() { static int after; if (minion_here()) after = 14; if (after > 0) { after--; show_minions(); } }

/* ---- the horsemen ---- */
template <class T> T& room_for(T (&a)[12], int& n) { if (n == 12) { for (int i = 1; i < 12; i++) a[i - 1] = a[i]; n--; } T& q = a[n++]; q = T{}; return q; }
void rider_ends(Game& f, Rider& r) { hush(f, MN_RIDER + 16u * (uint32_t)(&r - s_riders)); r = Rider{}; }
void rider_strikes(Game& f, Rider& r, V3 at, uint32_t v)      /* v: whom he has met, 0: a wall, the road */
{
    Ground g; if (ground(f, at, 30, g)) at.z = g.z; const bool death = r.which == 3; const uint32_t me = r.of; const V3 way = flat(r.way); rsx_hit& h = room_for(s_hits, s_nhits); a3(h.at, at); a3(h.up, r.up); h.strength = death ? 1.f : .8f; h.which = r.which; h.seed = r.seed;
    if (Special* s = find(me)) { volley(*s).said = 0; mn_words(); } hurt_things(f, me, at + V3{ 0, 0, 4 }, BY_NEAR, T_WIND, RIDE_DMG[r.which]);
    each_car([&](uint32_t c) {
        if (!enemy(me, c)) return; V3 out = place(c) - at; const bool direct = c == v; if (!direct && (len(flat(out)) > BY_NEAR + half_of(c, unit(flat(out))) || std::fabs(out.z) > 14 || !(free_line(f, at + V3{ 0, 0, 5 }, place(c) + V3{ 0, 0, 2 }) || object(f, vm_read16(f.local(0) + 0x2Au))))) return;
        mn_hurt(f, me, c, 0, direct ? RIDE_DMG[r.which] : RIDE_BY[r.which], at - way * 6); if (rf(c + V_SHIELD) > 0) return; burn(f, c, me, 0); rumble(f, c); shake(f, c, direct ? death ? 1.3f : .8f : .4f); if (hangs(c)) return;
        const float k = (direct ? 1.f : .5f) * (too_heavy(c) ? .45f : 1.f) * (death ? 2.1f : 1.f); out = direct ? way : unit(flat(out)); move(f, c, speed(c) + out * (13 * k) + V3{ 0, 0, 8 * k }, turning(c) + cross(V3{ 0, 0, 1 }, out) * (.7f * k) + V3{ 0, 0, (direct ? .5f : .3f) * k * (r.which & 1 ? 1.f : -1.f) }); });
    if (v) noise(f, me, CAR_HARD, body(v) + 0x40, true); const V3 a = at + V3{ 0, 0, 5 };
    if (r.which == 0) { bang(f, me, A_HIT, a, 1.4f, -.2f); bang(f, me, A_THUMP, a, .8f, .2f); } else if (r.which == 1) { bang(f, me, A_CRUSH, a, 1.3f, -.3f); bang(f, me, A_THUMP, a, .8f, -.3f); } else if (r.which == 2) { bang(f, me, A_SCREAM_HIT, a, 1.4f, -.4f); bang(f, me, A_THUMP, a, .8f, -.7f); }
    else { bang(f, me, A_BOMB, a, 1.5f, -.8f); bang(f, me, A_SCREAM_HIT, a, 1.4f, -1); bang(f, me, A_SLAB, a, 1.2f, -1); }
    near_shake(f, at, death ? 1.2f : .6f, death ? 130.f : 80.f); if (!s_riders_seen) { puff(f, 0x14, a, death ? 4.f : 2.6f); puff(f, 0x7E, a, death ? 3.f : 1.8f); puff(f, 0x12, a, death ? 2.6f : 1.6f); puff(f, 0x2A, at + V3{ 0, 0, 1 }, 1.6f); }
    tell("horseman %d of player %u: after %.2f s, %.0f ft from the barrel, %s", r.which, player(me), r.age, len(flat(at - r.from)), v ? "into a car" : "into nobody"); rider_ends(f, r);
}
V3 rider_wants(Game& f, const Rider& r, uint32_t e, float rest)      /* where he will be when the rider is there: who goes straight on is met, who turns hard is not */
{ const V3 q = place(e) + flat(speed(e)) * rest; Ground g; return { q.x, q.y, ground(f, q, 60, g) ? g.z : q.z - 3 }; (void)r; }
void pipes_on(Game& f, Special& s, Volley& q, float secs, float size) { for (int i = 0; i < 2; i++) lasting(f, s, (uint32_t)i, 0x2C, body(s.veh) + 0x10, { PIPE.x * (i ? 1.f : -1.f), PIPE.y, PIPE.z }, size * MINION_BIG); q.pipes = secs; }      /* short: he who drives looks past them at his riders */
void rider_leaves(Game& f, Special& s, Volley& q, int which, float late)
{
    const uint32_t v = s.veh; const int barrel = which & 1; V3 way; const V3 mouth = muzzle(v, barrel, &way), mid = place(v); Ground g; barrel_shot(v, barrel); const float how = which == 3 ? 1.f : .72f; const uint32_t seed = (q.seed * 4u + (uint32_t)which) * 2654435761u | 1u; const uint32_t odd = (seed & ~1u) | (which & 1u);
    rsx_muzzle& z = room_for(s_muzzles, s_nmuzzles); a3(z.at, mouth); a3(z.way, way); z.strength = (.75f + .5f * how) * 2 * MINION_BIG - 1.5f /* the fire is .75 + .5 * strength wide: as wide for his barrels as it was */; z.age = late; z.which = which; z.seed = odd; a3(z.tank, V3{ mid.x, mid.y, ground(f, mid, 14, g) ? g.z : mid.z - 3.5f });
    Rider* k = &s_riders[0]; for (auto& c : s_riders) if (!c.on) { k = &c; break; } else if (c.age > k->age) k = &c; if (k->on) rider_ends(f, *k); Rider& r = *k; r = Rider{}; r.on = true; r.of = v; r.which = which; r.seed = odd; r.gone = -1; V3 out = unit(flat(way));
    r.from = mouth + out * 1.3f; r.from.z = ground(f, V3{ r.from.x, r.from.y, mid.z }, 30, g) ? g.z : mid.z - 3.5f; const uint32_t e = object(f, q.prey);
    if (e) { r.prey = q.prey; r.aimed = true; float rest = len(flat(place(e) - r.from)) / RIDE_FAST; for (int i = 0; i < 2; i++) r.to = rider_wants(f, r, e, alive(e) ? rest : 0), rest = rsx_rider_lands(&r.from.x, &r.to.x, RIDE_FAST); r.land = lim(rest, .12f, RIDE_FAR / RIDE_FAST); }
    if (const V3 w = flat(r.to - r.from); !e || len(w) > RIDE_FAR) { if (e) out = unit(w); r.prey = 0; r.aimed = false; r.to = r.from + out * RIDE_FAR; r.land = RIDE_FAR / RIDE_FAST; }      /* nobody, or too far away: so far he rides, then he comes apart */
    r.at = r.from; r.way = out; r.up = up(v).z > .7f ? up(v) : V3{ 0, 0, 1 }; r.age = late; const uint32_t p = MN_RIDER + 16u * (uint32_t)(k - s_riders); wv(p, r.at + V3{ 0, 0, 6 }, 1);
    switch (which) {      /* four different ones, each heavier */
    case 0: bang(f, v, A_ROCKET, mouth, .8f, -.3f); bang(f, v, A_THUMP, mouth, .8f, .1f); break; case 1: bang(f, v, CRUSH_BANG, mouth, .9f, -.7f); bang(f, v, A_THUMP, mouth, .9f, -.4f); break;
    case 2: bang(f, v, A_FIREWAVE, mouth, 1, -.9f); bang(f, v, A_AXEL, mouth, 1, -.4f); break; default: bang(f, v, A_BOMB, mouth, 1.7f, -.6f); bang(f, v, A_SLAB, mouth, 1.5f, -1); bang(f, v, A_THUMP, mouth, 1.5f, -1); }
    r.fire = loop_on(f, v, A_FIRE, p, which == 3 ? 1.6f : 1.1f, which == 3 ? -1.f : .5f - .5f * (float)which); if (const uint32_t fx = noise(f, v, mn_sound(A_SCREAM), p, false)) louder(f, fx, which == 3 ? 1.5f : .9f, which == 3 ? -1.f : .7f - .5f * (float)which);
    if (on_wheels(v)) speeds(f, v, speed(v) - out * (6 * how) + V3{ 0, 0, 2.2f * how }, turning(v) + cross(out, V3{ 0, 0, 1 }) * (3.4f * how));      /* the whole tank rocks back on its springs */
    q.bright = 1.2f * how; if (s.st >= LINK_A) pipes_on(f, s, q, .09f, .3f + .15f * how); rumble(f, v); shake(f, v, which == 3 ? .6f : .3f); near_shake(f, mouth, .3f * how, 60); if (!s_riders_seen) { puff(f, 0x14, mouth, 3 * how); puff(f, 0x12, mouth, 2 * how); puff(f, 0x51, r.from, 1.5f); }
    tell("horseman %d of player %u leaves: enemy %u, %.0f ft, %.2f s; turret %.0f, barrels %.0f", which, player(v), r.aimed ? player(e) : 99u, len(flat(r.to - r.from)), r.land, turret_of(v).yaw, turret_of(v).up);
    /* A barrel does not stop at a wall: what stands between the tank and its mouth is hit at once. */
    if (!free_line(f, mid + V3{ 0, 0, 5 }, r.from + V3{ 0, 0, 7 }) && !vm_read16(f.local(0) + 0x2Au)) { r.at = rv(f.local(0) + 0x40u) - out * 2; r.at.z = r.from.z; rider_strikes(f, r, r.at, 0); }
}
void rider_rides(Game& f, Rider& r, float d)
{
    const uint32_t point = MN_RIDER + 16u * (uint32_t)(&r - s_riders); r.age += d; const uint32_t e = r.prey && r.gone < 0 ? object(f, r.prey) : 0;
    if (e && alive(e)) {      /* he follows a little */
        const V3 want = rider_wants(f, r, e, std::fmax(r.land - r.age, 0.f)); const V3 a = flat(r.to - r.at), b = flat(want - r.at); const float l = len(a), m = len(b);
        if (l > 5 && m > 1) { float by = std::atan2(a.x * b.y - a.y * b.x, dot(a, b)); by = lim(by, -RIDE_TURN * d, RIDE_TURN * d); const float c = std::cos(by), s = std::sin(by), k = (l + lim(m - l, -90 * d, 90 * d)) / l; r.to.x = r.at.x + (a.x * c - a.y * s) * k; r.to.y = r.at.y + (a.x * s + a.y * c) * k; r.to.z += lim(want.z - r.to.z, -40 * d, 40 * d); } }
    const V3 was = r.at; float at[3], way[3], lean[3]; rsx_rider_way(r.aimed ? r.which : 3, rsx_rider_share(r.age / r.land), &r.from.x, &r.to.x, at, way, lean); V3 p{ at[0], at[1], was.z }; const float step = len(flat(p - was)); r.way = unit(flat(V3{ way[0], way[1], 0 }));
    /* the road under him: along its slope from picture to picture, so no edge jerks him; over a drop he falls */
    const float guess = was.z + (r.air ? 0 : r.slope[0] * step); p.z = guess; Ground g; if (ground(f, p, 70, g) && !(g.z > guess + 6)) { if (g.z < guess - 3 || r.air) { r.air = true; r.fall += 110 * d; p.z = guess - r.fall * d; if (p.z <= g.z) p.z = g.z, r.air = false, r.fall = 0; } else p.z = guess + (g.z - guess) * lim(d * 30, 0, 1); }
    else if (r.gone < 0) { r.air = true; r.fall += 110 * d; p.z = guess - r.fall * d; if (r.fall > 40) r.gone = 0; }
    if ((r.look -= d) <= 0) { r.look = 1.f / 40; Ground h; const V3 across{ r.way.y, -r.way.x, 0 }; const float on = ground(f, p + r.way * 7, 20, h) && std::fabs(h.z - p.z) < 6 ? (h.z - p.z) / 7 : 0, by = ground(f, p + across * 5, 20, h) && std::fabs(h.z - p.z) < 4 ? (h.z - p.z) / 5 : 0; const float k = r.age < .05f ? 1.f : .3f; r.slope[0] += ((r.air ? 0 : on) - r.slope[0]) * k; r.slope[1] += ((r.air ? 0 : by) - r.slope[1]) * k; }
    const V3 across{ r.way.y, -r.way.x, 0 }; const V3 u = unit(V3{ 0, 0, 1 } - r.way * r.slope[0] - across * r.slope[1]); r.up = unit(V3{ lean[0] + u.x, lean[1] + u.y, lean[2] + u.z - 1 }); r.at = p; wv(point, p + V3{ 0, 0, 6 }, 1);
    loop_set(f, r.fire, A_FIRE, (r.which == 3 ? 1.7f : 1.2f) * lim(r.age * 8, 0, 1) * (1 - lim(r.gone, 0, 1)), r.which == 3 ? -1.f : .5f - .5f * (float)r.which);
    static constexpr float BEAT[3] = { 0, .085f, .17f }; while (r.gone < 0 && r.age > .05f + .30f * (float)(r.beats / 3) + BEAT[r.beats % 3]) { bang(f, r.of, A_HOOF, p, (r.beats % 3 == 2 ? 1.1f : .6f) * (r.which == 3 ? 1.4f : 1.f), r.which == 3 ? -1.f : -.5f + .2f * (float)(r.beats % 3)); r.beats++; }      /* gallop: three beats, a breath */
    if (!s_riders_seen && (r.dust -= d) <= 0) { r.dust = .03f; puff(f, 0x14, p + V3{ 0, 0, 5 }, 1.8f); }
    if (r.gone >= 0) { if ((r.gone += d / .35f) >= 1) rider_ends(f, r); return; }
    /* a car on this piece of his way */
    const V3 seg = flat(p - was); const float l = len(seg) + .001f, reach = r.which == 3 ? 4.5f : 3.2f; uint32_t hit = 0; float first_ = 1e9f; const V3 dir = l > .01f ? seg * (1 / l) : r.way;
    each_car([&](uint32_t v) { if (!enemy(r.of, v)) return; const V3 o = flat(place(v) - was); const float along = dot(o, dir), off_ = std::fabs(o.x * dir.y - o.y * dir.x), high = place(v).z - p.z; if (along + half_of(v, dir) * .8f < 0 || along - half_of(v, dir) * .8f > l || off_ > reach + .85f * half_of(v, V3{ dir.y, -dir.x, 0 }) || high > (r.which == 3 ? 26 : 18) || high < -6) return; if (along < first_) first_ = along, hit = v; });
    if (hit) { rider_strikes(f, r, was + dir * lim(first_, 0, l + 3), hit); return; }
    if (boss_here() && hurt_things(f, r.of, p + V3{ 0, 0, 6 }, 8, T_WIND, RIDE_DMG[r.which], .05f) > 0) { rider_strikes(f, r, p, 0); return; }      /* a part of a boss */
    /* what stops him: only what both lines meet, breast high and higher; a post, a kerb, a low fence does not */
    if (l > .05f) { V3 stop{}; int shut = 0; for (int i = 0; i < 2; i++) { const V3 o = across * (i ? 2.2f : -2.2f) + V3{ 0, 0, i ? 6.f : 8.5f }; if (free_line(f, was + o, p + o + dir * 1.5f) || object(f, vm_read16(f.local(0) + 0x2Au))) break; stop = rv(f.local(0) + 0x40u) - o; shut++; } if (shut == 2) { stop.z = p.z; rider_strikes(f, r, stop - dir * 1.5f, 0); return; } }
    if (r.age >= r.land) { if (r.aimed) rider_strikes(f, r, r.at, 0); else r.gone = 0; }
}
/* The four shots by their clock, whatever state the car goes to meanwhile. */
void volley_on(Game& f, Special& s, float d)
{
    Volley& q = volley(s); q.bright = lim(q.bright - d * 4, 0, 9); if (q.seen > 0) q.seen -= d; if (!q.on) return; if (shocked(s.veh) || !alive(s.veh)) { q.on = false; return; } q.t += d;
    if (!q.clank && q.t >= AIMED) { q.clank = true; hush(f, body(s.veh) + 0x40); s.loop = 0; const V3 at = out_there(s.veh, { 0, 0, 4 }); bang(f, s.veh, CLANK, at, 1.3f, -.6f); bang(f, s.veh, storm_sound(CLASHES), at, .9f, -.8f); shake(f, s.veh, .12f); }
    while (q.shots < 4 && q.t >= SHOT_AT[q.shots]) { const int i = q.shots++; rider_leaves(f, s, q, i, q.t - SHOT_AT[i]); } if (q.shots == 4 && q.t > VOLLEY) q.on = false;
}

/* ---- the mark ---- */
/* Where it will lie: under him half a second later, never through a wall or over an edge; without anybody MARK_AHEAD ft before the tank. Where there is no ground the nearest that there is on the way back to the tank. */
V3 mark_spot(Game& f, const Special& s, uint32_t e)
{
    const V3 me = place(s.veh); V3 y = unit(flat(front(s.veh))), p; Ground g;
    if (e && alive(e)) { p = place(e); const V3 go = flat(speed(e)) * .5f; if (const float l = len(go); l > 3 && ground(f, p, 14, g)) p = skull_rest(f, p, go * (1 / l), l); } else p = skull_rest(f, me, y, MARK_AHEAD);
    const auto good = [&](V3 q) { return ground(f, q, 90, g) && !g.moves && g.up > .5f && !deadly(f, V3{ q.x, q.y, g.z + 2 }); }; if (good(p)) return { p.x, p.y, g.z };
    for (int i = 1; i <= 14; i++) { const V3 q = p + (me - p) * ((float)i / 14); if (good(q)) return { q.x, q.y, g.z }; } return me - V3{ 0, 0, 3.5f };
}
float roof_over(Game& f, V3 at)      /* the ceiling, seen past whoever stands there; 0: the sky */
{
    float low = 0; for (V3 o : { V3{ 0, 0, 3 }, V3{ 8, 3, 3 }, V3{ -6, 7, 3 } }) { const V3 a = at + o; if (free_line(f, a, at + V3{ o.x, o.y, MARK_HIGH + 2 }) || vm_read16(f.local(0) + 0x2Au)) return 0; const float z = rv(f.local(0) + 0x40u).z - at.z; if (z < 6) continue; low = low > 0 ? std::fmin(low, z) : z; } return low;
}
Mark* mark_of(uint32_t v, bool open_only) { Mark* k = nullptr; for (auto& q : s_marks) if (q.on && q.of == v && !(open_only && q.placed) && (!k || q.t < k->t)) k = &q; return k; }
uint32_t mark_point(const Mark& k, int i) { return MN_MARK + 0x20u * (uint32_t)(&k - s_marks) + 16u * (uint32_t)i; }
void mark_ends(Game& f, Mark& k) { hush(f, mark_point(k, 0)); hush(f, mark_point(k, 1)); k = Mark{}; }
Mark& mark_new(Game& f, Special& s, float t)
{
    Mark* q = &s_marks[0]; for (auto& i : s_marks) if (!i.on) { q = &i; break; } else if (i.t > q->t) q = &i; if (q->on) mark_ends(f, *q); Mark& k = *q; k = Mark{}; k.on = true; k.of = s.veh; k.prey = s.target; k.t = t; static uint32_t n; k.seed = (player(s.veh) * 7919u + ++n * 104729u) | 1u; k.up = { 0, 0, 1 }; k.from = muzzle(s.veh, 0); k.at = mark_spot(f, s, object(f, k.prey)); return k;
}
void mark_placed(Game& f, Special& s, V3 at, float yaw)
{
    Mark* q = mark_of(s.veh, true); Mark& k = q ? *q : mark_new(f, s, MARK_AT); k.placed = true; k.t = MARK_AT; k.yaw = yaw; Ground g; if (ground(f, at, 6, g) && std::fabs(g.z - at.z) < 3) at.z = g.z; k.at = at; k.seed = (s.place[0] * 7919u + s.place[1] * 104729u + s.target * 31u + player(s.veh)) | 1u; hill_at(f, at, 12, k.up); k.roof = roof_over(f, at);
    const uint32_t v = s.veh, p = mark_point(k, 0); wv(p, at + V3{ 0, 0, 3 }, 1); hush(f, mark_point(k, 1)); bang(f, v, A_LIT, at, .7f, -.6f); bang(f, v, storm_sound(BLOW), at, .5f, -.2f); near_shake(f, at, .35f, 70);
    k.loop[0] = loop_on(f, v, A_GROWL, p, .15f, -1); k.loop[1] = loop_on(f, v, A_DEEP, p, .3f, -1); k.loop[2] = loop_on(f, v, A_GRIND, p, .3f, -.8f); k.loop[3] = loop_on(f, v, storm_sound(DEEP), p, .2f, -.5f);
    tell("the mark of player %u: %.0f %.0f %.0f, way up %.2f %.2f %.2f, roof %.0f, %.0f ft from him", player(v), at.x, at.y, at.z, k.up.x, k.up.y, k.up.z, k.roof, len(flat(at - place(v))));
}
void mark_throws(Game& f, Mark& k)      /* whoever is in the pillar, whether he stood there or drives in: once */
{
    if (Special* s = find(k.of); s && boss_here()) { volley(*s).said = 1; mn_words(); hurt_things(f, k.of, k.at + V3{ 0, 0, 6 }, MARK_WIDE, T_WIND, MARK_DMG[0], 6); }
    each_car([&](uint32_t v) {
        const uint32_t bit = 1u << (player(v) & 31u); if (k.had & bit || !enemy(k.of, v)) return; const V3 r = place(v) - k.at; const float l = len(flat(r)), high = k.roof > 0 ? k.roof : MARK_HIGH; if (l > MARK_WIDE + 3 + longer(v, unit(flat(r))) || r.z < -5 - .4f * l || r.z > high) return; k.had |= bit;
        mn_hurt(f, k.of, v, 1, MARK_DMG[0] + (MARK_DMG[1] - MARK_DMG[0]) * lim(l / MARK_WIDE, 0, 1), k.at); if (rf(v + V_SHIELD) > 0) { tell("the mark of player %u does nothing to player %u: his shield", player(k.of), player(v)); return; }
        burn(f, v, k.of, 0); rumble(f, v); shake(f, v, 1.4f); noise(f, k.of, CAR_HARD, body(v) + 0x40, true); if (hangs(v)) return;      /* a skull or a bucket has him: he stays in it */
        const uint32_t type = rd(v + V_TYPE); const float a = dice(k.seed, 20 + (int)player(v)), b = dice(k.seed, 50 + (int)player(v)); float up_ = (MARK_UP[0] + (MARK_UP[1] - MARK_UP[0]) * a) * (type == 909 ? .3f : too_heavy(v) ? .6f : 1.f); if (k.roof > 0) up_ = lim(up_, 0, std::fmax(k.roof - 9, 3.f));
        const float fast = std::sqrt(370 * up_), air = fast / 92;      /* measured: in the air a car falls with 185 ft/s2, not 128 */
        const V3 u = flat(speed(v)), out = l > 2 ? unit(flat(r)) : V3{ std::cos(6.283f * b), std::sin(6.283f * b), 0 }, axis = unit(cross(V3{ 0, 0, 1 }, out) + V3{ std::cos(6.283f * b), std::sin(6.283f * b), 0 } * .6f); const float turns = too_heavy(v) ? 0.f : 1.f;      /* about once round in the air */
        move(f, v, u * .35f + out * 13 + V3{ 0, 0, fast }, too_heavy(v) ? V3{ .4f, .3f, .5f } : axis * (6.4f * turns / air) + V3{ 0, 0, (b - .5f) * 3 }); tell("the mark of player %u throws player %u: %.0f ft from its middle, %.0f ft up", player(k.of), player(v), l, up_); });
}
void mark_on(Game& f, Mark& k, float d)
{
    const uint32_t p = mark_point(k, 0), q = mark_point(k, 1); const float was = k.t; k.t += d;
    if (!k.placed) {      /* the shell goes up; where it will come down his driver's PC says at MARK_AT */
        Special* s = find(k.of); if (!s || !alive(k.of) || (k.loud += d) > 2.5f) { mark_ends(f, k); return; } if (k.t > MARK_AT) k.t = MARK_AT; const float x = k.t / MARK_AT; wv(q, k.from + V3{ 0, 0, 14 + 150 * x * x }, 1); loop_set(f, k.loop[0], A_FIRE, .8f - .5f * x, -.4f + 1.2f * x); return; }
    const auto passes = [&](float t) { return was < t && k.t >= t; };
    if (k.t < MARK_SUCKS) { const float x = (k.t - MARK_AT) / (MARK_SUCKS - MARK_AT); loop_set(f, k.loop[0], A_GROWL, .15f + 1.05f * x * x, -1 + .8f * x); loop_set(f, k.loop[1], A_DEEP, .3f + .9f * x * x, -1 + .5f * x); loop_set(f, k.loop[2], A_GRIND, .3f + .3f * x, -.8f + .3f * x); loop_set(f, k.loop[3], storm_sound(DEEP), .2f + .9f * x * x, -.5f + .5f * x); }
    if (passes(MARK_SUCKS - .12f)) { wv(q, k.at + V3{ 0, 0, 4 }, 1); k.loop[2] = loop_on(f, k.of, A_BREATH, q, .8f, .6f); }
    if (passes(MARK_SUCKS + .03f)) { constexpr uint32_t WAS[4] = { A_GROWL, A_DEEP, A_BREATH, storm_sound(DEEP) }; for (int i = 0; i < 4; i++) loop_set(f, k.loop[i], WAS[i], 0, 0); hush(f, p); hush(f, q); for (uint32_t& l : k.loop) l = 0; }      /* silence */
    if (k.t >= MARK_OPENS && !k.open) {
        k.open = true; const V3 a = k.at + V3{ 0, 0, 6 }; bang(f, k.of, A_BOMB, a, 2, -1); bang(f, k.of, A_SLAB, a, 1.8f, -1); bang(f, k.of, A_THUMP, a, 1.8f, -.9f); bang(f, k.of, A_AXEL, a, 1.5f, -1); bang(f, k.of, A_SCREAM_HIT, a + V3{ 0, 0, 25 }, 1.8f, -1);
        if (const uint32_t fx = noise(f, k.of, mn_sound(A_SCREAM), p, false)) louder(f, fx, 1.8f, -1); k.loop[0] = loop_on(f, k.of, storm_sound(ROAR), p, 1.7f, -1); k.loop[1] = loop_on(f, k.of, A_DEEP, p, 2.2f, -.4f); k.loop[2] = loop_on(f, k.of, storm_sound(TRAIN), p, 1.8f, -.7f); k.loop[3] = loop_on(f, k.of, A_GROWL, p, 1.4f, -1);
        near_shake(f, k.at, 1.5f, 150); if (!s_marks_seen) { for (int i = 0; i < 8; i++) { const float x = .785f * (float)i; const V3 b = k.at + V3{ std::cos(x), std::sin(x), 0 } * 11 + V3{ 0, 0, 3 }; puff(f, 0x14, b, 4); puff(f, 0x2A, b, 2); } puff(f, 0x7E, a, 5); puff(f, 0x12, a, 5); }
        tell("the mark of player %u opens", player(k.of)); }
    if (k.open && was < MARK_SHUTS) mark_throws(f, k);
    if (k.open && k.t < 2.5f) {      /* a wall of dust and heat runs outward: a push, no points */
        const float front_ = MARK_WIDE + 3 + 95 * (k.t - MARK_OPENS); each_car([&](uint32_t v) { const uint32_t bit = 1u << (player(v) & 31u); if (k.pushed & bit || k.had & bit || !enemy(k.of, v)) return; const V3 r = place(v) - k.at; const float l = len(flat(r)); if (l > front_ || l > MARK_WIDE + 3 + MARK_PUSH || std::fabs(r.z) > 16) return; k.pushed |= bit;
            if (rf(v + V_SHIELD) > 0 || hangs(v) || !free_line(f, k.at + V3{ 0, 0, 7 }, place(v) + V3{ 0, 0, 3 })) return; const float x = 1 - (l - MARK_WIDE) / (MARK_PUSH + 4), h = too_heavy(v) ? .5f : 1; move(f, v, speed(v) + unit(flat(r)) * ((10 + 24 * x) * h) + V3{ 0, 0, 9 * x * h }, turning(v) + V3{ 0, 0, .6f * h }); rumble(f, v); }); }
    if (k.open && k.t < 6) { const float x = 1 - smooth((k.t - 2.7f) / 1.1f), y = 1 - smooth((k.t - 3) / 2.8f); loop_set(f, k.loop[0], storm_sound(ROAR), 1.7f * x, -1 + .5f * x); loop_set(f, k.loop[1], A_DEEP, 2.2f * x, -.4f - .6f * (1 - x)); loop_set(f, k.loop[2], storm_sound(TRAIN), 1.8f * y, -.7f); loop_set(f, k.loop[3], A_GROWL, 1.4f * x, -1); }
    if (passes(6)) { hush(f, p); for (uint32_t& l : k.loop) l = 0; }
    static constexpr float STONE[8] = { 2.75f, 3.05f, 3.2f, 3.55f, 3.8f, 4.3f, 4.75f, 5.4f }; while (k.stones < 8 && k.t >= STONE[k.stones]) { const int i = k.stones++; const float a = 6.283f * dice(k.seed, 70 + i), l = 8 + 22 * dice(k.seed, 80 + i); const V3 b = k.at + V3{ std::cos(a) * l, std::sin(a) * l, 1 }; bang(f, k.of, i % 3 == 1 ? A_HOOF : storm_sound(LANDS), b, 1.2f - .09f * (float)i, 1.2f * dice(k.seed, 90 + i) - .9f); }
    if (k.t >= MARK_GONE) mark_ends(f, k);
}

/* ---- once a frame, not while the game is paused ---- */
void minions_on(Game& f, float d)
{
    for (auto& r : s_riders) if (r.on) { if (!find(r.of)) rider_ends(f, r); else rider_rides(f, r, d); } for (auto& k : s_marks) if (k.on) { if (!find(k.of)) mark_ends(f, k); else mark_on(f, k, d); }
    int n = 0; for (int i = 0; i < s_nmuzzles; i++) if ((s_muzzles[i].age += d) < 1.1f) { if (n != i) s_muzzles[n] = s_muzzles[i]; n++; } s_nmuzzles = n; n = 0; for (int i = 0; i < s_nhits; i++) if ((s_hits[i].age += d) < 4.5f) { if (n != i) s_hits[n] = s_hits[i]; n++; } s_nhits = n; if (minion_here()) show_minions();
}
/* ---- states ---- */
void mn_enter(Game& f, Special& s, int was)
{
    Volley& q = volley(s); const uint32_t v = s.veh; if (s.st < LINK_A) return; const V3 at = place(v) + V3{ 0, 0, 4 }; const Turret& t = turret_of(v); mn_words();
    if (s.st != M_STAR) {      /* he wakes: red slits, lamps, fire out of both pipes */
        const float swing = q.swing; q = Volley{}; q.v = v; q.said = s.st == M_MARK; q.swing = swing; q.prey = s.target; q.from[0] = t.yaw; q.from[1] = t.up; q.aims = true; q.bright = 1; pipes_on(f, s, q, .32f, .42f); const uint32_t m = body(v) + 0x10;
        for (int i = 0; i < 2; i++) { const float x = i ? 1.f : -1.f; lasting(f, s, 2 + (uint32_t)i, EMBER, m, mn_big(1.9f * x, 7.9f, 2.6f), .3f * MINION_BIG); } rumble(f, v); }
    if (s.st == M_RIDE) { q.on = true; q.seen = 3.1f; q.seed = s.target * 13u + player(v) * 5u + 1u; bang(f, v, storm_sound(CLASHES), at, .6f, .4f); s.loop = noise(f, v, A_SERVO, body(v) + 0x40, false); s.humming = true; if (s.loop) louder(f, s.loop, 1.5f, .8f); }
    if (s.st == M_MARK) { q.seen = 4.2f; Mark& k = mark_new(f, s, 0); const V3 a = k.from; const uint32_t p = mark_point(k, 1); wv(p, a, 1); k.loop[0] = loop_on(f, v, A_FIRE, p, .8f, -.4f); bang(f, v, A_THUMP, a, 1, -1); bang(f, v, A_ROCKET, a, .8f, -.9f);      /* the shot stays below what comes: the pillar is the loudest */ barrel_shot(v, 0); q.bright = 1.3f;
        if (on_wheels(v)) speeds(f, v, speed(v) - V3{ 0, 0, 5 }, turning(v) + side(v) * .9f); shake(f, v, .5f); rumble(f, v); near_shake(f, a, .3f, 60); }
    if (s.st == M_STAR) { if (was != M_MARK) q.said = 1, q.seen = 3.6f; mark_placed(f, s, skull_place(s), (float)(s.target & 0xFFFu) * (6.28319f / 4096)); }
}
bool mn_may(const Special& s, int st) { return st != M_STAR || len(skull_place(s) - place(s.veh)) < 700; }      /* a message says so: is it possible? */
void mn_tick(Game& f, Special& s, float d)
{
    volley_on(f, s, d); Volley& q = volley(s); if (q.pipes > 0 && (q.pipes -= d) <= 0) { ended(f, s, 0); ended(f, s, 1); } q.him = q.seen > 0 ? object(f, q.prey) : 0; if (q.him && !alive(q.him)) q.him = 0; if (q.bright > .02f && s.st >= LINK_A) { lamp(f, s, out_there(s.veh, mn_big(0, 12, 2.5f)), V3{ 2.6f, .9f, .35f } * q.bright, 48 * MINION_BIG); lamp(f, s, out_there(s.veh, mn_big(0, -7, 9)), V3{ 2, 1, .4f } * q.bright, 32 * MINION_BIG, 1); } else { dark(f, s, 0); dark(f, s, 1); }
    if (s.st < LINK_A || s.over) return; const bool mine_ = own(s.veh);
    if (s.st == M_RIDE) { if (!q.on || s.t >= VOLLEY) done(f, s); }
    else if (s.st == M_MARK) {
        if (mine_ && shocked(s.veh) && s.t < .1f) { done(f, s); return; }
        if (mine_ && s.t >= MARK_AT) { const V3 at = mark_spot(f, s, object(f, s.target)), r = place(s.veh) - at; skull_place(s, at); enter(f, s, M_STAR, (uint32_t)(int32_t)std::lround(std::atan2(r.y, r.x) * (4096 / 6.28319f)) & 0xFFFu); return; }      /* one point of the star shows to him who fired */
        if (!mine_ && s.t > 2.5f) { off(f, s); s.over = true; } }
    else if (s.t > 1.3f) done(f, s);
}
void mn_input(Game& f, Special& s, bool, bool edge, bool alt, bool)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || lifted(s.veh) || (s_holding && holds(s.veh))) return;
    const uint32_t e = aim(f, s, alt, false); take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? M_MARK : M_RIDE, handle(f, e));      /* with nobody in sight they ride straight ahead, the mark lies before him */
}
/* The turret during a special: to him within AIMED s from wherever it stands, then after him; for the mark the barrels go up as far as they can. false: as always. */
bool mn_aim(Game& f, Special& s, Turret& t, float d)
{
    Volley& q = volley(s); const Mark* k_ = mark_of(s.veh, false); const bool ride = q.on, mark = alive(s.veh) && (s.st == M_MARK || (k_ && k_->t < 3.4f && q.said == 1)) /* he watches it burn */; if (!ride && !mark) { q.aims = false; return false; } float yaw = 0, up_ = 0; const uint32_t e = object(f, q.prey);
    if (e) { const uint32_t o = body(s.veh); const V3 r = place(e) + V3{ 0, 0, 1 } - place(s.veh); const float a = dot(r, rv(o + 0x10)), b = dot(r, rv(o + 0x20)), h = dot(r, rv(o + 0x30)) - T_PIN.z; yaw = std::atan2(-a, b) * 57.29578f; up_ = std::atan2(h, std::fmax(std::sqrt(a * a + b * b) - T_PIN.y, 1.f)) * 57.29578f; }
    if (std::fabs(yaw) > T_RANGE && !q.clank && s.t < .05f) t.side = yaw < 0 ? -1.f : 1.f; if (std::fabs(yaw) > T_RANGE) yaw = T_RANGE * t.side; if (mark) up_ = T_HIGH; up_ = lim(up_, T_LOW, T_HIGH); const float x = ride ? q.t : s.st == M_MARK ? s.t : 9;
    if (x < AIMED) { const float k = smooth(x / (mark ? .2f : AIMED)); t.yaw = q.from[0] + (yaw - q.from[0]) * k; t.up = q.from[1] + (up_ - q.from[1]) * k; } else { t.yaw += lim(yaw - t.yaw, -300 * d, 300 * d); t.up += lim(up_ - t.up, -90 * d, 90 * d); } t.turns = 0; return true;
}
/* The view of him who fired: back and up, so that riders, star and pillar are seen past the turret; and when the enemy is not ahead it turns to him as far as needed, slowly enough to go on driving. */
void mn_look(Special& s, float d)
{
    if (turret_test(0).still) { s.away = 0; return; }
    Volley& q = volley(s); const Mark* k = mark_of(s.veh, false); const bool mark = k && k->t < 3.6f, on = alive(s.veh) && q.seen > 0; if (!on && s.away <= 0 && q.swing == 0) return; constexpr float FURTHER = .5f + .5f * MINION_BIG; if (on) { s.off[0] = mark ? 17.f : 12.f; s.off[1] = mark ? 7.f : 6.f; s.off[2] = mark ? 11.f : 3.f; s.off[3] = mark ? 14.f : 10.f; for (float& o : s.off) o *= FURTHER; }
    float want = 0; if (on) { V3 to{}; bool has = mark; if (mark) to = k->at; else { for (const auto& r : s_riders) if (r.on && r.of == s.veh && r.aimed) to = r.to, has = true; if (!has && q.him) to = place(q.him), has = true; }
        if (has) { const V3 r = to - place(s.veh); const float a = std::atan2(-dot(r, side(s.veh)), dot(r, front(s.veh))), most = len(speed(s.veh)) > 60 ? .9f : 2.7f; want = std::fabs(a) > .42f ? lim(a - std::copysign(.42f, a), -most, most) : 0; } }
    s.away = d > 5 ? 0 : lim(s.away + d / (on ? .5f : -.9f), 0, 1); q.swing = d > 5 ? 0 : q.swing + (want - q.swing) * (1 - std::exp(-(on ? 5.f : 4.f) * d)); if (!on && std::fabs(q.swing) < .004f) q.swing = 0; if (!person(s.veh)) return; const float x = smooth(s.away), c = std::cos(q.swing), n = std::sin(q.swing); const auto turn_ = [&](V3 p) { return V3{ c * p.x - n * p.y, n * p.x + c * p.y, p.z }; };
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        const uint32_t cam = CAMERAS + 0x24A0u * i, at = vm_read8(cam + 0x21u), view = rd(cam + 0x174u); if (rd(cam - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(cam + 0x20u) || rd(BY_PLAYER + 4 * at) != s.veh || view < 1 || (view > 3 && view != 5)) continue;
        const uint32_t row = 0xF382B8u + 0xC0u * rd(s.veh + 0x6Cu) + 0x18u * view; wv(cam + 0x120, turn_(rv(row) + V3{ 0, s.off[3] * x, s.off[2] * x })); wv(cam + 0x130, turn_(rv(row + 0xC) + V3{ 0, -s.off[0] * x, s.off[1] * x })); }
}
void no_minion(Game& f, uint32_t v)      /* a car goes away, or a new one takes its place */
{ for (auto& r : s_riders) if (r.on && r.of == v) rider_ends(f, r); for (auto& k : s_marks) if (k.on && k.of == v) mark_ends(f, k); for (auto& q : s_volley) if (q.v == v) q = Volley{}; if (!minion_here()) s_nmuzzles = s_nhits = 0; }
/* The computer driver: the horsemen at whoever is MN_NEAR to 300 ft away in free sight and does not race across; the mark on one who is slow or stands, or on two close together, MN_NEAR to 200 ft away.
 * MN_NEAR goes from his middle, so it goes with his size: 28 ft before the mouths of his barrels, 10 ft between his bow and the fire of his own mark, as when he was small (then it was 40). */
constexpr float MN_NEAR = 28.2f + 11.8f * MINION_BIG;
bool mn_worth(Game& f, const Special& s, uint32_t e, float l, int next)
{
    if (next == 2 || l < MN_NEAR) return false; const V3 v = speed(e), way = unit(flat(place(e) - place(s.veh))); if (!next) return l < RIDE_REACH - 10 && len(flat(v) - way * dot(v, way)) < 55; if (l > 200) return false; if (len(v) < 18) return true;
    int near_ = 0; each_car([&](uint32_t c) { near_ += enemy(s.veh, c) && len(place(c) + speed(c) - place(e) - v) < 20; }); (void)f; return near_ > 1 && len(v) < 45;
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Dragula (part of tm_newcars_special.cpp) ----
 *   Soul Dragger   a horned skull is shot out of the front, stops 60 to 100 ft ahead and hangs there, its whip of lightning sweeps round. Whom it touches is dragged to it over the ground with locked
 *                  wheels, hangs under it, whirls and loses health, until it blows up and throws him off, burning. To the rear: the same, backwards.
 *   Hell Turbine   (alternate) the turbine howls up and pushes for three seconds; its jet burns who follows, whoever is rammed meanwhile burns, too.
 * WHO DECIDES. The PC of the driver who shot: where the skull stops, whom the whip takes (so it is one car at a time) and when it bursts before its time. The PC of the victim: how he moves and what
 * he loses. The place goes out in three words of message 0x5B, half a foot exact, with every state; so nobody has to have seen the shot. All else (the way, the whip while it has nobody, when a held
 * car is thrown) every PC works out by its own clock from the moment it was told.
 * Who is not taken: team mates, wrecks, whoever has his shield up (put up later it frees him, and the same skull does not take him again), who is held already (another skull, a storm, a magnet), Twister in her
 * own storm, somebody behind a wall or beyond a pit, whoever hung under SOMEBODY ELSE'S skull less than LET_BE ago (under his own he may hang again at once: the owner fired a second one at the car he had just thrown, it lay in the whip and was left alone, 2026-12-24). Two PCs that take the same car within one journey of a message: the lower player number keeps him,
 * the other skull goes on without him. Whoever cannot be pulled on for a second, or goes too far away, is let go: the skull bursts. After DRAG_TIME it bursts in any case.
 * The skull is no part of the car: a frozen driver's goes on. When its driver dies or leaves it goes out, and whom it held falls.
 * How it looks: rsx_skull.h draws skull, whip, fireball and jet from what show_skulls() says; as long as that answers 0, bolts and particles of the program stand for them. */
constexpr int SKULLS = SLOTS;
struct Skull {
    uint32_t of, held, seed, had /* players it has had, by bit */; V3 from, to, at, way, whip, hill; float z[9] /* its height at every eighth of the way */, go[2] /* its age at the beginning and at the end of this way */, age, boom /* < 0: not yet */, fades /* >= 0: it goes out, so long still */, turn, sweep, swept, over /* 0..1: up, a car is under it */, lift, ground, lit /* so much of the sunlight reaches it */;
    float first, best, stuck, pull, hung, stands, since, blocked; bool under; V3 drive;      /* the held car: how far away at the touch, the nearest since, so long no nearer; 0..1; so long under it, how high it stands there; so long held; something solid is in its way; the way it is dragged, feet a second */
} s_skulls[SKULLS];
struct Jet { uint32_t of, seed; float age, heat, more; bool on; } s_jets[SLOTS];
double s_had[32]; uint32_t s_had_of[32];      /* when a skull last had this player, and whose it was */
rsx_jet s_more_jets[RSX_JETS]; int s_nmore_jets;      /* jets of other kinds (Thumper's columns and burner): each puts his in anew in his Kind::on, behind skulls_on, which empties the list; show_skulls() shows them with Dragula's */
int s_holding; bool s_skulls_on, s_bone;      /* so many hold somebody; something of all this is to be seen; the renderer draws it */
constexpr V3 LENS{ 0, -11.05f, -.1f }, MOUTH{ 0, 9.5f, 1.6f };      /* the turbine's glass, where the skull comes out: feet on the car */

Skull* holds(uint32_t v) { Skull* q = nullptr; if (v) for (auto& k : s_skulls) if (k.of && k.held == v && k.boom < 0 && k.fades < 0 && (!q || player(k.of) < player(q->of))) q = &k; return q; }      /* two PCs can take the same car at the same moment: every PC gives him to the lower number */
bool hangs(uint32_t v) { return (s_holding && holds(v)) || lifted(v); }      /* or he lies in Mr. Slam's bucket */
/* What the skull holds or throws is moved on every PC (speeds): a copy that only hears of it, 15 times a second, falls and jerks under the skull (two PCs, 170 ms: its speed jumped by 160 ft/s, now by 20). The turbine's pushes are smooth without that: they move a car, or Talon, only where he is driven. */
void shove(Game& f, uint32_t v, V3 vel, V3 spin) { if (own(v)) speeds(f, v, vel, spin); }
Skull* skull_of(const Special& s) { return s.skull && s.skull->of == s.veh ? s.skull : nullptr; }
void no_skull(uint32_t v) { for (auto& k : s_skulls) if (k.of == v) k = Skull{}; else if (k.held == v) k.held = 0; for (auto& j : s_jets) if (j.of == v) j = Jet{}; for (auto& s : s_all) if (s.veh == v) s.skull = nullptr; }

/* ---- to the renderer ---- */
bool show_skulls()
{
    rsx_skull o[SKULLS]; rsx_jet j[SLOTS + RSX_JETS]; int n = 0, m = 0; const auto to = [](float (&a)[3], V3 v) { a[0] = v.x; a[1] = v.y; a[2] = v.z; };
    for (const auto& k : s_skulls) if (k.of) {
        rsx_skull& q = o[n++]; q = {}; to(q.at, k.at); to(q.way, k.way); q.turn = k.turn; q.age = k.age; q.there = k.boom >= 0 ? lim(1 - k.boom / .08f, 0, 1) : lim(k.age / .16f, 0, 1) * (k.fades >= 0 ? lim(k.fades / .5f, 0, 1) : 1);
        const bool has = k.held && k.boom < 1.2f && alive(k.held); q.jaw = k.boom >= 0 ? 1 : lim(has ? .75f + .25f * std::sin(k.age * 23) : k.age < .5f ? 1 - 1.4f * k.age : .3f + .12f * std::sin(k.age * 9), 0, 1);
        to(q.whip, k.whip); q.whip_on = k.boom >= 0 || k.fades >= 0 ? 0 : lim((k.age - WHIP_FROM) / .12f, 0, 1); if (has) { to(q.held, place(k.held) + V3{ 0, 0, .6f }); q.held_size = 16; q.pull = k.pull; q.held_floor = k.under ? k.ground : place(k.held).z - 2.4f; }
        q.boom = k.boom; q.seed = k.seed; q.floor = k.age >= k.go[1] ? k.ground : k.at.z - SKULL_HIGH; q.hill[0] = k.hill.x; q.hill[1] = k.hill.y; q.lit = k.lit; }
    for (const auto& w : s_jets) if (w.of) { rsx_jet& q = j[m++]; q = {}; to(q.at, out_there(w.of, LENS)); to(q.way, front(w.of) * -1); q.length = JET_LONG; q.heat = w.heat; q.age = w.age; q.seed = w.seed; } for (int i = 0; i < s_nmore_jets; i++) j[m++] = s_more_jets[i];
    if (n > RSX_SKULLS || m > RSX_JETS) {      /* the renderer takes the nearest ones */
        V3 eye{}; each_car([&](uint32_t v) { if (person(v)) eye = place(v); }); const auto nearer = [&](const auto& a, const auto& b) { return len(V3{ a.at[0], a.at[1], a.at[2] } - eye) < len(V3{ b.at[0], b.at[1], b.at[2] } - eye); };
        std::sort(o, o + n, nearer); std::sort(j, j + m, nearer); n = std::min(n, RSX_SKULLS); m = std::min(m, RSX_JETS); }
    return s_bone = rsx_live_draw_skulls(rd(FRAME), o, n, j, m) != 0;
}
void glow(Game& f, Special& s, V3 at, V3 rgb, float reach, int which = 0) { if (s_bone) dark(f, s, which); else lamp(f, s, at, rgb, reach, which); }      /* the renderer's skulls and jets light the world themselves */
void skull_drawn(uint32_t v) { bool now_ = false; for (const auto& k : s_skulls) now_ |= k.of && (k.of == v || k.held == v); for (const auto& j : s_jets) now_ |= j.of == v; if (now_) show_skulls(); }      /* where the cars are after their physics */
void skulls_frame() { static int after; if (s_skulls_on) after = 8; if (after > 0) { after--; show_skulls(); } }      /* the start of a frame, also while the game is paused */

/* ---- the skull ---- */
constexpr float EASED = 2.2f;
void skull_moves(Skull& k)      /* fast first, then slower and slower */
{
    const float s = 1 - std::pow(1 - lim((k.age - k.go[0]) / (k.go[1] - k.go[0]), 0, 1), EASED), x = s * 8, up_ = k.over * k.over * (3 - 2 * k.over); const int i = x < 7 ? (int)x : 7;
    k.at = k.from + (k.to - k.from) * s; k.at.z = k.z[i] + (k.z[i + 1] - k.z[i]) * (x - (float)i) + k.lift * up_ + .25f * std::sin(k.age * 3) * lim(k.age - k.go[1], 0, 1);
}
/* The way in front of the car: how far it goes on over good ground, step by step. It ends before a wall, an edge, a pit; nobody is dragged into one. */
V3 skull_rest(Game& f, V3 from, V3 d, float far_)
{
    Ground g; V3 best = from; best.z = ground(f, from, 40, g) ? g.z : from.z - 3.5f; V3 was = best + V3{ 0, 0, 5 }; float z = best.z;
    for (float at = 0; at < far_;) {
        const float step = far_ - at < 12 ? far_ - at : 12; at += step; V3 q = from + d * at; q.z = z; if (!ground(f, q, 24, g) || g.moves || z - g.z > 14 || g.up < .5f || deadly(f, V3{ q.x, q.y, g.z + 2 })) break;
        const V3 next{ q.x, q.y, g.z + 5 }; if (!free_line(f, was, next)) { const V3 hit = rv(f.local(0) + 0x40u) - from; at = lim(dot(hit, d), 0, at) - SKULL_WALL; if (at < 0) at = 0; best = from + d * at; best.z = ground(f, V3{ best.x, best.y, z }, 24, g) ? g.z : z; break; }
        best = { q.x, q.y, g.z }; z = g.z; was = next; }
    return best;
}
V3 skull_place(const Special& s)      /* what the message says: feet x 2, the lowest twelve bits; what is missing is the one that lies nearest to the car, or to its skull */
{
    const Skull* k = skull_of(s); const V3 n = k ? k->to : place(s.veh); const auto one = [](uint32_t w, float by) { const float v = .5f * (float)w; return v + 2048 * std::round((by - v) / 2048); };
    return { one(s.place[0], n.x), one(s.place[1], n.y), one(s.place[2], n.z) };
}
void skull_place(Special& s, V3 p) { const float a[3] = { p.x, p.y, p.z }; for (int i = 0; i < 3; i++) s.place[i] = (uint32_t)(int32_t)std::lround(a[i] * 2) & 0xFFFu; }
/* The way from here to its place over `foot`, a point on the ground: how high it will hang there, how high the ground lies under it all along. */
void skull_leg(Game& f, Skull& k, V3 from, V3 foot, float time)
{
    k.from = from; k.ground = foot.z; k.go[0] = k.age; k.go[1] = k.age + time;
    float top = SKULL_OVER + SKULL_ROOM; const V3 a = foot + V3{ 0, 0, 3 }; if (!free_line(f, a, foot + V3{ 0, 0, top })) { float in = 0, out = top - 3; for (int i = 0; i < 5; i++) { const float m = (in + out) / 2; (free_line(f, a, a + V3{ 0, 0, m }) ? in : out) = m; } top = 3 + in; }
    const float high = lim(top - SKULL_ROOM, 3.5f, SKULL_HIGH); k.lift = lim(top - SKULL_ROOM, high, SKULL_OVER) - high; k.to = foot + V3{ 0, 0, high };
    Ground g; float z = ground(f, k.from, 40, g) ? g.z : k.from.z - 4; k.z[0] = k.from.z; k.z[8] = k.to.z; for (int i = 1; i < 8; i++) { const float x = (float)i / 8; V3 p = k.from + (k.to - k.from) * x; p.z = z; if (ground(f, p, 24, g) && std::fabs(g.z - z) < 16) z = g.z; else z += (foot.z - z) / (float)(9 - i); k.z[i] = z + high; }
    const auto by = [&](V3 e) { return ground(f, foot + e, 16, g) && std::fabs(g.z - foot.z) < 6 ? g.z : foot.z; }; k.hill = V3{ by({ 9, 0, 0 }) - by({ -9, 0, 0 }), by({ 0, 9, 0 }) - by({ 0, -9, 0 }), 0 } * (1 / 18.f);
    const V3 sun = unit(rv(SUN_WAY) * -1), off_ = unit(V3{ -sun.y, sun.x, 0 }) * 4; k.lit = 0; for (int i = 0; i < 2; i++) { const V3 p = k.to + off_ * (i ? 1.f : -1.f); if (free_line(f, p, p + sun * 170)) k.lit += .5f; }
}
/* A new one, on its way to `foot`; age: a PC that has not heard of the shot sees it already there. */
Skull& skull_new(Game& f, Special& s, V3 foot, float age, bool rear)
{
    Skull* q = &s_skulls[0]; for (auto& i : s_skulls) if (!i.of) { q = &i; break; } else if (i.boom > q->boom) q = &i;
    Skull& k = *q; k = Skull{}; k.of = s.veh; k.boom = k.fades = -1; V3 d = foot - place(s.veh); d.z = 0; k.way = len(d) > 14 ? unit(d) : front(s.veh) * (rear ? -1.f : 1.f); k.seed = (uint32_t)(s.place[0] * 7919u + s.place[1] * 104729u + player(s.veh)) | 1u; k.sweep = k.swept = 6.28319f * fract((float)(k.seed % 1000u) * .001f);
    skull_leg(f, k, out_there(s.veh, rear ? V3{ 0, -MOUTH.y - 2, MOUTH.z } : MOUTH), foot, SKULL_FLY); k.age = age; skull_moves(k); k.whip = k.at - V3{ 0, 0, 5 }; s.skull = &k; return k;
}
/* It has him while it still flies: it stops there and then, but so that there is a way left to drag him. */
V3 skull_brakes(Game& f, const Skull& k, uint32_t v)
{
    if (k.age >= k.go[1]) return { k.to.x, k.to.y, k.ground }; V3 r = place(v) + speed(v) * .2f /* he is not stopped at once */ - k.at, left = k.to - k.at; r.z = left.z = 0; const float most = std::max(std::max(len(left), 30.f), dot(r, k.way) + SKULL_SHORT); float far_ = 8, best = 1e9f;
    for (float a = 8; a <= most; a += 3) if (const float off_ = std::fabs(len(r - k.way * a) - SKULL_SHORT) + .06f * a; off_ < best) best = off_, far_ = a;      /* before him, or it shoots past him and tears him along */
    return skull_rest(f, k.at, k.way, far_);
}
/* May the whip take him? The way from him to where the skull will hang has to be ground all along. */
bool leaves(const Skull& k, uint32_t v, const char* why) { if (s_log) { const V3 r = place(v) - k.at; tell("the whip of player %u leaves player %u: %s (%.0f ft away, %.0f higher; the skull's age %.2f)", player(k.of), player(v), why, std::hypot(r.x, r.y), r.z, k.age); } return false; }
bool skull_takes(Game& f, const Skull& k, uint32_t v, V3 to)
{
    const uint32_t n = player(v) & 31u; const double ago = now() - s_had[n]; if ((ago >= 0 && ago < LET_BE && s_had_of[n] != k.of) || rd(v + V_TYPE) == 922 /* the second boss: the program's own magnet, 0x308C50, does not hold him either */) return leaves(k, v, "somebody else's skull has just had him");
    if (rf(v + V_SHIELD) > 0) return leaves(k, v, "his shield"); if (in_her_eye(v) || hangs(v) || f.go(0x1D167Cu, { v })) return leaves(k, v, "somebody else holds him"); for (const auto& q : s_all) if (q.veh && q.car == TWISTER) for (int i = 0; i < q.ngot; i++) if (q.got[i].veh == v && !q.got[i].done) return leaves(k, v, "a storm has him");
    /* Four lines, not one: a single low one was cut by a parked car, a post or a kerb, and whoever stood behind it was left alone until he drove off and came back (2026-12-24). A wall cuts all four. */
    bool open = false; for (float from : { -1.f, 3.f }) for (float to_ : { 2.f, 5.5f }) open = open || free_line(f, k.at + V3{ 0, 0, from }, place(v) + V3{ 0, 0, to_ }); if (!open) return leaves(k, v, "something stands between");
    const V3 p = place(v); V3 d = to - p; d.z = 0; const float l = len(d); d = unit(d); Ground g; if (!ground(f, p, 40, g)) return leaves(k, v, "no ground under him"); float z = g.z;
    for (float at = 10; at < l + 10; at += 10) { V3 q = p + d * (at < l ? at : l); q.z = z; if (!ground(f, q, 24, g) || z - g.z > 14 || deadly(f, V3{ q.x, q.y, g.z + 2 })) return leaves(k, v, "the way to it goes over an edge"); z = g.z; }
    return true;
}
/* Whom the whip has touched since the last look: it has swept over an angle, every car in it counts, however many pictures a second there are. The nearest first. */
uint32_t whipped(Game& f, const Special& s, Skull& k, V3& to)
{
    struct { uint32_t v; float l; } c[19]; int n = 0; const float by = k.sweep - k.swept, from = k.swept; k.swept = k.sweep;
    each_car([&](uint32_t v) {
        if (!enemy(s.veh, v) || k.had >> (player(v) & 31u) & 1u) return; const V3 r = place(v) - k.at; const float l = std::sqrt(r.x * r.x + r.y * r.y) + .01f; if (l > WHIP + 3) return;
        const float half = l < 9 ? 3.2f : std::atan(8 / l); float x = std::atan2(r.y, r.x) - from + half; x -= 6.28319f * std::floor(x / 6.28319f); if (x > by + 2 * half) return; if (r.z > 9 || r.z < -24) { leaves(k, v, "too high or too low"); return; }
        int i = n++; for (; i > 0 && c[i - 1].l > l; i--) c[i] = c[i - 1]; c[i] = { v, l }; });
    for (int i = 0; i < n; i++) { to = skull_brakes(f, k, c[i].v); if (skull_takes(f, k, c[i].v, to)) return c[i].v; }
    return 0;
}
uint32_t skull_prey(Game& f, const Special& s, bool rear) { const float pace = dot(speed(s.veh), front(s.veh)) * (rear ? -1.f : 1.f); return nearest(f, s.veh, SKULL_MOST + 30 + (pace > 0 ? pace * SKULL_LEAD : 0), SKULL_AIM, rear ? -1.f : 1.f); }
void skull_fire(Game& f, Special& s, bool rear)
{
    V3 d = front(s.veh) * (rear ? -1.f : 1.f); d.z = 0; d = unit(d); const V3 me = place(s.veh); const float pace = lim(dot(speed(s.veh), d), 0, 260), lead = pace * SKULL_LEAD; float far_ = SKULL_AHEAD + lead;
    if (const uint32_t t = skull_prey(f, s, rear)) { V3 r = place(t) + speed(t) * (.6f * SKULL_FLY) - me; r.z = 0; if (dot(unit(r), d) > .6f) { d = unit(r); far_ = lim(len(r), SKULL_LEAST, SKULL_MOST + 10 + lead); } }      /* to where he will be */
    const V3 foot = skull_rest(f, me + d * MOUTH.y, d, far_ - MOUTH.y); skull_place(s, foot); s.skull = nullptr; s.rear = rear; take_round(f, s); rumble(f, s.veh); enter(f, s, SKULL);
}
/* ---- bolts, particles, noises ---- */
uint32_t streak(Game& f, uint32_t z, uint32_t m, V3 a, uint32_t n, V3 b, uint32_t preset)      /* from a point of one matrix to a point of another; an old one only moves */
{
    if (!burns(f, z)) { const uint32_t h = f.local(0x100); if (!f.go(0x589BFCu, { h, preset })) return 0; z = rd(h); }
    f.go(0x589DA0u, { z, m, hi(a), lo(a) }); f.go(0x589E34u, { z, n, hi(b), lo(b) }); return z;
}
void skull_looks(Game& f, Special& s, Skull& k, uint32_t held, float d)
{
    const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, k.at); const float w = .8f + .2f * std::sin(k.age * 41) * std::sin(k.age * 17); if (held) wv(DRAGGED + 16 * slot_of(s), place(held), 1);
    if (held) k.whip = place(held) + up(held) * 1.8f; else {
        const V3 a = k.at - V3{ 0, 0, 1.5f }, b{ k.at.x + WHIP * std::cos(k.sweep), k.at.y + WHIP * std::sin(k.sweep), k.at.z - (k.age >= k.go[1] ? k.to.z - k.ground : SKULL_HIGH) + 1.2f }; k.whip = free_line(f, a, b) ? b : rv(f.local(0) + 0x40u); }
    glow(f, s, k.at + V3{ 0, 0, -1 }, V3{ 2.3f, .62f, .5f } * (w * lim(k.age * 5, 0, 1)), 62, 0); if (held) glow(f, s, place(held) + V3{ 0, 0, 5 }, V3{ 2.4f, .5f, .4f } * w, 34, 1); else if (k.age > WHIP_FROM) glow(f, s, k.whip + V3{ 0, 0, 3 }, V3{ 1.7f, .4f, .3f } * w, 30, 1);
    if (s_bone) { for (auto& b : s.bolt) cut(f, b); return; }
    if (k.age < WHIP_FROM) return; const V3 mouth{ 0, 0, -1.5f }; const uint32_t to = held ? body(held) + 0x10 : m;
    for (int i = 0; i < 3; i++) s.bolt[i] = streak(f, s.bolt[i], m, mouth, to, held ? V3{ i == 1 ? -2.f : i ? 2.f : 0.f, i ? 3.f : 0.f, 1.8f } : k.whip - k.at, i ? BOLT_RED : BOLT_WHIP);
    if ((s.spark -= d) <= 0) { s.spark = .22f; puff(f, 0x15, held ? place(held) + V3{ 0, 0, 1 } : k.whip, .7f); }
}
void skull_glow(Game& f, Special& s, Skull& k) { const uint32_t m = PLACE + 0x40u * slot_of(s); upright(m, k.at); lasting(f, s, 0, EMBER, m, {}, .9f); lasting(f, s, 1, EMBER, m, { 0, 0, .4f }, .4f); }
/* ---- the explosion, once, on every PC ---- */
V3 throw_way(Game& f, uint32_t from, uint32_t v)      /* away from who shot it, if there is room, else where there is some */
{
    const V3 p = place(v); V3 a = p - place(from); a.z = 0; a = unit(a); V3 best = a; float top = -9; Ground g;
    for (int i = 0; i < 8; i++) { const float w = .7854f * (float)((i + 1) / 2) * (i & 1 ? 1.f : -1.f), c = std::cos(w), t = std::sin(w); const V3 d{ a.x * c - a.y * t, a.x * t + a.y * c, 0 }, q = p + d * 85; const float good = c + (free_line(f, p + V3{ 0, 0, 3 }, q + V3{ 0, 0, 6 }) ? 3 : 0) + (ground(f, q, 40, g) && !deadly(f, V3{ q.x, q.y, g.z + 2 }) ? 3 : 0); if (good > top) top = good, best = d; }
    return best;
}
void skull_bursts(Game& f, Special& s, Skull& k)
{
    if (k.boom >= 0) return; k.boom = 0; const V3 c{ k.at.x, k.at.y, k.ground + 3 }; const uint32_t held = k.held;
    each_car([&](uint32_t v) {
        if (!enemy(s.veh, v) || rf(v + V_SHIELD) > 0) return; const V3 r = place(v) - c; const float l = len(r); const bool his = v == held && l < 18; if (!his && (l > SKULL_REACH + longer(v, unit(flat(r))) || hangs(v) || !free_line(f, k.at, place(v) + V3{ 0, 0, 2 }))) return;
        V3 out = r; out.z = 0; out = unit(out); const V3 was = speed(v), spin = turning(v); hurt(f, s.veh, v, T_ARC, his ? SKULL_DMG : SKULL_BY, c); rumble(f, v); shake(f, v, his ? 1.f : .6f);
        if (his) { const float how = rd(v + V_TYPE) == 909 ? .5f : 1 /* with a trailer */; out = throw_way(f, s.veh, v); speeds(f, v, (out * SKULL_OUT + V3{ 0, 0, SKULL_UP }) * how, V3{ 1.5f * out.y, -1.5f * out.x, 4 } * (how < 1 ? 0 : 1)); burn(f, v, s.veh, 1); tell("the skull of player %u throws player %u: %.0f %.0f %.0f ft/s", player(s.veh), player(v), out.x * SKULL_OUT, out.y * SKULL_OUT, SKULL_UP); }
        else speeds(f, v, was + out * 38 + V3{ 0, 0, 18 }, spin + V3{ 0, 0, 2 }); });
    hurt_things(f, s.veh, c, SKULL_REACH, T_ARC, held ? SKULL_BY : SKULL_DMG, 1); shake(f, s.veh, .35f); rumble(f, s.veh);
    noise_at(f, s.veh, BANG, c, 1); noise_at(f, s.veh, storm_sound(BLOW), c, 1, -.4f); noise_at(f, s.veh, shot_sounds(0xB, 0x54), c, 1); noise_at(f, s.veh, storm_sound(ERUPTS), c, .9f);
    if (!s_bone) { puff(f, 0xBB, c, 1.5f); puff(f, 0x14, c, 3); puff(f, 0x12, c, 2.5f); puff(f, 0x5C, c, 2); puff(f, 0x53, V3{ c.x, c.y, k.ground + .5f }, 1.5f); }
}
/* ---- the held car: at its own turn in the frame, before its driver's pedals count and its physics ---- */
void dragged(Game& f, uint32_t v, float d)
{
    Skull* q = holds(v); if (!q || !alive(v)) return; Skull& k = *q; const V3 p = place(v), u = speed(v), o = turning(v), x = front(v), z = up(v); V3 r = k.at - p; r.z = 0; const float l = len(r); const V3 w = r * (1 / (l + .01f)); k.since += d;
    const bool truck = rd(v + V_TYPE) == 909, flies = copter(v);      /* Juggernaut pulls a trailer: dragged and held, but not lifted and whirled. Talon carries himself: he is pulled down on the way */
    const bool free_ = rf(v + V_SHIELD) > 0; if (k.under && l > 11) k.under = false; if (!k.under && k.age >= k.go[1] && l < 5) { k.under = true; k.hung = 0; k.stands = lim(p.z - k.ground, 1.5f, 4.5f); }
    if (l < k.best - 1) { k.best = l; k.stuck = 0; } else if (k.age > k.go[1] && !k.under && len(u) < 20) k.stuck += d; else k.stuck = 0;      /* (a fast one runs past it first, and is torn back) */
    const float pull = k.under ? 1 : lim(1 - (l - 4) / (k.first + .1f), 0, .95f); if (pull > k.pull) k.pull = pull; if (free_) return;
    if (own(v)) if (const uint32_t pad = rd(v + V_PAD)) { wf(pad + 0x5C, 0); wf(pad + 0x60, 0); wf(pad + 0x68, 1); }      /* a computer driver stands on his brake. (A person's pedals are read once more before they count, 0x0625E8: his wheels may spin against the pull.) */
    const V3 level{ z.y, -z.x, 0 };
    if (k.under) {
        k.hung += d; const float in = lim(k.hung / .6f, 0, 1), high = HANG_UP * k.lift / (SKULL_OVER - SKULL_HIGH); V3 to = r * 2.6f; to.z = truck ? u.z : lim((k.ground + k.stands + high - p.z) * 4, -16, 8) + (flies ? 0 : 12.8f) /* he falls with 128 ft/s in a second */;
        speeds(f, v, u + (to - u) * lim(10 * d, 0, 1), truck ? o * (1 - lim(3 * d, 0, 1)) : level * 5 + V3{ .7f * std::sin(k.age * 7), .7f * std::cos(k.age * 5.5f), HANG_TURN * in }); return; }
    /* How he goes is remembered here, not read from the car: locked tyres take up to 300 ft/s off in a second, more than any pull that looks like one. Only something solid ends it. */
    if (k.since <= d) k.drive = u; k.drive.z = 0; const float goes = len(k.drive); if (goes > 15 && dot(u, k.drive) < .35f * goes * goes) { if ((k.blocked += d) > .08f) k.drive = { u.x, u.y, 0 }, k.blocked = 0; } else k.blocked = 0;
    V3 a = w * (lim(l * 2.3f, 9, DRAG_MOST) * lim(.35f + k.since * 1.3f, 0, 1)) - k.drive; const float n = len(a), can = (DRAG_GRIP + 1.4f * goes) * d; k.drive = k.drive + a * (n > can ? can / n : 1); V3 to = k.drive; to.z = flies ? lim((k.ground + 7 - p.z) * 2, -14, 6) : u.z; if (k.stuck > .35f && k.stuck - d <= .35f && to.z < 16) to.z = 16;      /* a hop over what holds him */
    const float along = dot(x, w), across = x.x * w.y - x.y * w.x, turn = along >= 0 ? std::atan2(across, along) : std::atan2(-across, -along);      /* the end of the car that is nearer to it goes first */
    speeds(f, v, to, V3{ o.x, o.y, truck ? o.z : lim(turn * 3, -2.6f, 2.6f) } + (z.z < .75f ? level * (4 * d * 10) : V3{}));
}
/* ---- states ---- */
bool skull_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so: is it possible? */
{
    if (st == SKULL || st == DRAG) if (const Skull* k = skull_of(s); k && k->boom >= 0 && k->boom < 1) return false;      /* said before the end, came after it */
    if (st < SKULL || st > BURSTS) return true; const V3 p = skull_place(s), me = place(s.veh); if (skull_of(s) ? false : len(p - me) > 900) return false;
    const uint32_t v = st == DRAG ? object(f, target) : 0; return st != DRAG || (v && enemy(s.veh, v) && len(place(v) - p) < 2 * SKULL_MOST + WHIP + 200);
}
void skull_starts(Game& f, Special& s)
{
    const uint32_t m = PLACE + 0x40u * slot_of(s); const V3 at = s.skull->at; upright(m, at); wv(DRAGGED + 16 * slot_of(s), at, 1); s.humming = true;
    for (uint32_t rec : { LOOP_CRACKLE, LOOP_BUZZ, storm_sound(DEEP) }) noise(f, s.veh, rec, m + 0x30, false);
    if (!show_skulls()) skull_glow(f, s, *s.skull);
}
/* The turbine's voice: from a low growl up to a howl, as loud as his own engine at full gas. */
constexpr struct { int sound /* -1 = JET */; float loud, low, high; } HOWLS[] = { { -1, 1.8f, -1, .7f }, { ROAR, 1.7f, -1, 1 }, { GUST, 1.4f, -1, .9f }, { TRAIN, 1.1f, -1, .5f }, { WIND, 1.8f, -1, 1 } };
constexpr uint32_t howl(size_t i) { return HOWLS[i].sound < 0 ? JET : storm_sound(HOWLS[i].sound); }
void turbine_howls(Game& f, Special& s)
{
    const float up = lim(s.t / (HOWL + .6f), 0, 1), on = lim((s.t - HOWL) / PUSH_TIME, 0, 1);
    for (size_t i = 0; i < sizeof HOWLS / sizeof *HOWLS; i++) if (const uint32_t fx = s.roar[i]) { const uint32_t is = rd(fx + 4); if (is != howl(i) && (HOWLS[i].sound < 0 || is != howl(i) + 0x14)) { s.roar[i] = 0; continue; }      /* it has ended, and another sound has its place */
        louder(f, fx, HOWLS[i].loud * (.4f + .6f * up), HOWLS[i].low + (HOWLS[i].high - HOWLS[i].low) * (.8f * up + .2f * on)); }
}
void dg_enter(Game& f, Special& s, int was)
{
    Skull* k = skull_of(s); const uint32_t slot = slot_of(s);
    if (s.st < LINK_A) {      /* over */
        if (Jet& j = s_jets[slot]; j.of == s.veh) j.on = false;
        if (k && k->boom < 0) { if (s.st == PAUSE && was >= SKULL && was <= BURSTS) skull_bursts(f, s, *k); else k->fades = .5f, k->held = 0; }
        s.skull = nullptr; return; }
    if (s.st == TURBINE) {
        Jet& j = s_jets[slot]; static uint32_t count; j = Jet{}; j.of = s.veh; j.on = true; j.seed = ++count * 2654435761u | 1u; s.burnt = 0; for (float& q : s.jet) q = 0; show_skulls();
        quiet(f, s); s.humming = true; const uint32_t at = body(s.veh) + 0x40; for (size_t i = 0; i < sizeof HOWLS / sizeof *HOWLS; i++) s.roar[i] = noise(f, s.veh, howl(i), at, false);
        turbine_howls(f, s);
        rumble(f, s.veh); s.gap = 0; return; }
    if (s.st == SKULL && was == DRAG && k && k->boom < 0 && len(skull_place(s) - V3{ k->to.x, k->to.y, k->ground }) < 4) { k->held = 0; k->over = 0; skull_starts(f, s); return; }      /* the same skull, he has got away from it */
    if (s.st == SKULL) {
        k = &skull_new(f, s, skull_place(s), 0, own(s.veh) && s.rear); skull_starts(f, s); noise_at(f, s.veh, SALVO, k->at, 1); noise_at(f, s.veh, storm_sound(BLOW), k->at, .8f, .3f); puff(f, 0x12, k->at, 1); shake(f, s.veh, .25f); return; }
    if (!k || k->boom >= 0) { k = &skull_new(f, s, skull_place(s), SKULL_FLY, false); if (s.st == DRAG) skull_starts(f, s); }      /* the shot was lost on its way here */
    if (s.st == BURSTS) { skull_bursts(f, s, *k); return; }
    { V3 to = skull_place(s), l = to - k->at; l.z = 0; V3 off_ = to - k->to; off_.z = 0; if (len(off_) > 1) { const float left = 1 - lim((k->age - k->go[0]) / (k->go[1] - k->go[0]), 0, 1), pace = EASED * len(k->to - k->from) / (k->go[1] - k->go[0]) * std::pow(left, EASED - 1); skull_leg(f, *k, k->at, to, lim(EASED * len(l) / (pace + 20), .15f, .9f)); } }      /* it stops (skull_brakes) without a jolt */
    const uint32_t v = object(f, s.target); k->held = v; if (!v) return; k->had |= 1u << (player(v) & 31u); V3 r = place(v) - k->at; r.z = 0; k->first = k->best = len(r); k->stuck = k->pull = k->hung = k->since = 0; k->under = false;
    wv(DRAGGED + 16 * slot, place(v), 1); noise(f, s.veh, storm_sound(SCRAPE), DRAGGED + 16 * slot, false); noise(f, s.veh, ZAP, body(v) + 0x40, true); noise(f, s.veh, CRUNCH, body(v) + 0x40, true); noise_at(f, s.veh, SHOCK, place(v), .8f);
    hurt(f, s.veh, v, T_ARC, TOUCH_DMG, k->at); rumble(f, v); shake(f, v, .7f); if (!s_bone) { lasting(f, s, 2, EMBER, body(v) + 0x10, { 0, 0, 1.5f }, 1.2f); lasting(f, s, 3, 0x51, body(v) + 0x10, { 0, 0, -1.5f }, 1); puff(f, 0x5C, place(v) + V3{ 0, 0, 1 }, 1); }
    tell("the skull of player %u at %.0f %.0f %.0f has player %u, %.0f ft away", player(s.veh), k->at.x, k->at.y, k->at.z, player(v), k->first);
}
void skull_tick(Game& f, Special& s, Skull& k, float d)
{
    if (s.st == BURSTS) { const float w = lim(1 - s.t / .7f, 0, 1); glow(f, s, V3{ k.at.x, k.at.y, k.ground + 8 }, V3{ 5, 2.2f, .9f } * (w * w), 110, 0); if (s.t >= .7f) done(f, s); return; }
    if (s.st == SKULL) {
        skull_looks(f, s, k, 0, d);
        if (k.age > WHIP_FROM && own(s.veh)) { V3 to; if (const uint32_t v = whipped(f, s, k, to)) { skull_place(s, to); rumble(f, s.veh); enter(f, s, DRAG, handle(f, v)); return; } }
        /* a part of a boss on its way: it bursts there (the burst itself is then too late for the same part) */
        if (own(s.veh) && boss_here() && hurt_things(f, s.veh, k.at, 9, T_ARC, SKULL_DMG, 1.5f) > 0) { enter(f, s, BURSTS); return; }
        if (k.age >= (own(s.veh) ? SKULL_LIFE : SKULL_LIFE + .4f)) enter(f, s, BURSTS, 0, !own(s.veh));
        return; }
    const uint32_t v = object(f, s.target), held = v && v == k.held && alive(v) ? v : 0; skull_looks(f, s, k, held, d); if (held) k.over = lim(k.over + d / .7f, 0, 1);
    if (held && (s.wait_ -= d) <= 0) { s.wait_ = k.under ? .3f : .16f; rumble(f, held); }      /* he feels it in his hands: by the clock */
    for (; s.tick < DRAG_TIME - .05f && s.tick <= s.t; s.tick += .25f) if (held && s.tick >= HELD_FROM && holds(held) == &k) { hurt(f, s.veh, held, T_ARC, HELD_DMG, k.at); if (k.under && (int)(s.tick * 4) % 3 == 0) noise(f, s.veh, ZAP, body(held) + 0x40, true); }
    if (k.under && s.humming && rd(HAND + 16 * slot_of(s) + 12)) ended(f, s, 3);      /* no dust any more */
    const bool shield = held && rf(held + V_SHIELD) > 0; s.blind = shield ? s.blind + d : 0;
    if (own(s.veh) && s.t < DRAG_TIME) {
        if (s.blind > .1f) { tell("player %u is free under his shield", player(held)); enter(f, s, SKULL); return; }      /* it goes on without him */
        if (held && holds(held) != &k) { tell("player %u belongs to another skull", player(held)); enter(f, s, SKULL); return; }      /* ours goes on */
        if (!held || k.stuck > DRAG_STUCK || len(place(held) - k.at) > DRAG_LOST) { tell("the skull of player %u lets go: %s", player(s.veh), !held ? "there is nobody any more" : k.stuck > DRAG_STUCK ? "something holds him" : "too far away"); enter(f, s, BURSTS); return; } }
    if (s.t >= DRAG_TIME) enter(f, s, BURSTS, 0, !own(s.veh));
}
/* ---- the turbine ---- */
bool turbine_on(uint32_t at, uint32_t v) { const Special* s = find(at); return s && v && s->car == DRAGULA && s->st == TURBINE && !s->over && s->t > .5f * HOWL && s->t < HOWL + PUSH_TIME + .3f && !(s->burnt >> (player(v) & 31u) & 1u) && enemy(at, v); }
void turbine_hit(Game& f, uint32_t at, uint32_t v)      /* he was rammed: once in a use */
{
    Special& s = *find(at); s.burnt |= 1u << (player(v) & 31u); const V3 way = unit(place(v) - place(at)), p = place(at) + front(at) * 11; const float pace = lim(len(speed(at)) * .3f, 25, 60); burn(f, v, at, 1); shove(f, v, speed(v) + way * pace + V3{ 0, 0, 16 }, turning(v) + V3{ 0, 0, 2 });
    puff(f, 0x14, p, 1.6f); puff(f, 0x12, p, 1.2f); puff(f, 0x2E, p, 1); sound(f, s, BANG, true); sound(f, s, CRUNCH, true); rumble(f, at); rumble(f, v); shake(f, at, .5f); shake(f, v, .8f);
}
void turbine_tick(Game& f, Special& s, float d)
{
    const uint32_t v = s.veh, pad = rd(v + V_PAD); Jet& j = s_jets[slot_of(s)]; const bool push = s.t > HOWL && s.t < HOWL + PUSH_TIME, brakes = own(v) && pad && rf(pad + 0x68) > .5f; if (own(v) && shocked(v)) { done(f, s); return; }
    turbine_howls(f, s);
    if (push && own(v) && !brakes && !hangs(v)) {      /* in the air half as hard, and never upwards: it is no aeroplane */
        const bool air = f.virt(v, 0x15C) & 0xFFu; V3 y = front(v); if (air && y.z > 0) y.z = 0; V3 u = speed(v); float l = dot(u, y); if (l < PUSH_TOP) { u = u + y * ((air ? .5f : 1) * PUSH_HARD * d); l = dot(u, y); if (!air && l >= 0 && l < PUSH_KICK) u = u + y * (PUSH_KICK - l); shove(f, v, u, turning(v)); } }      /* a car that stands is held by its tyres, which eat every small push: it has to be torn loose first */
    if (push) {
        if ((s.gap -= d) <= 0) { s.gap = .12f; rumble(f, v); } if ((s.wait_ -= d) <= 0) { s.wait_ = .4f; shake(f, v, .16f); }      /* by the clock */
        for (; s.tick <= s.t; s.tick += .2f) if (j.heat > .5f) each_car([&](uint32_t c) {      /* who is in the jet? The victim's PC takes his points */
            if (!enemy(v, c) || rf(c + V_SHIELD) > 0) return; float& had = s.jet[player(c) % TM_DRIVERS]; const V3 r = place(c) - out_there(v, LENS); const float back = -dot(r, front(v)); const V3 off_ = r + front(v) * back; if (back < 0 || back > JET_LONG + 6 + longer(c, unit(flat(front(v)))) || len(off_) > 6 + .12f * back + longer(c, unit(flat(off_))) || !free_line(f, place(v) + V3{ 0, 0, 2 }, place(c) + V3{ 0, 0, 2 })) return;
            burn(f, c, v, 1); if (had < JET_MOST) { had += JET_DMG; hurt(f, v, c, T_ARC, JET_DMG, place(v)); } });
        hurt_things(f, v, place(v) + front(v) * 10, 9, T_ARC, PUSH_DMG, PUSH_TIME + 1);
        glow(f, s, out_there(v, LENS + V3{ 0, -5, 1 }), V3{ 3.2f, 1.35f, .45f } * (j.heat * (.85f + .15f * std::sin(s.t * 47))), 55, 0); }
    if (!s_bone) {      /* the program's own fire for the jet: a cone out of the lens */
        const uint32_t m = PLACE + 0x40u * slot_of(s); const V3 a = side(v), b = up(v), c = front(v) * -1, p = out_there(v, LENS); wv(m, a); wv(m + 16, b); wv(m + 32, c); wv(m + 48, p, 1);
        if (push && !rd(HAND + 16 * slot_of(s))) { lasting(f, s, 0, 0x0C, m, {}, 3); lasting(f, s, 1, COMET, m, { 0, 0, 3 }, 2.6f); lasting(f, s, 2, COMET, m, { 0, 0, 9 }, 3.4f); lasting(f, s, 3, EMBER, m, { 0, 0, .5f }, .8f); } }
    if (s.t >= HOWL + PUSH_TIME) { j.on = false; sound(f, s, storm_sound(DIES)); done(f, s); }
}
void dg_tick(Game& f, Special& s, float d)
{
    if (s.st < SKULL || s.over) return; if (s.st == TURBINE) { turbine_tick(f, s, d); return; }
    if (Skull* k = skull_of(s)) skull_tick(f, s, *k, d); else done(f, s);
}
/* Time goes on for all skulls and jets: once a frame, not while the game is paused. They live longer than the attack: the fireball, the last heat. */
void skulls_on(Game&, float d)
{
    s_holding = 0; bool any = s_nmore_jets > 0; s_nmore_jets = 0;
    for (auto& k : s_skulls) if (k.of) {
        any = true; if (k.held && k.boom < 0) { const uint32_t n = player(k.held) & 31u; s_holding++; s_had[n] = now(); s_had_of[n] = k.of; } k.age += d; k.turn = std::fmod(k.turn + d * (k.age < k.go[1] ? 11.f : k.held ? 6.f : 2.6f), 6.28319f); k.sweep += 6.28319f * (k.age < k.go[1] ? WHIP_FLIES : WHIP_TURNS) * d; if (k.sweep > 100 && k.swept > 100) k.sweep -= 94.24778f, k.swept -= 94.24778f;
        if (k.boom >= 0) { k.boom += d; if (k.boom > 3.5f) { k = Skull{}; continue; } if (k.boom > 1.2f) k.held = 0; continue; }
        if (k.fades >= 0 && (k.fades -= d) < 0) { k = Skull{}; continue; } skull_moves(k); }
    for (auto& j : s_jets) if (j.of) { any = true; j.age += d; const float to = j.on ? j.age < HOWL ? .35f * j.age / HOWL : 1 : 0; j.heat = lim(j.heat + lim(to - j.heat, -d / .6f, d / .25f), 0, 1); if (!j.on && j.heat <= 0) j = Jet{}; }
    s_skulls_on = any;
}
void dg_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1) return;
    if (alt && !rear) { take_round(f, s); enter(f, s, TURBINE); } else skull_fire(f, s, rear);
}

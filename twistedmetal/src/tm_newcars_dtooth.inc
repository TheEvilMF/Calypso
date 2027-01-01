// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Dark Tooth, 929 (part of tm_newcars_special.cpp) ----
 *   Flaming Headbutt   the clown's head on his roof tears itself off, swells, rises on its burning hair, turns round to its own driver and laughs at him; laughing it flies away backwards, whirls round and strikes its prey three times: from above, again
 *                      from above, and flat along the road, face first; each time a column of fire, and between the blows it turns round and laughs again (from behind the truck one saw only the flames of its hair, 12-29; the prey's own view looks the same
 *                      way). Then it flies home, at its driver's face, whirls round, lands crooked and snaps straight. Meanwhile his neck burns, and he drives, shoots and rams on.
 *   Popsicle           (alternate, and to the rear) the hatches at his sides bang open and two fat ropes of black ice cream with pink swirls shoot out, outwards, up, and wind round each other before they come down on the nearest enemy, up to 185 ft away.
 *                      It climbs over his car and freezes: he sits in a giant popsicle, half see-through, with a bite out of one corner and the stick out of the top, slides on like a block of ice and cannot steer; pressing buttons breaks him out sooner.
 *                      Anybody who rams it with 20 mph or more smashes it: the car is thrown, 20 + 50 points. Nobody does: after 3.5 s it cracks by itself, 20 + 10. Then nobody can freeze him for 2 s. All points are Dark Tooth's.
 *   His hair           six jets of fire behind the temples, always: on the roof and in flight.
 * WHO DECIDES. The PC of the driver: whom the head follows, and where it comes down: he fixes the spot DKT_DIVE seconds before every blow and says so (DKT_BLOW), so on every PC it falls that long after the word, on the same spot.
 * The PC of the victim: whether he stands there and what he loses, by the place of his own car: every PC works that out for all cars, and the one that drives the car counts; also whether the ropes meet him, whether he freezes, who rams the popsicle. All else every PC works out by its
 * own clock from the moment it was told; a word that never comes is made up for: the head goes home.
 * Escape: the head aims by how its prey drove a moment ago (DKT_LAGS): who drives straight on is hit in full, who turns hard, brakes or takes his turbo gets the edge or nothing. The shield holds.
 * Everything goes by time, never by picture. Sizes come from the owner's model (a tool of ours) by the scale of cars_lore.md, 3.80 ft to its metre: DKT_PIN to DKT_DOORS below, in one place. */
constexpr bool DKT_READY = true;       /* true when it can be played: until then he fires his lender's special and nothing in here runs but on, draw and gone. To try the unfinished one: TM_NEWCAR_READY=1 for every program of the test */
constexpr const char *DKT_MAIN = "Flaming Headbutt", *DKT_ALT = "Popsicle";      /* the line that names a hit */
enum { DKT_HEAD = 0x17 /* the head wakes and leaves; word: his prey (handle), or 0 */, DKT_BLOW = 0x18 /* it dives at the place; word: number 0 to 2 << 10 | its prey + 1, 0 = nobody */, DKT_HOME = 0x19 /* it flies home */,
       DKT_SPRAY = 0x1A /* both ropes leave for the place; word: 1 << 11 to the rear | its prey + 1, 0 = nobody */ };
/* ---- his body: the car's space, feet, x to his right, y ahead, z up, the road at -3.5 ---- */
constexpr V3 DKT_PIN{ 0, 13.57f, 16.89f } /* the middle of the head */, DKT_JET[3] = { { 4.4f, -4.1f, -1.35f }, { 5.15f, -4.9f, .6f }, { 5.35f, -4.1f, 2.36f } } /* the outlets behind the right temple, from the middle of the head; the left ones are their mirror */,
             DKT_NECK{ 0, 13.2f, 13.1f } /* where he burns without it */, DKT_PIPE{ 2.4f, 11.4f, 13.1f } /* the torn pipes, right and left */, DKT_EYES{ 0, 5.4f, 1.6f } /* before the head's face */,
             DKT_HATCH[2] = { { 7.8f, -8.7f, 7.6f }, { -7.8f, -5, 7.6f } } /* the middle of the hatches at his sides, the right one stands further back */, DKT_DOORS{ 3, -19.8f, 2.2f } /* of the back doors */, DKT_SEAT{ 0, -42, 34 } /* where his driver's view stands (tm_newcars_rows.inc, his first view) */;
constexpr float DKT_CROWN = 4.2f /* from the middle of the head to its crown and to its chin */, DKT_OVER = 20.4f /* from the road to the middle of the head on the roof */;
/* ---- the headbutt ---- */
constexpr float DKT_WAKES = .40f, DKT_RISES = .34f, DKT_STARES = .26f, DKT_DIVE = .30f, DKT_UP = .54f /* from the first blow to over his prey again */, DKT_ROUND = .64f /* from the second to where it starts along the road */, DKT_FAST = 300 /* ft/s on its way to its prey */, DKT_LANDS = .34f, DKT_WAITS = .9f /* so long another PC waits for the word */,
                DKT_HIGH = 5.5f /* it rises over the roof: higher, and its crown is out of its driver's picture */, DKT_ABOVE = 21 /* over its prey */, DKT_LOW = 28 /* a ceiling lower than that over the road: it stays on the road */, DKT_ALONG = 58 /* the third starts so far away */, DKT_REACH = 260, DKT_CONE = .5f, DKT_NEXT = 95 /* its prey is gone: the next one within that */,
                DKT_GIANT = 1.55f /* so much larger is it while it is away: at 110 ft it was a small flame behind the name (seen 12-29) */, DKT_CLOSER = 1.5f /* seconds: its driver's view goes nearer from the first blow on, the way there and home again included */, DKT_SETTLE = .45f /* .. of them the way home */,
                DKT_LAGS = .42f, DKT_AHEAD[3] = { 60, 110, 160 } /* nobody there */, DKT_DMG[3] = { 24, 24, 27 }, DKT_BY = 8, DKT_FULL = 3.5f /* from the spot to his side: a full hit */, DKT_EDGE = 12, DKT_TALL = 14, DKT_THROWS[2] = { 52, 50 } /* the third: along the road, up */;
/* ---- the popsicle ---- */
constexpr float DKI_REACH = 185, DKI_BACK = 130 /* to the rear */, DKI_EMPTY = 95 /* nobody there: so far */, DKI_OPENS = .09f /* the hatches */, DKI_POURS = .58f /* so long it comes out */, DKI_FAST = 200 /* ft/s */, DKI_HOMES = 26 /* ft/s that it can be off */, DKI_THICK = 2.0f /* half a rope's width, ft */, DKI_MEETS = 2.6f /* so near to a car it touches him */,
                DKI_COVERS = .42f /* until it has climbed over him */, DKI_TURNS = .62f /* until that is ice */, DKI_LASTS = 3.5f, DKI_WARNS = .8f /* it cracks so long before it breaks */, DKI_AGAIN = 2, DKI_RAM = 29.3f /* 20 mph */, DKI_SLIDES = .42f /* 1/s: what the road takes of his speed */, DKI_LIFT = 27, DKI_MELTS = 4.2f /* a heap on the road */,
                DKI_COLD = 20, DKI_SMASH = 50, DKI_CRACKS = 10 /* points */;
constexpr uint32_t V_MASHED = 0x4D58u /* what he has pressed so far */, V_THAWS = 0x4D60u /* seconds left */, V_ARC = 0x4D64u /* until the next lightning round him */, V_ARC_LIGHT = 0x4D68u, V_FROZEN_HURT = 0x4D74u, V_FROZEN_BY = 0x420Cu /* a player */;

/* ---- our memory: for each car six matrices, eight emitters and a point; for each popsicle a point (nothing of the program lies there, tm_newcars.h) ---- */
constexpr uint32_t DKT_MEM = 0x7F248000u, DKI_MEM = DKT_MEM + 0x200u * (uint32_t)SLOTS; static_assert(DKI_MEM + 0x10u * (uint32_t)SLOTS <= 0x7F24C000u, "White Widow's block begins there");
constexpr uint32_t dkt_matrix(uint32_t slot, int i) { return DKT_MEM + 0x200u * slot + 0x40u * (uint32_t)i; }
constexpr uint32_t dkt_fire(uint32_t slot, int i) { return DKT_MEM + 0x200u * slot + 0x180u + 4u * (uint32_t)i; }      /* 0 to 5 his hair */
constexpr uint32_t dkt_point(uint32_t slot) { return DKT_MEM + 0x200u * slot + 0x1A0u; }      /* where the head is: its noises go with it */
constexpr uint32_t dki_point(int i) { return DKI_MEM + 0x10u * (uint32_t)i; }      /* where the ice is: its noise goes with it */

enum DktLeg { DKT_ON_ROOF, DKT_WAKE, DKT_RISE, DKT_LOOK, DKT_CHASE, DKT_DIVES, DKT_BOUNCE, DKT_FLIES, DKT_LAND };
struct Dkt {      /* what one of them has going */
    uint32_t v; int said;                                       /* which of the two hits now, 0 or 1 */
    int leg, blow; float age, at, lasts;                        /* the piece of the head's way; the next blow; since the use began, in this piece, how long it takes */
    uint32_t prey, seed, obj; V3 to, spot, mark, up, way, lag, over;      /* its prey (handle), the drawn head; where its middle stops, the place on the road below it; where it strikes when nobody is there; the ground, the way of the blow; how its prey drove a moment ago; the place over its prey where this piece ends */
    uint32_t seen; V3 goal, shift, eye, turned;                 /* the car it had its eye on; that place without the shift, what is left of the way to it from the last one's, the same for its face: when its prey dies or another comes it swings over, it does not jump */
    Pose from, is; bool away, low, ground; float high, look;     /* where this piece began, where it is; off the roof; no room above: along the road; the spot lies on the road; how far it can rise; until the next look for a ceiling */
    float hot[6], bright;                                       /* the size of each jet of his hair, 0: none */
    float pink;                                                 /* 0..1 how far his hatches are open */
    float closer, turns, slabs[3], ducks, asks; int ask; };      /* so long has the view been nearer; how far it looks to the side; what is over him, over the half way to his view and over his view, so high may it stand over his middle (0: as high as it likes), until the next look, which of the three */
Dkt s_dkt[SLOTS];
struct DktRing { V3 at, up; float age, how; uint32_t seed; bool on, great /* the third blow */; } s_dkt_rings[24];
int s_dkt_six;      /* so many heads burn with all six jets in this picture */
Dkt& dkt_of(const Special& s) { Dkt& q = s_dkt[slot_of(s)]; if (q.v != s.veh) { q = Dkt{}; q.v = s.veh; } return q; }

/* ---- small things ---- */
Pose dkt_look_at(V3 way, V3 at) { Pose p; p.p = at; p.y = unit(way); p.x = unit(V3{ p.y.y, -p.y.x, 0 }); if (len(V3{ p.y.x, p.y.y, 0 }) < .05f) p.x = { 1, 0, 0 }; p.z = cross(p.x, p.y); return p; }
Pose dkt_turned(const Pose& a, float pitch, float yaw, float roll)      /* about its own axes, degrees: nose up, to the left, to the right side down */
{
    const auto rot = [](V3& u, V3& w, float deg) { const float r = deg * .0174533f, c = std::cos(r), s = std::sin(r); const V3 o = u; u = o * c + w * s; w = w * c - o * s; }; Pose p = a; rot(p.y, p.z, pitch); rot(p.x, p.y, yaw); rot(p.z, p.x, roll); return p;
}
Pose dkt_roof(uint32_t v) { Pose p = pose_of(v); p.p = out_there(v, DKT_PIN); return p; }
float dkt_eye(V3 p) { float best = 1e9f; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) { const uint32_t c = CAMERAS + 0x24A0u * i; if (rd(c - 0x1E30u + 0x24A0u) == 1) best = std::fmin(best, len(rv(c + 0x150u) - p)); } return best; }      /* to the nearest view of this PC */
float dkt_big(const Dkt& q)      /* the head: it swells as it rises and is itself again when it is home */
{ const float x = q.lasts > 0 ? lim(q.at / q.lasts, 0, 1) : 1, k = q.leg == DKT_RISE ? smooth(x) : q.leg == DKT_FLIES ? 1 - smooth(x) : q.leg >= DKT_LOOK && q.leg <= DKT_BOUNCE ? 1.f : 0.f; return 1 + ((q.low ? 1.2f : DKT_GIANT) - 1) * k; }
constexpr float DKT_TOP = DKT_CROWN * DKT_GIANT;      /* from its middle to its crown while it is away */
void dkt_sized(uint32_t o, float size) { if (o) wf(o + 0x5C, size); }
/* A thing of ours in the scene: a mesh of the car's own file, drawn by the program. */
uint32_t dkt_thing(Game& f, uint32_t mesh, float size)
{
    if (!mesh || vm_read16(0x172966Au) < 60 /* so many are free: never the last ones */) return 0; const uint32_t o = f.go(0x3B6060u, { rd(0x11B12D8u) + 0x1D0u }); if (!o) return 0;
    f.go(0x9A2020u, { o, mesh }); wf(o + 0x5C, size); f.go(0x99A948u, { o, 1 }); return o;
}
void dkt_thing_at(uint32_t o, const Pose& p) { if (!o) return; wv(o + 0x10, p.x); wv(o + 0x20, p.y); wv(o + 0x30, p.z); wv(o + 0x40, p.p, 1); }
void dkt_thing_ends(Game& f, uint32_t& o) { if (o && rd(o + 0x64) == rd(0x11B12D8u) + 0x1D0u) f.go(0x3B6294u, { rd(0x11B12D8u) + 0x1D0u, o }); o = 0; }
uint32_t dkt_mesh(uint32_t v) { for (const auto& m : s_models) if (m.veh == v && v) return m.shot[0]; return 0; }      /* class 4018: the head */
/* A fire of ours at a matrix that we move: d the word that remembers it. */
void dkt_fire_ends(Game& f, uint32_t d) { if (rd(d)) f.go(0x694390u, { d, 0 }); wr(d, 0); }
/* A new emitter holds the place of whatever burned in its slot before, and its first particles are strewn between there and here, with that speed: a streak across the whole picture (seen 12-29). So it is told where it is, now and a moment ago. */
void dkt_fire_here(uint32_t e, uint32_t m, V3 at)
{
    if (!e) return; const V3 x = rv(m), y = rv(m + 16), z = rv(m + 32), p = rv(m + 48) + x * at.x + y * at.y + z * at.z; for (uint32_t to : { e + 0x14B0u, e + 0x14F0u }) wv(to, x), wv(to + 16, y), wv(to + 32, z), wv(to + 48, p);
}
uint32_t dkt_fire_on(Game& f, uint32_t d, uint32_t m, uint32_t id, V3 at, float scale)
{
    dkt_fire_ends(f, d); const uint32_t p = f.local(0x100); wv(p, at); const uint32_t e = f.go(0x691BE8u, { m + 0x30, m, id, 0, p, 0, 0 }, { scale }); if (!e) return 0;
    wr(e + 0x15DCu, rd(e + 0x15DCu) & 0x7FFFFFFFu); wr(d, e); f.go(0x6918D0u, { d }); dkt_fire_here(e, m, at); return e;
}
/* Rows of the program's particles that nothing uses (specials_particle_users.txt; claimed in our notes). The flame is made from 0x2C, a film of real fire that goes from yellow to a dark red: tongues that taper, blown back while he drives. */
constexpr uint32_t DKT_FLAME = 0x78, DKT_TIPS = 0x79; void look_row(const Look& k);
constexpr Look DKT_LOOKS[] = {
    { DKT_FLAME, 0x2C, 0, { 12, 18 }, 1.2f, { 0, 18 }, { 1.2f, 2 },    .94f, { 0, .5f }, { 1.2f, 2 }, KEEP, KEEP, KEEP, 0, {} },
    { DKT_TIPS,  0x14, 0, {  8, 18 }, .8f,  { 0, 40 }, { .7f, 1.3f },  .3f,  { 1, 4 },   { .10f, .18f }, KEEP, KEEP, KEEP, 0, {} } };      /* sparks that leave the ends of it */
void dkt_looks()
{
    constexpr uint32_t mark = 0xF7CD78u + 0x58u * DKT_TIPS + 8; if (rf(mark) == DKT_LOOKS[1].life[0] && rf(mark + 8) == DKT_LOOKS[1].rate) return;
    for (const Look& k : DKT_LOOKS) { look_row(k); for (uint32_t i = 0; i < 0x40; i += 4) wr(0xF6FC20u + 0x120u * k.id + 0xC4 + i, rd(0xF6FC20u + 0x120u * k.from + 0xC4 + i)); }      /* the colours over the life stay its own */
    constexpr uint32_t c = 0xF6FC20u + 0x120u * DKT_FLAME; for (uint32_t i = 0; i < 8; i++) { const float x = (float)i / 7; wf(c + 0x2C + 4 * i, .07f - .23f * x); wf(c + 0x9C + 4 * i, .06f + .1f * x); vm_write8(c + 0xC8 + 8 * i, (uint8_t)(110 - 90 * x)); }      /* it widens, then tapers; it rises; how much it glows */
}
/* His fire: the title's own burning particles, attached to matrices of ours whose third axis is the way of the jet. */
constexpr uint32_t DKT_NECK_FIRE = 0x2C;
void dkt_hair(Game& f, const Special& s, Dkt& q)
{
    dkt_looks(); const uint32_t slot = slot_of(s), node = rd(s.veh + 0xAE10u); const float l = dkt_eye(q.is.p); const bool whole = node && vm_read8(node + 1) > 1 /* his own body: another one has no head */, had = q.hot[0] > 0; int n = !whole && !q.away ? 0 : l < (had ? 300.f : 260.f) && s_dkt_six < 5 ? 6 : l < 800 ? 2 : 0; if (n == 6) s_dkt_six++;
    constexpr int ORDER[6] = { 0, 3, 1, 4, 2, 5 }; const bool big = q.leg != DKT_ON_ROOF && q.leg != DKT_LAND;
    for (int k = 0; k < 6; k++) {
        const int i = ORDER[k], row = i % 3; const float left = i < 3 ? 1.f : -1.f; const uint32_t d = dkt_fire(slot, i), m = dkt_matrix(slot, i); const bool lit = n == 6 || (n == 2 && row == 1), grown = big && (q.leg != DKT_WAKE || q.at > .06f + .055f * (float)k); const float want = !lit ? 0 : (n == 2 ? 1.7f : 1.f) * (grown ? q.leg == DKT_WAKE ? 1.3f : 1.9f : 1.f);
        if (want <= 0 && q.hot[i] <= 0) continue; const V3 o{ DKT_JET[row].x * left, DKT_JET[row].y, DKT_JET[row].z }, w = unit(row == 0 ? V3{ .42f * left, -.88f, .22f } : row == 1 ? V3{ .4f * left, -.76f, .52f } : V3{ .26f * left, -.62f, .75f }); Pose p; p.z = unit(q.is.x * w.x + q.is.y * w.y + q.is.z * w.z); p.x = unit(cross(q.is.y, p.z)); p.y = cross(p.z, p.x); p.p = outof(q.is, Pose{ {}, {}, {}, o * dkt_big(q) }).p;
        wv(m, p.x); wv(m + 16, p.y); wv(m + 32, p.z); wv(m + 48, p.p, 1);
        if (want != q.hot[i]) { if (want > 0) { if (dkt_fire_on(f, d, m, DKT_FLAME, {}, want)) { if (grown && q.leg == DKT_WAKE) bang(f, s.veh, A_LIT, q.is.p, .45f, -.3f + .15f * (float)k); } else q.hot[i] = 0; } else dkt_fire_ends(f, d); q.hot[i] = rd(d) ? want : 0; } }
}

bool dkt_has(int st) { return st >= DKT_HEAD && st <= DKT_SPRAY; }
bool dkt_placed(int st) { return st == DKT_BLOW || st == DKT_SPRAY; }      /* skull_place(s, p) before enter(); the others read skull_place(s) */
bool dkt_flight(int st) { return st >= DKT_HEAD && st <= DKT_HOME; }
bool dkt_runs_on(int was, int st) { return dkt_flight(was) && dkt_flight(st); }
uint32_t dkt_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(DARKTOOTH, dkt_of(s).said) : 0; }
void dkt_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) dkt_of(*s).said = what; five_words(DARKTOOTH, DKT_MAIN, DKT_ALT); hurt(f, from, v, T_WIND, points, at); }
uint32_t dki_prey(Game& f, uint32_t me, bool rear); uint32_t dkt_aim(Game& f, const Special& s, bool alt, bool rear) { return alt || rear ? dki_prey(f, s.veh, rear) : nearest(f, s.veh, DKT_REACH, DKT_CONE); }
bool dkt_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so */
{
    if (dkt_placed(st)) return len(skull_place(s) - place(s.veh)) < 800; const uint32_t v = st == DKT_HEAD && target ? object(f, target) : 0; return st != DKT_HEAD || !target || (v && enemy(s.veh, v));
}
uint32_t dkt_prey(Game& f, const Special& s, const Dkt& q) { const uint32_t v = q.prey ? object(f, q.prey) : 0; return v && enemy(s.veh, v) ? v : 0; }

/* ---- the head ---- */
/* Where it is now: worked out from the clock and the car as it stands after its physics, so it never lags behind the roof. */
Pose dkt_pose(Game& f, const Special& s, const Dkt& q)
{
    const Pose roof = dkt_roof(s.veh); const float x = q.lasts > 0 ? lim(q.at / q.lasts, 0, 1) : 1, a = q.age; const uint32_t e = dkt_prey(f, s, q); const V3 aim_ = (e ? place(e) + V3{ 0, 0, 1 } : q.mark) + q.turned;
    const auto facing = [&](V3 at, float pitch, float yaw = 0, float roll = 0) { V3 r = aim_ - at; if (len(r) < 1) r = front(s.veh); return dkt_turned(dkt_look_at(r, at), pitch, yaw, roll); };
    const auto between = [](const Pose& p, const Pose& to, float k, V3 at) { return turned_by(mix(quat(p), quat(to), k), at); };
    const auto at_us = [&](V3 at, float laugh, float yaw = 0) { return dkt_turned(dkt_look_at(place(s.veh) + front(s.veh) * DKT_SEAT.y + V3{ 0, 0, DKT_SEAT.z } - at, at), 13 * laugh * std::sin(38 * a), yaw, 9 * laugh * std::sin(19 * a)); };      /* its face to its own driver, wherever it is: its jaw goes up and down */
    const auto whirls = [&](const Pose& p, const Pose& to, float k, V3 at) { return between(p, dkt_turned(to, 0, 180 * (1 - k), 0), k, at); };      /* from one side to the other: always the same way round, never over its crown */
    if (q.leg == DKT_ON_ROOF) return roof;
    if (q.leg == DKT_WAKE) { const float k = smooth(x) * (.4f + .6f * x); Pose p = dkt_turned(roof, 5 * k * std::sin(47 * a), 3 * k * std::sin(39 * a), 4 * k * std::sin(58 * a)); p.p = p.p + (roof.x * (.16f * std::sin(71 * a)) + roof.y * (.14f * std::sin(83 * a)) + roof.z * (.3f * x * x + .1f * std::sin(97 * a))) * k; return p; }      /* it tugs at what holds it */
    if (q.leg == DKT_RISE || q.leg == DKT_LOOK) {
        const float k = q.leg == DKT_LOOK ? 1 : 1 - (1 - x) * (1 - x), t = q.leg == DKT_LOOK ? 1 : smooth(lim(1.25f * x, 0, 1)); const V3 at = roof.p + V3{ 0, 0, q.high * k + (q.leg == DKT_LOOK ? .4f * std::sin(9 * a) : 0) }; return whirls(roof, at_us(at, t), t, at); }      /* it turns round and laughs */
    if (q.leg == DKT_CHASE) { const float k = smooth(x), t = smooth(lim(2 * x - 1, 0, 1)); V3 at = q.from.p + (q.over - q.from.p) * k; at.z += .12f * std::fmin(len(q.over - q.from.p), 60.f) * std::sin(3.14159f * k) * (q.low ? 0 : 1); return between(q.from, whirls(at_us(at, 1 - t), facing(at, q.low ? 0.f : -10 * t), t, at), lim(4 * x, 0, 1), at); }      /* backwards at first */
    if (q.leg == DKT_DIVES) {
        const bool flat_ = q.blow == 2 || q.low; const float k = flat_ ? .35f * x + .65f * x * x : x * x * (.35f + .65f * x); const V3 at = q.from.p + (q.to - q.from.p) * k, r = q.to - q.from.p; Pose p = dkt_look_at(len(r) > 1 ? r : V3{ 0, 0, -1 }, at);
        p = flat_ ? dkt_turned(p, 5 * std::sin(64 * a), 0, 7 * std::sin(41 * a)) : dkt_turned(p, 38 * x /* its crown goes first */, 0, 0); return between(q.from, p, lim(5 * x, 0, 1), at); }
    if (q.leg == DKT_BOUNCE && q.blow > 2) { Pose p = dkt_turned(q.from, 34 * smooth(x), 0, 0); p.p = q.from.p + (q.over - q.from.p) * x; return p; }      /* through him: his forehead goes up */
    if (q.leg == DKT_BOUNCE) {
        const bool round = q.blow == 2 || q.low; const float k = smooth(x), h = 1 - std::pow(1 - x, 2.4f); V3 at = q.from.p + (q.over - q.from.p) * k; at.z = round ? q.from.p.z + (q.over.z - q.from.p.z) * k + 36 * x * (1 - x) : q.from.p.z + (q.over.z - q.from.p.z) * h;
        const float in = smooth(lim(4.5f * x, 0, 1)), out = smooth(lim((x - .62f) / .38f, 0, 1)); const Pose us = whirls(q.from, at_us(at, 1), in, at); return out > 0 ? whirls(us, dkt_turned(dkt_look_at(q.way, at), round ? 0.f : -16.f, 0, 0), out, at) : us; }      /* round to us, it laughs, and round again to him */
    if (q.leg == DKT_FLIES) { const float k = smooth(x), bow = 4 * k * (1 - k), in = smooth(lim(4 * x, 0, 1)), out = smooth(lim((x - .55f) / .4f, 0, 1)); const V3 at = q.from.p + (roof.p - q.from.p) * k + V3{ 0, 0, (q.low ? 3 : 15) * bow + 1.2f * (1 - k) }; const Pose us = whirls(q.from, at_us(at, 1 - out), in, at); return dkt_turned(out > 0 ? whirls(us, roof, out, at) : us, 0, 0, 22 * smooth(lim(4 * x - 3, 0, 1))); }      /* at its driver's face, and round again */
    const float t = q.at, snap = lim((t - .2f) / .06f, 0, 1), swing = std::exp(-9 * t); Pose p = dkt_turned(roof, 3 * swing * std::sin(60 * t), 13 * (1 - snap), (22 - 7 * swing * std::sin(50 * t)) * (1 - snap) - 5 * snap * std::exp(-18 * std::fmax(t - .26f, 0.f)) * std::cos(70 * t)); p.p = p.p + roof.z * (.75f * (1 - snap)); return p;      /* crooked; then it snaps straight */
}
void dkt_next(Dkt& q, int leg, float lasts) { q.at -= q.lasts; if (!(q.at >= 0 && q.at < 1)) q.at = 0; q.leg = leg; q.lasts = lasts; q.from = q.is; }
/* Where it waits before the next blow: over its prey, or for the third (or under a ceiling) on the road before him. */
void dkt_over(Game& f, const Special& s, Dkt& q)
{
    const uint32_t e = dkt_prey(f, s, q); Ground g; const V3 him = e ? place(e) : q.mark; const float road = ground(f, him, 60, g) ? g.z : him.z - 3; if (e) { const V3 d = flat(him - (q.blow == 2 ? place(s.veh) : q.from.p)); if (len(d) > 6) q.way = unit(d); }
    if (q.blow == 2 || q.low) {      /* so far back as nothing stands between */
        V3 at = him - q.way * DKT_ALONG; const V3 eye = V3{ him.x, him.y, road + 5 }; at.z = road + 5; if (!free_line(f, eye, at) && !object(f, vm_read16(f.local(0) + 0x2Au))) { const float l = len(flat(rv(f.local(0) + 0x40u) - eye)) - 6; at = eye - q.way * lim(l, 10, DKT_ALONG); }
        if (ground(f, at, 30, g) && std::fabs(g.z - road) < 14) at.z = g.z + DKT_CROWN * (q.low ? 1.2f : DKT_GIANT) + 1; q.goal = at; return; }
    float high = DKT_ABOVE; if (const float r = roof_over(f, V3{ him.x, him.y, road }); r > 0) high = lim(r - DKT_TOP - 1, DKT_CROWN + 4, DKT_ABOVE); q.goal = V3{ him.x, him.y, road + high } - q.way * 5; if (him.z - road > 9) q.goal.z = him.z + 3 + .7f * high;
}
void dkt_leaves(Game& f, const Special& s, Dkt& q) { dkt_over(f, s, q); q.over = q.goal; q.shift = {}; }      /* a new piece of its way begins here */
void dkt_lost(Dkt& q) { dkt_next(q, DKT_FLIES, 1.1f); q.at = 0; q.blow = 3; }      /* the word never came: it flies home */
/* The driver's PC: the spot is fixed. */
void dkt_fix(Game& f, Special& s, Dkt& q)
{
    uint32_t e = dkt_prey(f, s, q); V3 p; Ground g;
    if (!e) {      /* nobody, or he is gone: whoever is near the head now */
        float best = q.prey || q.blow ? DKT_NEXT : 50; each_car([&](uint32_t v) { if (!enemy(s.veh, v)) return; const float l = len(place(v) - q.over); if (l < best && (free_line(f, q.is.p, place(v) + V3{ 0, 0, 3 }) || object(f, vm_read16(f.local(0) + 0x2Au)) == v /* the two biggest cars stop the line themselves */)) best = l, e = v; }); if (e) q.prey = handle(f, e), q.lag = speed(e); }
    p = e ? place(e) + q.lag * DKT_DIVE : q.mark + V3{ 0, 0, 3 };
    const bool there = ground(f, p, 60, g); if (there && (!e || p.z - g.z < 9)) p.z = g.z; skull_place(s, p); if (len(p - place(s.veh)) > 780) { enter(f, s, DKT_HOME); return; }
    enter(f, s, DKT_BLOW, (uint32_t)q.blow << 10 | (e ? player(e) + 1u : 0u));
}
void dkt_fire_ring(V3 at, V3 up_, float how, uint32_t seed, bool great) { DktRing* r = &s_dkt_rings[0]; for (auto& i : s_dkt_rings) if (!i.on) { r = &i; break; } else if (i.age > r->age) r = &i; *r = { at, up_, 0, how, seed, true, great }; }
/* The third blow throws him 52 ft/s along the road and 50 up: that is 120 ft and more. Along the blow if there is ground all the way, else beside it; how: how much of the throw is safe. */
V3 dkt_way(Game& f, V3 p, V3 a, float& how)
{
    V3 best = a; how = 0; float top = -9; for (int i = 0; i < 8; i++) {
        const float w = .7854f * (float)((i + 1) / 2) * (i & 1 ? 1.f : -1.f), c = std::cos(w), t = std::sin(w); const V3 d{ a.x * c - a.y * t, a.x * t + a.y * c, 0 }; float far_ = 0; Ground g; float z = p.z;
        for (const float l : { 20.f, 45.f, 75.f, 105.f, 135.f }) { const V3 q = p + d * l; if (!ground(f, V3{ q.x, q.y, z }, 40, g) || deadly(f, V3{ q.x, q.y, g.z + 2 })) break; z = g.z + 3; far_ = l; }
        const float k = far_ >= 135 ? 1.f : far_ >= 105 ? .8f : far_ >= 75 ? .6f : far_ >= 45 ? .4f : far_ >= 20 ? .15f : 0.f, good = .5f * c + 3 * k; if (good > top + .01f) top = good, best = d, how = k; if (i == 0 && k >= 1) break; }
    return best;
}
/* It comes down: every PC, for every car. */
void dkt_strikes(Game& f, Special& s, Dkt& q)
{
    const int n = q.blow; const uint32_t me = s.veh, seed = (s.place[0] * 7919u + s.place[1] * 104729u + (uint32_t)n * 2654435761u + player(me)) | 1u; const bool last = n == 2; const V3 spot = q.spot, c = spot + V3{ 0, 0, 3 }; int hits = 0;
    each_car([&](uint32_t v) {
        if (!enemy(me, v)) return; const V3 r = place(v) - spot, w = unit(flat(r)); const float l = len(flat(r)) - half_of(v, w), h = r.z - (q.ground ? 3 : 0); if (l > DKT_EDGE || std::fabs(h) > DKT_TALL) return;
        if (!(free_line(f, spot + V3{ 0, 0, 5 }, place(v) + V3{ 0, 0, 2 }) || object(f, vm_read16(f.local(0) + 0x2Au)))) return; const bool full = l < DKT_FULL && std::fabs(h) < 9;
        dkt_hurt(f, me, v, 0, full ? DKT_DMG[n] : DKT_BY, c - q.way * 5); hits += full; if (rf(v + V_SHIELD) > 0) return; rumble(f, v); shake(f, v, full ? last ? 1.3f : 1.f : .5f); if (last && full) burn(f, v, me); if (hangs(v) || copter(v)) return;
        const float k = too_heavy(v) ? .45f : 1; const V3 u = speed(v), o = turning(v), out = len(flat(r)) > 1.5f ? w : side(v) * (n ? 1.f : -1.f); const float turn = dot(side(v), out) > 0 ? 1.f : -1.f;
        if (!full) speeds(f, v, u + out * (16 * k) + V3{ 0, 0, 9 * k }, o + V3{ 0, 0, .8f * k * turn });
        else if (last) { float safe = 1; const V3 to = dkt_way(f, place(v), q.way, safe); speeds(f, v, u * (.5f * safe) + to * (DKT_THROWS[0] * k * safe) + V3{ 0, 0, DKT_THROWS[1] * k }, cross(V3{ 0, 0, 1 }, to) * (2.3f * k) + V3{ 0, 0, 2.2f * turn * k }); }
        else speeds(f, v, V3{ u.x * .72f, u.y * .72f, -24 * k }, o + cross(V3{ 0, 0, 1 }, out) * (n ? 1.1f * k : .5f * k) + V3{ 0, 0, n ? 1.5f * k * turn : .4f * k }); });      /* pressed into his springs, they throw him up again by themselves */
    hurt_things(f, me, c, DKT_EDGE, T_WIND, DKT_DMG[n], .3f); if (q.ground) { quake(f, spot, q.up, last ? q.way : V3{ 0, 1, 0 }, last ? 1.f : .72f + .12f * (float)n, seed); dkt_fire_ring(spot, q.up, last ? 1.f : .75f, seed, last); }
    rsx_hit& h = room_for(s_hits, s_nhits); a3(h.at, spot); a3(h.up, q.up); h.strength = last ? 1.f : .7f; h.which = 0; h.seed = seed; puff(f, 0x14, c, last ? 4.6f : 3.4f); puff(f, 0x12, c, last ? 3.4f : 2.5f); if (!s_riders_seen || !s_five_seen) puff(f, 0x7E, c, last ? 3.4f : 2.4f);
    near_shake(f, spot, last ? 1.1f : .75f, last ? 130.f : 95.f); bang(f, me, CRUSH_BANG, c, 1.3f, -.15f - .25f * (float)n); bang(f, me, last ? A_BOMB : storm_sound(ERUPTS), c, last ? 1.4f : 1.1f, last ? -.5f : .1f - .3f * (float)n); bang(f, me, storm_sound(BLOW), c, .9f, -.2f * (float)n); if (hits) bang(f, me, CAR_HARD, c, 1.2f, -.3f);
    tell("the head of player %u strikes, blow %d, at %.0f %.0f %.0f, %s: %d hit in full", player(me), n, spot.x, spot.y, spot.z, q.ground ? "road" : "air", hits);
}
void dkt_lasts(Game& f, const Special& s, uint32_t i, uint32_t id, uint32_t m, V3 at, float scale) { lasting(f, s, i, id, m, at, scale); dkt_fire_here(rd(HAND + 16 * slot_of(s) + 4 * i), m, at); }
void dkt_tears(Game& f, Special& s, Dkt& q)      /* off the roof */
{
    const uint32_t v = s.veh, m = body(v) + 0x10; const V3 n = out_there(v, DKT_NECK); quiet(f, s); q.away = true; if (!q.obj) { const uint32_t mesh = dkt_mesh(v); q.obj = dkt_thing(f, mesh, 1); } dkt_thing_at(q.obj, q.is); dkt_sized(q.obj, dkt_big(q));
    puff(f, 0x14, n, 1.7f); puff(f, 0x7E, n, 1.4f); puff(f, 0x12, n, 1.5f); dkt_lasts(f, s, 0, DKT_NECK_FIRE, m, DKT_NECK, 1); dkt_lasts(f, s, 1, 0x2A, m, { DKT_PIPE.x, DKT_PIPE.y, DKT_PIPE.z }, .35f); dkt_lasts(f, s, 2, 0x2A, m, { -DKT_PIPE.x, DKT_PIPE.y, DKT_PIPE.z }, .35f);
    noise(f, v, 0x19289A4u /* swt_head_launch_truck */, body(v) + 0x40, false); bang(f, v, CRUNCH, n, 1, -.2f); wv(dkt_point(slot_of(s)), q.is.p, 1); dkt_lasts(f, s, 3, DKT_TIPS, dkt_matrix(slot_of(s), 1), {}, 1); s.roar[0] = loop_on(f, v, A_FIRE, dkt_point(slot_of(s)), 1.1f, .1f); s.humming = true; shake(f, v, .5f); rumble(f, v); hop(f, v, -9, .35f);
}
void dkt_head_ends(Game& f, Special& s, Dkt& q, bool burst)      /* home, or he is gone */
{
    if (q.away && burst) { puff(f, 0x14, q.is.p, 2.4f); puff(f, 0xBB, q.is.p, 1); puff(f, 0x12, q.is.p, 2); bang(f, s.veh, BANG, q.is.p, 1, -.2f); } q.away = false; q.leg = DKT_ON_ROOF; q.at = q.lasts = 0; q.prey = 0; dkt_thing_ends(f, q.obj); hush(f, dkt_point(slot_of(s))); s.roar[0] = 0; for (uint32_t i = 0; i < 4; i++) ended(f, s, i);
}
void dkt_head_tick(Game& f, Special& s, Dkt& q, float d)
{
    const uint32_t v = s.veh; const bool mine_ = own(v); q.age += d; q.at += d; const uint32_t e = dkt_prey(f, s, q); if (e) { const V3 u = speed(e); q.lag = q.lag + (u - q.lag) * (1 - std::exp(-d / DKT_LAGS)); }
    for (int i = 0; i < 4 && q.at >= q.lasts; i++) {
        if (q.leg == DKT_WAKE) { dkt_next(q, DKT_RISE, DKT_RISES); dkt_tears(f, s, q); }
        else if (q.leg == DKT_RISE) dkt_next(q, DKT_LOOK, DKT_STARES);
        else if (q.leg == DKT_LOOK) { dkt_next(q, DKT_CHASE, 0); dkt_leaves(f, s, q); q.lasts = lim(len(q.over - q.from.p) / DKT_FAST, .16f, .8f); bang(f, v, JET, q.is.p, 1.1f, .3f); }
        else if (q.leg == DKT_CHASE || (q.leg == DKT_BOUNCE && q.blow < 3)) {      /* it is there */
            if (mine_) { dkt_fix(f, s, q); if (s.st == DKT_HOME) break; } else { if (q.at - q.lasts > DKT_WAITS) dkt_lost(q); break; } }
        else if (q.leg == DKT_DIVES) { q.is.p = q.to; dkt_strikes(f, s, q); q.blow++; if (q.blow < 3) { q.mark = skull_rest(f, q.spot + V3{ 0, 0, 3 }, q.way, DKT_AHEAD[q.blow] - DKT_AHEAD[q.blow - 1]); dkt_next(q, DKT_BOUNCE, q.blow == 2 ? DKT_ROUND : DKT_UP); dkt_leaves(f, s, q); } else { dkt_next(q, DKT_BOUNCE, .10f); q.shift = {}; q.over = q.is.p + V3{ 0, 0, 9 } + q.way * 8; } }
        else if (q.leg == DKT_BOUNCE) { if (mine_) enter(f, s, DKT_HOME); else if (q.at - q.lasts > DKT_WAITS) dkt_lost(q); break; }
        else if (q.leg == DKT_FLIES) { dkt_next(q, DKT_LAND, DKT_LANDS); const V3 n = out_there(v, DKT_NECK); for (uint32_t k = 0; k < 4; k++) ended(f, s, k); bang(f, v, CLANK, n, 1.4f, -.3f); bang(f, v, CRUNCH, n, .8f, -.3f); puff(f, 0x15, n, 1); shake(f, v, .3f); rumble(f, v); hop(f, v, -8, .25f); hush(f, dkt_point(slot_of(s))); s.roar[0] = 0; }
        else if (q.leg == DKT_LAND) { bang(f, v, CLANK, out_there(v, DKT_PIN), 1.2f, .5f); dkt_head_ends(f, s, q, false); done(f, s); return; }
        else break; }
    if ((q.leg == DKT_CHASE || q.leg == DKT_BOUNCE) && q.blow < 3) {
        const V3 was = q.over; if ((q.look -= d) <= 0 || e != q.seen) { q.look = .05f; dkt_over(f, s, q); } else if (e) q.goal = q.goal + speed(e) * d; if (e != q.seen) q.shift = was - q.goal; q.shift = q.shift * std::exp(-9 * d); q.over = q.goal + q.shift; }
    const V3 looks = e ? place(e) + V3{ 0, 0, 1 } : q.mark; if (e != q.seen) q.turned = q.eye - looks; q.turned = q.turned * std::exp(-9 * d); q.eye = looks + q.turned; q.seen = e;
    const float k = q.leg == DKT_WAKE ? smooth(q.at / DKT_WAKES) : q.leg == DKT_LAND ? 1 - q.at / DKT_LANDS : 1; lamp(f, s, (q.away ? q.is.p : out_there(v, DKT_PIN + DKT_EYES)) + V3{ 0, 0, q.away ? 0.f : 1.f }, V3{ 3, 1.35f, .4f } * (k * (.85f + .15f * std::sin(q.age * 31) * std::sin(q.age * 13))), 78, 0);
    const bool falls = q.leg == DKT_DIVES || (q.leg == DKT_BOUNCE && q.blow < 3) || q.leg == DKT_CHASE; if (falls) { const float near_ = q.leg == DKT_DIVES ? 1 : .55f * lim(q.at / (q.lasts + .01f), 0, 1); const V3 p = q.leg == DKT_DIVES ? q.spot : e ? place(e) - V3{ 0, 0, 3 } : q.mark; lamp(f, s, p + V3{ 0, 0, 3.5f }, V3{ 4, .22f, .1f } * near_, 34, 1); } else dark(f, s, 1);      /* the red light on the road where it will fall */
}

/* ---- the popsicle ---- */
/* Two kinds of things, and neither belongs to his state: he may die or fire again while they run. The SPRAY: both ropes, from his hatches to where they land. The ICE: a car that sits in its popsicle. Every PC moves its own picture of them by its own clock.
 * The frozen car is frozen by the title itself (vehicle +0x1BC, bit 28 of +4CE0, the seconds left +4D60), on the PC that drives it; the others hear it by the title's own message 07 and see it in the car's state. So the title takes the wheel from him, lets him
 * break out by pressing buttons, and gives it back; the lightning it would draw round him is kept away (+4D64, its light +4D68). */
struct DkiSpray { uint32_t of, to, on /* the car they run over */; bool rear, met; float age, T; V3 at, was; uint32_t seed; } s_dki_spray[RSX_CREAMS];
struct DkiIce { uint32_t v, of; bool told /* the title says so, too */; float age, left, room /* ft from the road to what is over him */; V3 go, from; float spins, close; V3 push; float bite[2]; uint32_t seed, loop; } s_dki_ice[SLOTS];
struct { rsx_burst b; bool on; } s_dki_burst[RSX_BURSTS]; struct { rsx_heap h; bool on; } s_dki_heap[RSX_HEAPS];
double s_dki_again[SLOTS], s_dki_hit[SLOTS] /* when his popsicle was smashed */; V3 s_dki_pace[SLOTS]; bool s_dki_seen; int s_dki_after; uint32_t s_dki_seed = 0x9E3779B9u;      /* for each player: until when nobody can freeze him; how fast he was in the picture before, so a crash is measured by what was before it */
uint32_t dki_number() { return s_dki_seed = s_dki_seed * 1664525u + 1013904223u; }
float dki_flies(float l) { return lim(l / DKI_FAST, .55f, .95f); }
DkiIce* dki_of(uint32_t v) { for (auto& i : s_dki_ice) if (i.v == v && v) return &i; return nullptr; }
bool dki_iced(uint32_t v) { const DkiIce* i = dki_of(v); return i && i->told; }
V3 dki_middle(uint32_t v) { const Hull h = hull(v); return out_there(v, h.mid); }
Hull dki_slab(uint32_t v)      /* the popsicle round him, in his own space: from under the road to well over his roof, and always much higher than wide, as one is; under a bridge it is no higher than that */
{
    const Hull h = hull(v); const float low = on_wheels(v) ? std::fmin(h.mid.z - h.half.z - .9f, -3.9f) /* a little in the road */ : h.mid.z - h.half.z - 1.5f, x = h.half.x + 2.7f, room = [v] { const DkiIce* i = dki_of(v); return i && i->room > 0 ? i->room : 99.f; }(), top = std::fmax(h.mid.z + h.half.z + 1.5f, std::fmin(std::fmax(h.mid.z + h.half.z + 5, std::fmin(low + 3.4f * x, low + 34)), low + room - .5f)); return { { x, h.half.y + 2.8f, .5f * (top - low) }, { h.mid.x, h.mid.y, .5f * (top + low) } };
}
bool dki_inside(uint32_t v, V3 p, float more_) { const Hull h = hull(v); const V3 q = into(pose_of(v), Pose{ {}, {}, {}, p }).p - h.mid; return std::fabs(q.x) < h.half.x + more_ && std::fabs(q.y) < h.half.y + more_ && std::fabs(q.z) < h.half.z + more_; }
bool dki_touch(uint32_t a, uint32_t b, const Hull& slab)      /* the car a and the popsicle of b, seen from above: no line between them */
{
    const Pose p = pose_of(a), q = pose_of(b); const Hull h = hull(a); const V3 A = flat(outof(p, Pose{ {}, {}, {}, h.mid }).p), B = flat(outof(q, Pose{ {}, {}, {}, slab.mid }).p), w = B - A; if (std::fabs(p.p.z - q.p.z) > h.half.z + slab.half.z) return false;
    for (const V3 n : { unit(flat(p.x)), unit(flat(p.y)), unit(flat(q.x)), unit(flat(q.y)) }) if (std::fabs(dot(w, n)) > std::fabs(dot(p.x, n)) * h.half.x + std::fabs(dot(p.y, n)) * h.half.y + std::fabs(dot(q.x, n)) * slab.half.x + std::fabs(dot(q.y, n)) * slab.half.y) return false;
    return true;
}
/* Whom he would spray now, and where that one will be when it gets there. */
uint32_t dki_prey(Game& f, uint32_t me, bool rear)
{
    const V3 p = place(me), d = unit(flat(front(me))) * (rear ? -1.f : 1.f), sd{ d.y, -d.x, 0 }; uint32_t on = 0; float best = 1e9f;
    each_car([&](uint32_t v) { if (!enemy(me, v) || !alive(v)) return; const V3 r = place(v) - p; const float l = dot(r, d), x = std::fabs(dot(r, sd)), m = len(r) + (dki_of(v) ? 60.f : 0.f); if (m >= best || l < 6 || l > (rear ? DKI_BACK : DKI_REACH) || x > 7 + .36f * l || std::fabs(r.z) > 40 || !sees(f, me, v)) return; best = m; on = v; }); return on;
}
V3 dki_spot(Game& f, uint32_t me, bool rear, uint32_t on)
{
    const V3 p = place(me), d = unit(flat(front(me))) * (rear ? -1.f : 1.f); if (on) return dki_middle(on) + speed(on) * (DKI_OPENS + dki_flies(len(place(on) - p)));
    const float far_ = std::fmax(DKI_EMPTY + std::fmax(dot(speed(me), d), 0.f) * .6f, 40.f); return skull_rest(f, p, d, far_);
}
/* Both ropes of a spray as they are now: out of the hatches at his sides, outwards, up, and together before they land. */
void dki_ropes(const DkiSpray& y, rsx_cream& c)
{
    const float l = len(y.at - place(y.of)); const V3 d = unit(y.at - place(y.of)), u{ 0, 0, 1 }; for (int k = 0; k < 2; k++) {
        const float s = k ? -1.f : 1.f; const V3 o = side(y.of) * s, a = out_there(y.of, DKT_HATCH[k]), e = y.at; const V3 b = a + o * lim(.22f * l, 7, 21) + d * (.20f * l) + u * (2 + .065f * l), g = e - d * (.30f * l) + o * lim(.085f * l, 2, 9) + u * (2 + .12f * l); a3(c.p[k][0], a); a3(c.p[k][1], b); a3(c.p[k][2], g); a3(c.p[k][3], e + o * .6f); }
    const float t = y.age - DKI_OPENS; c.head = lim(t / y.T, 0, 1); c.tail = lim((t - DKI_POURS) / y.T, 0, 1); c.r = DKI_THICK; c.age = y.age; a3(c.vel, speed(y.of)); c.seed = y.seed;
}
V3 dki_rope_at(const rsx_cream& c, int k, float u) { const float w = 1 - u, b[4] = { w * w * w, 3 * w * w * u, 3 * w * u * u, u * u * u }; V3 p; for (int i = 0; i < 4; i++) p = p + V3{ c.p[k][i][0], c.p[k][i][1], c.p[k][i][2] } * b[i]; return p; }
void dki_bursts(uint32_t v, int kind, V3 push, const Hull& h, uint32_t seed)
{
    auto* o = &s_dki_burst[0]; for (auto& i : s_dki_burst) if (!i.on) { o = &i; break; } else if (i.b.age > o->b.age) o = &i; rsx_burst& b = o->b; const Pose p = pose_of(v); b = {}; o->on = true; const V3 at = outof(p, Pose{ {}, {}, {}, h.mid }).p;
    a3(b.at, at); a3(b.x, p.x); a3(b.y, p.y); a3(b.z, p.z); a3(b.half, h.half); a3(b.push, push); a3(b.road, at - p.z * (h.half.z - .9f)); a3(b.up, { 0, 0, 1 }); a3(b.vel, speed(v)); b.kind = kind; b.seed = seed | 1u;
}
void dki_road(Game& f, V3 at) { Ground g; for (auto& o : s_dki_burst) if (o.on && o.b.age == 0) if (ground(f, at, 30, g)) { const V3 r{ at.x, at.y, g.z }; V3 n; hill_at(f, r, 12, n); a3(o.b.road, r); a3(o.b.up, n); } }      /* what flies about falls on the real road */
void dki_heaps(Game& f, V3 at, float r) { auto* o = &s_dki_heap[0]; for (auto& i : s_dki_heap) if (!i.on) { o = &i; break; } else if (i.h.age > o->h.age) o = &i; Ground g; if (!ground(f, at, 12, g)) return; const V3 p{ at.x, at.y, g.z }; V3 n; hill_at(f, p, 4, n); o->h = {}; o->on = true; a3(o->h.at, p); a3(o->h.up, n); o->h.r = r; o->h.left = 1; o->h.seed = dki_number() | 1u; }
/* ---- a car in its popsicle ---- */
void dki_quiet(Game& f, DkiIce& i) { if (i.loop) hush(f, dki_point((int)(&i - s_dki_ice))); i.loop = 0; }
void dki_gone(Game& f, DkiIce& i) { dki_quiet(f, i); i = DkiIce{}; }
DkiIce* dki_begins(Game& f, uint32_t v, uint32_t of, V3 from, bool told)
{
    DkiIce* i = dki_of(v); if (i) { i->told |= told; return i; } for (auto& k : s_dki_ice) if (!k.v) { i = &k; break; } if (!i) return nullptr; *i = DkiIce{}; i->v = v; i->of = of; i->told = told; i->left = DKI_LASTS; i->from = unit(from); i->seed = dki_number(); i->go = flat(speed(v)); { Ground g; const V3 p = place(v); i->room = ground(f, p, 12, g) ? roof_over(f, V3{ p.x, p.y, g.z }) : 0; }
    const V3 r = place(of) - place(v), x = unit(flat(cross(r, V3{ 0, 0, 1 }))); i->bite[1] = dot(r, front(v)) > 0 ? 1.f : -1.f; i->bite[0] = dot(x, side(v)) > 0 ? -1.f : 1.f; i->spins = lim(turning(v).z * .7f, -1.5f, 1.5f) + (i->seed & 1 ? .45f : -.45f);      /* the corner that is bitten off is the one Dark Tooth's driver sees on the right */
    const uint32_t p = dki_point((int)(i - s_dki_ice)); wv(p, place(v), 1); bang(f, of, shot_sounds(0x1B, 0x2C), place(v), 1.2f, -.3f); bang(f, of, storm_sound(LANDS), place(v), .9f, .3f); i->loop = loop_on(f, of, LOOP_CRACKLE, p, .5f, -.6f); return i;
}
void dki_freezes(Game& f, uint32_t of, uint32_t v, V3 from)      /* only where he is driven */
{
    DkiIce* i = dki_begins(f, v, of, from, true); if (!i) return; i->told = true; const V3 was = speed(v); f.virt(v, 0x1BC, { 1 }); wf(v + V_THAWS, copter(v) ? .5f * DKI_LASTS : DKI_LASTS); wf(v + V_ARC, 99); wf(v + V_FROZEN_HURT, 0); wr(v + V_FROZEN_BY, player(of)); i->go = flat(was);
    if (net()) f.go(0x26B684u, { NET, 1, player(v), player(of), 3 }); tell("player %u sits in the popsicle of player %u: %.0f ft/s, %.1f s", player(v), player(of), len(was), rf(v + V_THAWS)); rumble(f, v); shake(f, v, .5f);
}
/* It is over: by = who has rammed it (0: nobody, kind 1 by itself, kind 2 he died in it). */
void dki_breaks(Game& f, DkiIce& i, int kind, uint32_t by, V3 dir, float fast)
{
    const uint32_t v = i.v, of = i.of, seed = i.seed; const Hull h = dki_slab(v); const V3 at = dki_middle(v); const float age = i.age; const uint32_t n = player(v); if (n < SLOTS) s_dki_again[n] = now() + DKI_AGAIN, s_dki_hit[n] = by ? now() : 0; dki_gone(f, i); dki_bursts(v, kind, dir * fast, h, seed); dki_road(f, at); if (!s_dki_seen) puff(f, 0x12, at, 2), puff(f, 0x15, at, 2.6f);
    bang(f, of, shot_sounds(0x1B, 0x54), at, kind == 2 ? 1.5f : .9f, kind == 2 ? -.3f : .3f); bang(f, of, storm_sound(CLASHES), at, kind == 2 ? 1.4f : .7f, .5f); if (kind == 2) { bang(f, of, CRUNCH, at, 1.4f, .6f); bang(f, of, storm_sound(BLOW), at, 1, .2f); near_shake(f, at, .6f, 120); if (const Special* s = find(of); s && alive(of) && body(of)) noise(f, of, 0x19289A4u /* his laugh */, body(of) + 0x40, false); }
    if (!own(v)) return; if (shocked(v)) f.virt(v, 0x1BC, { 0 }); if (!alive(v)) return; const uint32_t who = body(of) ? of : by; tell("the popsicle of player %u breaks after %.2f s: %s %u, %.0f ft/s", n, age, by ? "rammed by player" : "by itself", by ? player(by) : 0, fast);
    if (who) dkt_hurt(f, who, v, 1, kind == 2 ? DKI_SMASH : DKI_CRACKS, at - dir * 6); if (kind != 2 || !by || !alive(v)) return; rumble(f, v); shake(f, v, .9f); const float k = lim(.55f * fast, 24, 58); move(f, v, flat(speed(v)) * .35f + dir * k + V3{ 0, 0, DKI_LIFT }, V3{ dir.y, -dir.x, 0 } * -1.1f + V3{ 0, 0, seed & 2 ? 2.2f : -2.2f });
}
void dki_ice_step(Game& f, DkiIce& i, float d)
{
    const uint32_t v = i.v; if (!body(v)) { dki_gone(f, i); return; } i.age += d; i.close -= d; const bool mine_ = own(v), ice = shocked(v); if (!alive(v)) { dki_breaks(f, i, 2, 0, { 0, 0, 1 }, 20); return; }
    if (!i.told) { if (ice) i.told = true; else if (i.age > .8f) { const Hull h = dki_slab(v); dki_bursts(v, 0, i.from * -10, h, i.seed); dki_gone(f, i); return; } }      /* his own PC says that it did not catch him */
    else if (!ice) { const bool rammed = !mine_ && i.close > 0; dki_breaks(f, i, rammed ? 2 : 1, 0, rammed ? unit(i.push) : V3{ 0, 0, 1 }, rammed ? len(i.push) : 0); return; }
    if (i.told && s_dki_seen) { wf(v + V_ARC, 99); if (rd(v + V_ARC_LIGHT)) { f.go(0x68A1B8u, { rd(v + V_ARC_LIGHT) }); wr(v + V_ARC_LIGHT, 0); } } if (!mine_ && i.told && rf(v + V_THAWS) < .5f) wf(v + V_THAWS, .5f);      /* a copy thaws when its own PC says so */
    i.left = mine_ && i.told ? rf(v + V_THAWS) * (copter(v) ? 2.f : 1.f) : DKI_LASTS - i.age; wv(dki_point((int)(&i - s_dki_ice)), place(v), 1);
    /* who rams it */
    const Hull h = dki_slab(v); const uint32_t n = player(v); const V3 me = n < SLOTS ? s_dki_pace[n] : speed(v); const Hull wide{ h.half + V3{ 4, 4, 0 }, h.mid }; uint32_t by = 0; float fast = 0; V3 dir;
    each_car([&](uint32_t e) { const uint32_t m = player(e); if (e == v || !alive(e) || m >= SLOTS || i.age < .15f) return; const V3 w = flat(s_dki_pace[m] - me), to = unit(flat(place(v) - place(e))); const float c = std::fmax(dot(w, to), .8f * len(w) * (dot(w, to) > 0 ? 1.f : 0.f)); if (c < 20 || c <= fast || !dki_touch(e, v, wide)) return; i.close = .5f; i.push = unit(w) * c; if (c < DKI_RAM || !dki_touch(e, v, h)) return; by = e; fast = c; dir = unit(w); });
    if (by) { if (own(by)) { rumble(f, by); shake(f, by, .4f); } dki_breaks(f, i, 2, by, dir, fast); return; }      /* on every PC at once, so that it bursts when he sees himself go through it; what it costs is for the one that drives the frozen car */
    /* he slides on like a block of ice */
    if (!mine_ || !on_wheels(v)) return; const V3 is = speed(v); if (len(flat(is) - i.go) > 9) i.go = flat(is) * .8f, i.spins = lim(turning(v).z, -2.5f, 2.5f); if (on_road(f, v)) { V3 up_; hill_at(f, place(v), 10, up_); i.go = i.go * std::exp(-DKI_SLIDES * d) + flat(up_) * (26 * d); } i.spins *= std::exp(-.5f * d); const V3 t = turning(v); speeds(f, v, V3{ i.go.x, i.go.y, is.z }, V3{ t.x, t.y, i.spins });
}
/* The title lets a frozen car go at every hit but those of guns. The popsicle is thicker: a rocket hurts him in there as it would outside, and only a ram, time and his own thumbs break it. So for the time of a hit he does not count as frozen. */
struct DkiHold { uint32_t v; uint32_t was[8]; }; constexpr uint32_t DKI_KEEPS[] = { V_MASHED, V_MASHED + 4, V_THAWS, V_ARC, V_ARC_LIGHT, V_FROZEN_HURT, V_FROZEN_BY };
DkiHold dki_holds(uint32_t v) { DkiHold k{}; if (!dki_iced(v) || !shocked(v)) return k; k.v = v; for (int i = 0; i < 7; i++) k.was[i] = rd(v + DKI_KEEPS[i]); wr(v + V_LIFE, rd(v + V_LIFE) & ~(1u << 28)); return k; }
void dki_held(const DkiHold& k) { if (!k.v || !alive(k.v)) return; for (int i = 0; i < 7; i++) wr(k.v + DKI_KEEPS[i], k.was[i]); wr(k.v + V_LIFE, rd(k.v + V_LIFE) | 1u << 28); }
/* ---- the spray ---- */
void dki_meets(Game& f, DkiSpray& y, uint32_t v, V3 p)
{
    y.met = true; y.on = v; const V3 from = unit(y.at - place(y.of)); Hull h = hull(v); dki_bursts(v, 0, from * 40, h, y.seed + 7); bang(f, y.of, storm_sound(LANDS), p, 1.1f, .2f); bang(f, y.of, TOSS, p, 1, -.5f); const bool shield = rf(v + V_SHIELD) > 0; if (shield) { bang(f, y.of, ZAP, p, .9f, 0); if (own(v)) tell("the spray of player %u: player %u has his shield up", player(y.of), player(v)); return; }
    const uint32_t n = player(v); const bool again = n < SLOTS && now() < s_dki_again[n]; if (!own(v)) { if (!again && !hangs(v) && alive(v) && !dki_of(v)) dki_begins(f, v, y.of, from, false); return; }
    const bool had = dki_of(v) != nullptr; dkt_hurt(f, y.of, v, 1, DKI_COLD, p); rumble(f, v); if (!alive(v) || had || again || hangs(v)) { tell("player %u is not frozen: %s", n, !alive(v) ? "he is a wreck" : had ? "he is in a popsicle" : again ? "he has just come out of one" : "somebody holds him"); return; } dki_freezes(f, y.of, v, from);
}
void dki_spray_step(Game& f, DkiSpray& y, float d)
{
    if (!body(y.of)) { y = DkiSpray{}; return; } y.age += d; const float t = y.age - DKI_OPENS; if (t >= DKI_POURS + y.T) { y = DkiSpray{}; return; } if (y.on) { if (body(y.on)) y.at = y.at + (dki_middle(y.on) + V3{ 0, 0, 2 } - y.at) * (1 - std::exp(-18 * d)); return; } if (y.met) return;
    if (y.to && body(y.to) && alive(y.to) && t < y.T) { const V3 w = dki_middle(y.to) + speed(y.to) * std::fmax(y.T - t, 0.f) - y.at; const float l = len(w); if (l > .01f) y.at = y.at + w * std::fmin(1.f, DKI_HOMES * d / l); }      /* a little homing: who drives on is hit, who turns hard or takes his turbo is not */
    if (t <= 0) return; rsx_cream c{}; dki_ropes(y, c); const V3 head = (dki_rope_at(c, 0, c.head) + dki_rope_at(c, 1, c.head)) * .5f; if (y.age - d <= DKI_OPENS) y.was = (dki_rope_at(c, 0, 0) + dki_rope_at(c, 1, 0)) * .5f;
    for (int k = 0; k < 2 && !y.met; k++) for (int i = 0; i < 12 && !y.met; i++) { const float u = c.tail + (c.head - c.tail) * ((float)i + 1) / 12; const V3 p = dki_rope_at(c, k, u); each_car([&](uint32_t v) { if (!y.met && enemy(y.of, v) && alive(v) && dki_inside(v, p, DKI_MEETS)) dki_meets(f, y, v, p); }); } if (y.met) return;
    if (c.head > .12f && !free_line(f, y.was, head)) { const V3 hit = rv(f.local(0) + 0x40u); y.met = true; y.at = hit; dki_heaps(f, hit - unit(head - y.was) * 3 + V3{ 0, 0, 1 }, 2.6f); bang(f, y.of, storm_sound(LANDS), hit, .9f, .4f); tell("the spray of player %u: a wall", player(y.of)); return; } y.was = head;
    if (c.head >= 1) { y.met = true; dki_heaps(f, y.at + V3{ 0, 0, 1 }, 3.4f); bang(f, y.of, storm_sound(LANDS), y.at, 1, .4f); bang(f, y.of, TOSS, y.at, .8f, -.6f); hurt_things(f, y.of, y.at, 12, T_WIND, DKI_COLD + DKI_CRACKS, .5f); if (own(y.of)) tell("the spray of player %u meets nobody", player(y.of)); }
}
void dki_pours(Game& f, const Special& s)      /* his state says so, on every PC */
{
    DkiSpray* y = &s_dki_spray[0]; for (auto& i : s_dki_spray) if (!i.of) { y = &i; break; } else if (i.age > y->age) y = &i; *y = DkiSpray{}; const uint32_t v = s.veh, n = s.target & 0x1Fu; y->of = v; y->rear = s.target >> 11 & 1u; y->to = n ? car_of(n - 1) : 0; y->at = y->was = skull_place(s); y->T = dki_flies(len(y->at - place(v))); y->seed = dki_number() | 1u;
    const V3 at = out_there(v, { 0, -6.8f, 7.6f }); bang(f, v, storm_sound(CLASHES), at, .8f, .4f); bang(f, v, DISCHARGE, at, 1.1f, -.5f); bang(f, v, storm_sound(GUST), at, 1, .1f); bang(f, v, TOSS, at, 1, -.7f); rumble(f, v); shake(f, v, .25f); tell("player %u sprays%s: player %d, %.0f ft, %.2f s", player(v), y->rear ? " to the rear" : "", y->to ? (int)player(y->to) : -1, len(y->at - place(v)), y->T);
}
/* ---- once a picture ---- */
void dki_on(Game& f, float d)
{
    for (auto& y : s_dki_spray) if (y.of) dki_spray_step(f, y, d); for (auto& i : s_dki_ice) if (i.v) dki_ice_step(f, i, d); for (auto& o : s_dki_burst) if (o.on && (o.b.age += d) >= RSX_BURST_LASTS) o.on = false; for (auto& o : s_dki_heap) if (o.on) { o.h.age += d; if ((o.h.left = lim((DKI_MELTS - o.h.age) / 2.2f, 0, 1)) <= 0) o.on = false; }
    /* The title says that he is frozen, and by whom: our ropes ran over him in the picture of his own PC and not in ours. */
    each_car([&](uint32_t v) { if (own(v) || !shocked(v) || !alive(v) || dki_of(v) || (player(v) < SLOTS && now() < s_dki_again[player(v)])) return; for (const auto& y : s_dki_spray) if (y.of && player(y.of) == (rd(v + V_FROZEN_BY) & 0xFFu) && len(y.at - place(v)) < 70) { dki_begins(f, v, y.of, unit(y.at - place(y.of)), true); return; } });
    each_car([&](uint32_t v) { if (const uint32_t n = player(v); n < SLOTS) s_dki_pace[n] = speed(v); });
}
void dki_rammed(Game& f, uint32_t v, uint32_t at)      /* 0x1C6C40, on the PC of the victim: the title counts a ram */
{
    DkiIce* i = dki_of(v); const uint32_t a = player(at), b = player(v); if (!i || !i->told || a >= SLOTS || b >= SLOTS) return; const V3 w = flat(s_dki_pace[a] - s_dki_pace[b]); if (len(w) >= DKI_RAM) dki_breaks(f, *i, 2, at, unit(w), len(w));
}
bool dki_smashed(uint32_t v) { const uint32_t n = player(v); return n < SLOTS && s_dki_hit[n] > 0 && now() - s_dki_hit[n] < .5; }      /* the crash that broke the ice costs him the ice's points, not the title's points for a ram as well */
uint32_t dki_to_ram(Game& f, uint32_t me)      /* a computer driver: somebody sits in the ice before him */
{
    uint32_t on = 0; float best = 130; const V3 d = unit(flat(front(me))); for (const auto& i : s_dki_ice) if (i.v && i.told && i.left > .5f && i.v != me && body(i.v) && enemy(me, i.v)) { const V3 r = place(i.v) - place(me); const float l = len(r); if (l < best && dot(flat(r), d) > .55f * l && std::fabs(r.z) < 12 && sees(f, me, i.v)) best = l, on = i.v; } return on;
}
void dki_draw()
{
    static rsx_ice a; a.creams = a.bars = a.bursts = a.heaps = 0; for (const auto& y : s_dki_spray) if (y.of && body(y.of)) { dki_ropes(y, a.cream[a.creams]); if (a.cream[a.creams].head > a.cream[a.creams].tail) a.creams++; }
    for (const auto& i : s_dki_ice) if (i.v && body(i.v) && a.bars < RSX_BARS) {
        const Hull h = dki_slab(i.v); const Pose p = pose_of(i.v); rsx_bar& b = a.bar[a.bars++]; b = {}; const float crack = i.told ? lim((DKI_WARNS - i.left) / DKI_WARNS, 0, 1) : 0; V3 at = outof(p, Pose{ {}, {}, {}, h.mid }).p; at = at + p.x * (.09f * crack * std::sin(i.age * 71)) + p.y * (.07f * crack * std::sin(i.age * 83));
        a3(b.at, at); a3(b.x, p.x); a3(b.y, p.y); a3(b.z, p.z); a3(b.half, h.half); b.grown = smooth(lim(i.age / DKI_COVERS, 0, 1)); b.frozen = lim((i.age - .30f) / DKI_TURNS, 0, 1); b.crack = crack; b.bite[0] = i.bite[0]; b.bite[1] = i.bite[1]; a3(b.from, i.from); a3(b.vel, speed(i.v)); b.age = i.age; b.seed = i.seed | 1u; }
    for (const auto& o : s_dki_burst) if (o.on) a.burst[a.bursts++] = o.b; for (const auto& o : s_dki_heap) if (o.on) a.heap[a.heaps++] = o.h; if (a.creams + a.bars + a.bursts + a.heaps > 0) s_dki_after = 14; if (s_dki_after > 0) s_dki_seen = rsx_live_draw_ice(rd(FRAME), &a) != 0;
}

/* ---- states ---- */
void dkt_enter(Game& f, Special& s, int was)
{
    Dkt& q = dkt_of(s); const uint32_t v = s.veh; five_words(DARKTOOTH, DKT_MAIN, DKT_ALT); if (s.st < LINK_A) { if (q.away || q.leg) dkt_head_ends(f, s, q, !alive(v)); return; } q.said = s.st == DKT_SPRAY;
    if (s.st == DKT_HEAD || (dkt_flight(s.st) && !q.leg)) {      /* (the first word was lost: what is missing goes by at once) */
        q.leg = DKT_WAKE; q.blow = 0; q.age = q.at = 0; q.lasts = DKT_WAKES; q.prey = s.st == DKT_HEAD ? s.target : 0; q.is = q.from = dkt_roof(v); q.way = unit(flat(front(v))); q.mark = skull_rest(f, place(v), q.way, DKT_AHEAD[0]); q.look = 0; q.lag = q.shift = q.turned = {}; q.eye = q.mark; q.seen = 0; if (const uint32_t e = dkt_prey(f, s, q)) q.lag = speed(e), q.seen = e, q.eye = place(e) + V3{ 0, 0, 1 };
        Ground g; const V3 p = place(v); const float road = ground(f, p, 12, g) ? g.z : p.z - 3.5f, r = roof_over(f, V3{ p.x, p.y, road }); q.high = r > 0 ? lim(r - DKT_OVER - DKT_CROWN - 1, 0, DKT_HIGH) : DKT_HIGH; q.low = r > 0 && r < DKT_LOW + DKT_CROWN + 8;
        if (s.st == DKT_HEAD) { hum(f, s, HYDRAULICS); bang(f, v, A_LIT, q.is.p, 1, -.2f); bang(f, v, A_BREATH, q.is.p, 1, .4f); shake(f, v, .35f); rumble(f, v); return; } dkt_tears(f, s, q); }
    if (s.st == DKT_BLOW) {
        if (!q.away) dkt_tears(f, s, q); const uint32_t n = s.target & 0x1Fu; q.blow = std::min((int)(s.target >> 10 & 3u), 2); const uint32_t e = n ? car_of(n - 1) : 0; if (!own(v)) { if (e) q.prey = handle(f, e); else q.prey = 0; }
        const V3 p = skull_place(s); Ground g; q.ground = ground(f, p, 5, g) && std::fabs(g.z - p.z) < 4; q.up = { 0, 0, 1 }; V3 at = p; if (q.ground) { at.z = g.z; hill_at(f, at, 9, q.up); } q.leg = DKT_DIVES; q.at = 0; q.lasts = DKT_DIVE; q.from = q.is; const V3 d = flat(at - q.from.p); if (len(d) > 3 && q.blow == 2) q.way = unit(d);
        q.spot = at; q.to = q.ground ? at + q.up * (DKT_CROWN * (q.low ? 1.2f : DKT_GIANT)) : at; if (e && len(flat(place(e) - at)) < 14 && q.blow < 2) q.to.z += 2; bang(f, v, storm_sound(GUST), q.is.p, 0, 0); bang(f, v, A_LIT, q.is.p, 1, .2f + .2f * (float)q.blow); }
    if (s.st == DKT_HOME) { if (!q.away) dkt_tears(f, s, q); q.blow = 3; q.leg = DKT_FLIES; q.at = 0; q.from = q.is; q.lasts = lim(len(q.is.p - dkt_roof(v).p) / 200, .85f, 1.5f); dark(f, s, 1); }
    if (s.st == DKT_SPRAY) dki_pours(f, s);
}
void dkt_tick(Game& f, Special& s, float d)
{
    Dkt& q = dkt_of(s); if (s.st < LINK_A || s.over) return; if (dkt_flight(s.st)) dkt_head_tick(f, s, q, d); else if (own(s.veh) && s.t > DKI_OPENS + DKI_POURS + 1) done(f, s);
}
void dkt_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return; const uint32_t v = s.veh, e = aim(f, s, alt, rear); take_round(f, s); rumble(f, v);
    if (!alt && !rear) { enter(f, s, DKT_HEAD, handle(f, e)); return; } skull_place(s, dki_spot(f, v, rear, e)); enter(f, s, DKT_SPRAY, (rear ? 1u << 11 : 0) | (e ? player(e) + 1u : 0));      /* to the rear there is only the ice cream */
}
void dkt_off(Game& f, Special& s) { Dkt& q = dkt_of(s); if (q.away || q.leg) dkt_head_ends(f, s, q, !alive(s.veh)); }
/* The driver's view, at most 1.5 s each time, softly there and home: nearer, over his roof, and towards whom the head strikes. */
uint32_t dkt_camera(uint32_t v, uint32_t* row = nullptr)      /* the chase camera of who drives him on this PC, the same ones as in look_so; its row in the table of views */
{
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) { const uint32_t c = CAMERAS + 0x24A0u * i, at = vm_read8(c + 0x21u), view = rd(c + 0x174u); if (rd(c - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(c + 0x20u) || rd(BY_PLAYER + 4 * at) != v || view < 1 || (view > 3 && view != 5)) continue; if (row) *row = 0xF382B8u + 0xC0u * rd(v + 0x6Cu) + 0x18u * view; return c; }
    return 0;
}
/* His view stands higher than any other car's (his head would hide whom he aims at), and the title's camera asks for no ceiling: under a bridge or in a tunnel it comes down with him, softly, and goes up again behind it. */
void dkt_ducks(Game& f, Special& s, float d)
{
    Dkt& q = dkt_of(s); uint32_t row = 0; const uint32_t v = s.veh, c = person(v) ? dkt_camera(v, &row) : 0; if (!c) { q.ducks = 0; return; } const V3 look = rv(row), stand = rv(row + 0xC); if (!alive(v)) { if (q.ducks > 0) wv(c + 0x130, stand), wv(c + 0x120, look); q.ducks = 0; return; }
    if ((q.asks -= d) <= 0) {      /* one of the three places every .05 s: the first lies in front of him */
        q.asks = .05f; q.ask = (q.ask + 1) % 3; Ground g; const V3 p = place(v), y = unit(flat(front(v))); const float road = ground(f, p, 12, g) ? g.z : p.z - 3.5f; const V3 at = p + y * (q.ask == 0 ? 16.f : stand.y * (q.ask == 1 ? .5f : 1.f)); const float r = roof_over(f, V3{ at.x, at.y, road }); q.slabs[q.ask] = r > 0 ? r : 1e6f; }
    float low = 1e6f; for (float r : q.slabs) if (r > 0) low = std::fmin(low, r);
    const bool ours = s.away > 0; const V3 e = ours ? rv(c + 0x130) : stand; const float goal = std::fmax(low - 6, 15.f); if (q.ducks <= 0) { if (goal >= e.z) return; q.ducks = e.z; }      /* (both over his middle, 3.5 ft over the road; 2.5 ft of room) */
    const float to = std::fmin(goal, e.z + 2) - q.ducks; q.ducks += lim(to * (1 - std::exp(-9 * d)), -80 * d, 80 * d); const float less = std::fmax(e.z - q.ducks, 0.f); if (less <= 0 && goal > e.z) q.ducks = 0;
    wv(c + 0x130, e - V3{ 0, 0, less }); wv(c + 0x120, (ours ? rv(c + 0x120) : look) - V3{ 0, 0, .6f * less });
}
void dkt_look(Special& s, float d)
{
    Dkt& q = dkt_of(s); const bool blows = dkt_flight(s.st) && !s.over && (q.blow > 0 || q.leg == DKT_DIVES) && q.leg != DKT_LAND; if (blows) q.closer += d; else if (!dkt_flight(s.st)) q.closer = 0;
    const bool on = blows && q.closer < DKT_CLOSER - DKT_SETTLE; if (!on && s.away > 0) s.away = std::fmax(s.away - d * (1 / DKT_SETTLE - 1), 1e-4f);      /* (look_so takes a second for the way home) */
    if (s.away <= 0 && !on) { q.turns = 0; return; } look_so(s, d, on, View{ -16, 0, -4, 16 }, .5f);
    float want = 0; if (blows) { const V3 r = (q.leg == DKT_DIVES ? q.spot : q.over) - place(s.veh); const float y = dot(r, front(s.veh)), x = dot(r, side(s.veh)); want = y > 5 ? lim(52 * x / y, -30, 30) : 0; } q.turns += (want - q.turns) * (1 - std::exp(-5 * d)); if (s.away <= 0 || std::fabs(q.turns) < .05f || !person(s.veh)) return; const float w = q.turns * s.away * s.away * (3 - 2 * s.away);
    if (const uint32_t c = dkt_camera(s.veh)) wv(c + 0x120, rv(c + 0x120) + V3{ w, 0, 0 });
}
constexpr float DKT_MIDDLE = .691f;      /* his middle axle stands 17.05 of the 24.66 ft behind the first one (numbers.json) */
void dkt_late(ppu_context* ctx, Game& f, Special& s, float d) { tm_newcar_middle(ctx, s.veh, DKT_MIDDLE); dkt_ducks(f, s, d); Dkt& q = dkt_of(s); const bool open = s.st == DKT_SPRAY && !s.over && s.t < DKI_OPENS + DKI_POURS + .25f; if (!open && q.pink <= 0) return; q.pink = lim(q.pink + (open ? d / .09f : -d / .3f), 0, 1); tm_newcar_clip(ctx, s.veh, 227, q.pink); }      /* his shutters */
bool dkt_shows(const Special& s) { return !dkt_of(s).away; }      /* the head on his roof: not while it is away */
/* He has been drawn: the head and its hair go where they belong now. */
void dkt_drawn(Game& f, Special& s)
{
    Dkt& q = dkt_of(s); const uint32_t v = s.veh, slot = slot_of(s); if (!alive(v)) { for (int i = 0; i < 6; i++) if (q.hot[i] > 0) dkt_fire_ends(f, dkt_fire(slot, i)), q.hot[i] = 0; return; }
    q.is = dkt_pose(f, s, q); if (q.away) { dkt_thing_at(q.obj, q.is); dkt_sized(q.obj, dkt_big(q)); wv(dkt_point(slot), q.is.p, 1); }
    dkt_hair(f, s, q);
}
void dkt_on(Game& f, float d)
{
    s_dkt_six = 0; for (uint32_t i = 0; i < (uint32_t)SLOTS; i++) { Dkt& q = s_dkt[i]; if (!q.v) continue; const Special* s = find(q.v); if (!s || !alive(q.v)) for (int k = 0; k < 6; k++) if (q.hot[k] > 0) dkt_fire_ends(f, dkt_fire(i, k)), q.hot[k] = 0; }
    for (auto& r : s_dkt_rings) if (r.on && (r.age += d) > 1.6f) r.on = false; dki_on(f, d);
}
void dkt_frame() { static int after; if (s_nhits && !minion_here()) after = 14; if (after > 0) { after--; if (!minion_here()) show_minions(); } }      /* the bursts are drawn by the renderer's pass of Minion's riders */
void dkt_draw(rsx_five& o)
{
    /* The fires of rsx_five.h (kind 1 and 2: red fire with black smoke). A column that shoots up and is torn to pieces, a ring that runs out over the road; the third blow is the largest. Seen on the bench by day and by night from 12 to 130 ft. */
    for (const auto& r : s_dkt_rings) if (r.on) if (rsx_ring* p = more(o.ring, o.rings)) { const float x = r.age; a3(p->at, r.at); a3(p->up, r.up); p->radius = (4 + 23 * (1 - std::exp(-4.5f * x))) * (.5f + .5f * r.how); p->kind = 1; p->width = r.great ? 6.f : 4.5f; p->high = r.great ? 11.f : 7.5f; p->strength = lim(1.1f - x / 1.3f, 0, 1); p->age = x; p->rgb[0] = 1; p->rgb[1] = .42f; p->rgb[2] = .1f; p->seed = r.seed; }
    for (const auto& r : s_dkt_rings) if (r.on) { const float x = r.age, lasts = r.great ? 1.45f : 1.f; if (x >= lasts) continue; rsx_column* p = more(o.column, o.columns); if (!p) break; a3(p->at, r.at); p->kind = 2; p->age = x; p->seed = r.seed; p->radius = (r.great ? 14.5f : 9.f) * (.55f + .45f * (1 - std::exp(-14 * x))); p->high = (r.great ? 105.f : 62.f) * (1 - std::exp(-10 * x)); p->strength = lim(1.25f * (1 - x / lasts), 0, 1); p->rgb[0] = 2.6f; p->rgb[1] = 1.05f; p->rgb[2] = .28f; }
    for (const auto& q : s_dkt) if (q.v && q.away && q.leg == DKT_DIVES && q.ground) if (rsx_ring* p = more(o.ring, o.rings)) { const float x = lim(q.at / DKT_DIVE, 0, 1); a3(p->at, q.spot); a3(p->up, q.up); p->radius = DKT_EDGE - 7 * x; p->width = 1.6f; p->high = .4f; p->strength = .5f + .5f * x; p->age = q.at; p->rgb[0] = 1; p->rgb[1] = .1f; p->rgb[2] = .04f; p->seed = q.seed | 1u; }      /* the light on the road where it comes down */
    dki_draw();
}
void dkt_gone(Game& f, uint32_t v)
{
    for (uint32_t i = 0; i < (uint32_t)SLOTS; i++) if (Dkt& q = s_dkt[i]; q.v == v) { dkt_thing_ends(f, q.obj); for (int k = 0; k < 6; k++) dkt_fire_ends(f, dkt_fire(i, k)); hush(f, dkt_point(i)); q = Dkt{}; } for (auto& i : s_dki_ice) if (i.v == v) dki_gone(f, i); for (auto& y : s_dki_spray) if (y.of == v) y = DkiSpray{}; else { if (y.to == v) y.to = 0; if (y.on == v) y.on = 0, y.met = true; }
}
void dkt_prepare() { rsx_live_draw_five_prepare(); rsx_live_draw_ice_prepare(); rsx_live_draw_riders_prepare(); rsx_live_draw_quakes_prepare(); }
/* The computer driver: is there use in it now? next: 0 the main one, 1 the alternate one, 2 to the rear. */
bool dkt_worth(Game&, const Special&, const Man&, const Sight& o, int next, float& hold)
{ hold = 0; if (!next) return o.l > 25 && o.l < 245 && o.c > .55f && std::fabs(o.r.z) < 45; if (dki_of(o.v)) return false; if (next == 1) return o.l > 20 && o.l < 165 && o.c > .88f && std::fabs(o.r.z) < 18; return o.l > 14 && o.l < 100 && o.c < -.9f && std::fabs(o.r.z) < 12; }
constexpr Kind DKT_KIND = {
    .says = "Dark Tooth", .ready = DKT_READY, .reach = 260, .has = dkt_has, .enter = dkt_enter, .tick = dkt_tick, .input = dkt_input, .aim = dkt_aim, .word = dkt_word, .may = dkt_may, .placed = dkt_placed, .runs_on = dkt_runs_on,
    .off = dkt_off, .follows = 1, .look = dkt_look, .late = dkt_late, .shows = dkt_shows, .free_shot = 3, .drawn = dkt_drawn,
    .on = dkt_on, .frame = dkt_frame, .draw = dkt_draw, .gone = dkt_gone, .prepare = dkt_prepare,
    .worth = dkt_worth, .rear = true };      /* the times and distances of the computer drivers are Minion's (the defaults) */

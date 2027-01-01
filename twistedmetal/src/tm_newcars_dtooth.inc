// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Dark Tooth, 929 (part of tm_newcars_special.cpp) ----
 *   Flaming Headbutt   the clown's head on his roof tears itself off, swells, rises on its burning hair, turns round to its own driver and laughs at him; laughing it flies away backwards, whirls round and strikes its prey three times: from above, again
 *                      from above, and flat along the road, face first; each time a column of fire, and between the blows it turns round and laughs again (from behind the truck one saw only the flames of its hair, 12-29; the prey's own view looks the same
 *                      way). Then it flies home, at its driver's face, whirls round, lands crooked and snaps straight. Meanwhile his neck burns, and he drives, shoots and rams on.
 *   Last Laugh         (alternate) the hatches at his sides bang open and serve five burning heads, left and right in turn. Each swells up beside the truck, turns its face to whoever looks (every PC its own view) and laughs at him, the fifth over the roof,
 *                      in the middle of his picture; then it leaps in a high arc over the road, trailing pink smoke, comes down inside the ring that its driver has seen before he fired (dkt_goal, 12-30), bounces on in it, off walls and off each other's blasts, bursts on a car, and lies
 *                      down face up after three bounces: the nose blinks three times, a pink ring on the road with it, it swells, it bursts. One sets off the next. To the rear: they drop out of the back doors as a trap.
 *   His hair           six jets of fire behind the temples, always: on the roof and in flight.
 * WHO DECIDES. The PC of the driver: whom the head follows, and where it comes down: he fixes the spot DKT_DIVE seconds before every blow and says so (DKT_BLOW), so on every PC it falls that long after the word, on the same spot; where a bomb
 * bursts (DKT_FACE). The PC of the victim: whether he stands there and what he loses, by the place of his own car: every PC works that out for all cars, and the one that drives the car counts. All else (the ways, the bounces) every PC works out by its
 * own clock from the moment it was told; a word that never comes is made up for: the head goes home, a bomb bursts by itself.
 * Escape: the head aims by how its prey drove a moment ago (DKT_LAGS): who drives straight on is hit in full, who turns hard, brakes or takes his turbo gets the edge or nothing. The shield holds.
 * Everything goes by time, never by picture. Sizes come from the owner's model (a tool of ours) by the scale of cars_lore.md, 3.80 ft to its metre: DKT_PIN to DKT_DOORS below, in one place. */
constexpr bool DKT_READY = true;       /* true when it can be played: until then he fires his lender's special and nothing in here runs but on, draw and gone. To try the unfinished one: TM_NEWCAR_READY=1 for every program of the test */
constexpr const char *DKT_MAIN = "Flaming Headbutt", *DKT_ALT = "Last Laugh";      /* the line that names a hit */
enum { DKT_HEAD = 0x17 /* the head wakes and leaves; word: his prey (handle), or 0 */, DKT_BLOW = 0x18 /* it dives at the place; word: number 0 to 2 << 10 | its prey + 1, 0 = nobody */, DKT_HOME = 0x19 /* it flies home */,
       DKT_SERVE = 0x1A /* the bombs come out for the ring at the place; word: 1 << 11 to the rear | the way they go, 256 to the full turn */, DKT_FACE = 0x1B /* one of them bursts at the place; word: number << 8 | victim + 1, 0 = nobody */ };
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
/* ---- the bombs ---- */
constexpr int DKT_BOMBS = 5, DKT_ALL = 40 /* eight trucks at the same time */, DKT_BURN = 25 /* so many burn on one PC, so many leave smoke: the program has 128 places for fires in all */, DKT_SMOKE = 15;
constexpr float DKT_FIRST = .22f, DKT_EVERY = .17f, DKT_POPS = .15f /* from the hatch to its place beside him */, DKT_SHOWS = .48f /* until it leaps */, DKT_ON_THE_DOT = .12f /* on its place nobody is met before that */,
                DKT_FALLS = 92, DKT_BALL = 3 /* half its size */, DKT_MEETS = 2.2f /* who comes so near is met: hardly more than when they were small */, DKT_GROWN = 2.5f /* the small head of his file is 2.6 ft wide: from behind the truck nobody saw that (seen 12-29) */, DKT_LIES = 3 /* seconds, or three bounces */, DKT_BLINKS = 1.2f, DKT_FACE_DMG = 14, DKT_FACE_BY = 6, DKT_FACE_FULL = 4, DKT_FACE_EDGE = 18, DKT_CHAIN = 22 /* one lights the next */, DKT_FUSE = .13f, DKT_STEP = 1 / 120.f, DKT_TUMBLE = 470 /* degrees a second: faster, and nobody sees that it has a face */;
/* Where each of the five laughs (the car's space, x away from its side; the last one in the middle, over the roof). */
/* THE RING. Its middle is fixed as he fires and goes with the word, so it lies on the same spot on every PC. All five first bounces lie in it: four in a square, the last one in the middle. Nobody who stands in it is further than 17.1 ft from one of them, and a burst reaches 18. */
constexpr float DKT_RING = 24, DKT_OUT = 10.6f /* across and along, of the four: 15 ft from the middle */, DKT_DOWN[2] = { 1.56f, .95f } /* from the word to the first bounce of the first one, forward (and 1 s more for each 350 ft) and to the rear */, DKT_ROLL[2] = { .08f, .06f } /* the next one so much later: all five together, or who drives has gone through before the last */,
                DKT_WIDEST = 150 /* its middle lies at most so far before the place where he will be then: as far as they flew before */, DKT_EMPTY = 92 /* nobody there: so far ahead, or 45 before that place */, DKT_BEHIND = 44, DKT_GLIDES = 9 /* 1/s: how it follows */;
struct DktLand { float across, on; }; constexpr DktLand DKT_BEATS[DKT_BOMBS] = { { -DKT_OUT, -DKT_OUT }, { DKT_OUT, -DKT_OUT }, { -DKT_OUT, DKT_OUT }, { DKT_OUT, DKT_OUT }, { 0, 0 } };      /* in the way they go; the even ones leave to the left */
constexpr V3 DKT_SPOTS[DKT_BOMBS] = { { 17, -9, 14 }, { 17, -9, 14 }, { 15, -3, 21 }, { 15, -3, 21 }, { 0, -13, 25 } };

/* ---- our memory: for each car six matrices, eight emitters and a point; for each bomb its fire, its smoke and a point (nothing of the program lies there, tm_newcars.h) ---- */
constexpr uint32_t DKT_MEM = 0x7F248000u, DKT_BOMB_MEM = DKT_MEM + 0x200u * (uint32_t)SLOTS; static_assert(DKT_BOMB_MEM + 0x20u * DKT_ALL <= 0x7F24C000u, "White Widow's block begins there");
constexpr uint32_t dkt_matrix(uint32_t slot, int i) { return DKT_MEM + 0x200u * slot + 0x40u * (uint32_t)i; }
constexpr uint32_t dkt_fire(uint32_t slot, int i) { return DKT_MEM + 0x200u * slot + 0x180u + 4u * (uint32_t)i; }      /* 0 to 5 his hair */
constexpr uint32_t dkt_point(uint32_t slot) { return DKT_MEM + 0x200u * slot + 0x1A0u; }      /* where the head is: its noises go with it */
constexpr uint32_t dkt_bomb(int i) { return DKT_BOMB_MEM + 0x20u * (uint32_t)i; }      /* +0 its fire, +4 its smoke, +0x10 its place */

enum DktLeg { DKT_ON_ROOF, DKT_WAKE, DKT_RISE, DKT_LOOK, DKT_CHASE, DKT_DIVES, DKT_BOUNCE, DKT_FLIES, DKT_LAND };
struct Dkt {      /* what one of them has going */
    uint32_t v; int said;                                       /* which of the two hits now, 0 or 1 */
    int leg, blow; float age, at, lasts;                        /* the piece of the head's way; the next blow; since the use began, in this piece, how long it takes */
    uint32_t prey, seed, obj; V3 to, spot, mark, up, way, lag, over;      /* its prey (handle), the drawn head; where its middle stops, the place on the road below it; where it strikes when nobody is there; the ground, the way of the blow; how its prey drove a moment ago; the place over its prey where this piece ends */
    uint32_t seen; V3 goal, shift, eye, turned;                 /* the car it had its eye on; that place without the shift, what is left of the way to it from the last one's, the same for its face: when its prey dies or another comes it swings over, it does not jump */
    Pose from, is; bool away, low, ground; float high, look;     /* where this piece began, where it is; off the roof; no room above: along the road; the spot lies on the road; how far it can rise; until the next look for a ceiling */
    float hot[6], bright;                                       /* the size of each jet of his hair, 0: none */
    float serve; int out, given; bool rear; float heading;       /* since the bombs were ordered, how many are out (bits), have been asked for; which way */
    float pink;
    V3 mid, rise, land[DKT_BOMBS]; float warm;                   /* the ring they are meant for: its middle on the road, the way up there, where each of them bounces first; 0..1 how hot it shows */
    struct { bool want; float show, in, asks; V3 at, up, goal, pace; uint32_t on; float spin, hid; bool good; } ring[2]; int view;      /* what his driver sees before he fires, ahead and behind: is it there in this picture, how much of it, somebody in it; where it lies, which way is up, where it glides to, with that speed; whom it follows, how he turns, so long has he been hidden (a post, a tree), would he be hit; the driver's part of the screen */
    float far_, sky, closer, turns, slabs[3], ducks, asks; int ask; };      /* how far the bombs leap; the ceiling over him, ft over the road; so long has the view been nearer; how far it looks to the side; what is over him, over the half way to his view and over his view, so high may it stand over his middle (0: as high as it likes), until the next look, which of the three */
Dkt s_dkt[SLOTS];
struct DktBomb { bool smoked; float shows /* > 0: beside its truck, so long until it leaps */; V3 face, way; uint32_t of, obj, seed, on /* the car it hangs on */; int no, hops; int shone; float age, lies, wants /* >= 0: it has to burst, for so long */, fuse /* > 0: a blast has lit it */, turn, blinked; V3 at, was, vel, up, stuck; bool rear; } s_dkt_bombs[DKT_ALL];
struct DktRing { V3 at, up; float age, how; uint32_t seed; bool on, pink, great /* the third blow, the last bomb of a salvo */, air /* it burst high on a car: no ring on the road */; } s_dkt_rings[24];
float s_dkt_left; int s_dkt_six;      /* of a step of the bombs; so many heads burn with all six jets in this picture */
Dkt& dkt_of(const Special& s) { Dkt& q = s_dkt[slot_of(s)]; if (q.v != s.veh) { q = Dkt{}; q.v = s.veh; } return q; }

/* ---- small things ---- */
Pose dkt_look_at(V3 way, V3 at) { Pose p; p.p = at; p.y = unit(way); p.x = unit(V3{ p.y.y, -p.y.x, 0 }); if (len(V3{ p.y.x, p.y.y, 0 }) < .05f) p.x = { 1, 0, 0 }; p.z = cross(p.x, p.y); return p; }
Pose dkt_turned(const Pose& a, float pitch, float yaw, float roll)      /* about its own axes, degrees: nose up, to the left, to the right side down */
{
    const auto rot = [](V3& u, V3& w, float deg) { const float r = deg * .0174533f, c = std::cos(r), s = std::sin(r); const V3 o = u; u = o * c + w * s; w = w * c - o * s; }; Pose p = a; rot(p.y, p.z, pitch); rot(p.x, p.y, yaw); rot(p.z, p.x, roll); return p;
}
Pose dkt_roof(uint32_t v) { Pose p = pose_of(v); p.p = out_there(v, DKT_PIN); return p; }
float dkt_eye(V3 p) { float best = 1e9f; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) { const uint32_t c = CAMERAS + 0x24A0u * i; if (rd(c - 0x1E30u + 0x24A0u) == 1) best = std::fmin(best, len(rv(c + 0x150u) - p)); } return best; }      /* to the nearest view of this PC */
V3 dkt_viewer(V3 p, V3 else_) { float best = 300; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) { const uint32_t c = CAMERAS + 0x24A0u * i; if (rd(c - 0x1E30u + 0x24A0u) != 1) continue; const V3 e = rv(c + 0x150u); if (const float l = len(e - p); l < best && l > 1) best = l, else_ = e; } return else_; }      /* where it stands */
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
uint32_t dkt_mesh(uint32_t v, int which) { for (const auto& m : s_models) if (m.veh == v && v) return m.shot[which]; return 0; }      /* class 4018 the head, 4020 the small one */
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
constexpr uint32_t DKT_FLAME = 0x78, DKT_TIPS = 0x79, DKT_PINK = 0x84, DKT_POP = 0x8C; void look_row(const Look& k);
constexpr Look DKT_LOOKS[] = {
    { DKT_FLAME, 0x2C, 0, { 12, 18 }, 1.2f, { 0, 18 }, { 1.2f, 2 },    .94f, { 0, .5f }, { 1.2f, 2 }, KEEP, KEEP, KEEP, 0, {} },
    { DKT_TIPS,  0x14, 0, {  8, 18 }, .8f,  { 0, 40 }, { .7f, 1.3f },  .3f,  { 1, 4 },   { .10f, .18f }, KEEP, KEEP, KEEP, 0, {} },      /* sparks that leave the ends of it */
    { DKT_PINK,  0x8A, 0, { 15, 25 }, 1.7f, { 0, 360 }, { 0, .1f },    0,    { 0, .9f }, { 1.3f, 2.1f }, -1, .07f, .03f, 190, { 0xFFC0E0F0, 0xFF78BCE8, 0xFF4CA4D0, 0xF43C94A8, 0xD8307C80, 0xA8246054, 0x741A442C, 0x40102800 } },      /* the smoke of the small ones, a pink ribbon behind them */
    { DKT_POP,   0x8E, 2, { 12, 24 }, 15,   { 0, 360 }, { .9f, 2.4f }, 0,    { 1, 4 },   { .2f, .36f },  -1, -1, -1, 255, { 0xFFFFFFFF, 0xFFD0E8FF, 0xFF80C0FF, 0xFFE070FF, 0xFF50A0E8, 0xFF4090B0, 0xE0307870, 0xA0205000 } } };      /* what flies about when one bursts: pink, white, a little gold */
void dkt_looks()
{
    constexpr uint32_t mark = 0xF7CD78u + 0x58u * DKT_TIPS + 8; if (rf(mark) == DKT_LOOKS[1].life[0] && rf(mark + 8) == DKT_LOOKS[1].rate) return;
    for (const Look& k : DKT_LOOKS) { look_row(k); if (k.id != DKT_FLAME && k.id != DKT_TIPS) continue; for (uint32_t i = 0; i < 0x40; i += 4) wr(0xF6FC20u + 0x120u * k.id + 0xC4 + i, rd(0xF6FC20u + 0x120u * k.from + 0xC4 + i)); }      /* the colours over the life stay its own */
    constexpr uint32_t c = 0xF6FC20u + 0x120u * DKT_FLAME; for (uint32_t i = 0; i < 8; i++) { const float x = (float)i / 7; wf(c + 0x2C + 4 * i, .07f - .23f * x); wf(c + 0x9C + 4 * i, .06f + .1f * x); vm_write8(c + 0xC8 + 8 * i, (uint8_t)(110 - 90 * x)); }      /* it widens, then tapers; it rises; how much it glows */
}
/* His fire: the title's own burning particles, attached to matrices of ours whose third axis is the way of the jet. */
constexpr float DKT_BOMB_FIRE = 1.15f;      /* a bomb's, his hair = 1 */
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
void dkt_bomb_burns(Game& f, DktBomb& b, int i) { int n = 0; for (const auto& o : s_dkt_bombs) n += rd(dkt_bomb((int)(&o - s_dkt_bombs))) != 0; if (n < DKT_BURN) dkt_fire_on(f, dkt_bomb(i), b.obj + 0x10, DKT_FLAME, { 0, -.7f, 2 }, DKT_BOMB_FIRE); }
void dkt_bomb_smokes(Game& f, DktBomb& b, int i) { int n = 0; for (int k = 0; k < DKT_ALL; k++) n += rd(dkt_bomb(k) + 4) != 0; if (n < DKT_SMOKE && b.obj) dkt_fire_on(f, dkt_bomb(i) + 4, b.obj + 0x10, DKT_PINK, {}, 1); }
float dkt_blink(const DktBomb& b) { return b.lies < 0 ? 0 : std::fmod(b.lies / DKT_BLINKS * 3, 1.f); }      /* 0..1 in each of the three */
void dkt_bomb_looks(Game& f, DktBomb& b, V3 at)      /* it lies and its nose blinks: red, three times, seen from the other end of the road, too */
{
    if (b.lies < 0 || b.blinked < 0) return; const float x = dkt_blink(b); if (x < .4f && b.shone != (int)b.blinked + 1) { b.shone = (int)b.blinked + 1; const float l = dkt_eye(at); if (l < 500) puff(f, 0x12, at + b.up * (DKT_BALL + 1), lim(.9f + l / 60, 1.2f, 3.6f)); }
}
float dkt_bomb_size(const DktBomb& b)      /* it swells out of the hatch, a bit too far and back; and before it bursts */
{
    if (b.shows > 0) { const float x = lim((DKT_SHOWS - b.shows) / (DKT_POPS * 1.6f), 0, 1); return DKT_GROWN * (.25f + .75f * smooth(lim(x * 1.4f, 0, 1)) + .28f * std::sin(3.14159f * x) * x); }
    if (b.lies < 0) return DKT_GROWN; const float x = dkt_blink(b), e = lim(b.lies / DKT_BLINKS, 0, 1); return DKT_GROWN * (1 + .14f * std::exp(-5 * x) * (.6f + e) + .5f * e * e * e * e);
}

bool dkt_has(int st) { return st >= DKT_HEAD && st <= DKT_FACE; }
bool dkt_placed(int st) { return st == DKT_BLOW || st == DKT_FACE || st == DKT_SERVE; }      /* skull_place(s, p) before enter(); the others read skull_place(s) */
bool dkt_flight(int st) { return st >= DKT_HEAD && st <= DKT_HOME; }
bool dkt_runs_on(int was, int st) { return (dkt_flight(was) && dkt_flight(st)) || (was >= DKT_SERVE && was <= DKT_FACE && st >= DKT_SERVE && st <= DKT_FACE); }
uint32_t dkt_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(DARKTOOTH, dkt_of(s).said) : 0; }
void dkt_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) dkt_of(*s).said = what; five_words(DARKTOOTH, DKT_MAIN, DKT_ALT); hurt(f, from, v, T_WIND, points, at); }
uint32_t dkt_aim(Game& f, const Special& s, bool alt, bool) { return alt ? 0 : nearest(f, s.veh, DKT_REACH, DKT_CONE); }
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
void dkt_fire_ring(V3 at, V3 up_, float how, uint32_t seed, bool pink, bool great, bool air = false) { DktRing* r = &s_dkt_rings[0]; for (auto& i : s_dkt_rings) if (!i.on) { r = &i; break; } else if (i.age > r->age) r = &i; *r = { at, up_, 0, how, seed, true, pink, great, air }; }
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
    hurt_things(f, me, c, DKT_EDGE, T_WIND, DKT_DMG[n], .3f); if (q.ground) { quake(f, spot, q.up, last ? q.way : V3{ 0, 1, 0 }, last ? 1.f : .72f + .12f * (float)n, seed); dkt_fire_ring(spot, q.up, last ? 1.f : .75f, seed, false, last); }
    rsx_hit& h = room_for(s_hits, s_nhits); a3(h.at, spot); a3(h.up, q.up); h.strength = last ? 1.f : .7f; h.which = 0; h.seed = seed; puff(f, 0x14, c, last ? 4.6f : 3.4f); puff(f, 0x12, c, last ? 3.4f : 2.5f); if (!s_riders_seen || !s_five_seen) puff(f, 0x7E, c, last ? 3.4f : 2.4f);
    near_shake(f, spot, last ? 1.1f : .75f, last ? 130.f : 95.f); bang(f, me, CRUSH_BANG, c, 1.3f, -.15f - .25f * (float)n); bang(f, me, last ? A_BOMB : storm_sound(ERUPTS), c, last ? 1.4f : 1.1f, last ? -.5f : .1f - .3f * (float)n); bang(f, me, storm_sound(BLOW), c, .9f, -.2f * (float)n); if (hits) bang(f, me, CAR_HARD, c, 1.2f, -.3f);
    tell("the head of player %u strikes, blow %d, at %.0f %.0f %.0f, %s: %d hit in full", player(me), n, spot.x, spot.y, spot.z, q.ground ? "road" : "air", hits);
}
void dkt_lasts(Game& f, const Special& s, uint32_t i, uint32_t id, uint32_t m, V3 at, float scale) { lasting(f, s, i, id, m, at, scale); dkt_fire_here(rd(HAND + 16 * slot_of(s) + 4 * i), m, at); }
void dkt_tears(Game& f, Special& s, Dkt& q)      /* off the roof */
{
    const uint32_t v = s.veh, m = body(v) + 0x10; const V3 n = out_there(v, DKT_NECK); quiet(f, s); q.away = true; if (!q.obj) { const uint32_t mesh = dkt_mesh(v, 0); q.obj = dkt_thing(f, mesh, 1); } dkt_thing_at(q.obj, q.is); dkt_sized(q.obj, dkt_big(q));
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

/* ---- the bombs ---- */
void dkt_bomb_ends(Game& f, DktBomb& b) { const int i = (int)(&b - s_dkt_bombs); dkt_fire_ends(f, dkt_bomb(i)); dkt_fire_ends(f, dkt_bomb(i) + 4); dkt_thing_ends(f, b.obj); b = DktBomb{}; }
DktBomb* dkt_bomb_of(uint32_t v, int no) { for (auto& b : s_dkt_bombs) if (b.of == v && b.no == no) return &b; return nullptr; }
V3 dkt_hatch(const DktBomb& b) { return b.rear ? V3{ DKT_DOORS.x * (b.no == 4 ? 0.f : b.no & 1 ? 1.f : -1.f), DKT_DOORS.y, DKT_DOORS.z } : DKT_HATCH[b.no & 1 ? 0 : 1]; }
V3 dkt_laughs_at(const DktBomb& b)      /* beside its truck: out of the hatch in an arc, then it hangs there and shakes with laughter */
{
    const float t = DKT_SHOWS - b.shows, x = lim(t / DKT_POPS, 0, 1), k = 1 - (1 - x) * (1 - x), left = b.no & 1 ? 1.f : -1.f; const V3 h = dkt_hatch(b), to = b.stuck; V3 p = h + (to - h) * k; p.z += 3 * std::sin(3.14159f * x) + (.35f * std::sin(38 * t) + .5f * std::sin(9 * t)) * x; p.x += left * .3f * std::sin(23 * t) * x; return out_there(b.of, p);
}
Pose dkt_bomb_pose(const DktBomb& b, V3 at)      /* beside the truck it looks at the viewer; it tumbles over its crown as it goes; at the end it lies on its back and looks up */
{
    if (b.shows > 0) { const float t = DKT_SHOWS - b.shows, left = b.no & 1 ? 1.f : -1.f; return dkt_turned(dkt_look_at(dkt_viewer(at, place(b.of) + front(b.of) * DKT_SEAT.y + V3{ 0, 0, DKT_SEAT.z }) - at, at), 7 * std::sin(38 * t), left * 70 * (1 - smooth(lim(t / DKT_POPS, 0, 1))), left * 15 * std::sin(13 * t)); }
    const V3 d = len(flat(b.vel)) > .5f ? unit(flat(b.vel)) : V3{ 0, 1, 0 }; Pose r = dkt_turned(dkt_look_at(d, at), -b.turn, 0, 0); if (b.age < .2f && len(b.face) > .5f) r = turned_by(mix(quat(dkt_look_at(b.face, at)), quat(r), smooth(b.age / .2f)), at); if (b.lies < 0) return r;
    Pose up_; up_.y = b.up; up_.x = unit(cross(b.up, d)); up_.z = cross(up_.x, up_.y); up_.p = at; return turned_by(mix(quat(r), quat(up_), smooth(b.lies / .22f)), at);
}
/* The way there: over the road in an arc, on its spot after t seconds; under a ceiling lower and so faster. What touches the road is not its middle but the side it flies with. */
void dkt_throws(const Dkt& q, DktBomb& b, float t, float top)
{
    const V3 foot = q.land[b.no]; V3 to = foot + V3{ 0, 0, DKT_BALL }; t = std::fmax(t, .3f); for (int i = 0; i < 12; i++) { const float up_ = (to.z - b.at.z) / t + .5f * DKT_FALLS * t; if (up_ <= 0 || b.at.z + up_ * up_ / (2 * DKT_FALLS) < top) break; t *= .9f; }
    for (int i = 0; i < 3; i++) { b.vel = flat(to - b.at) * (1 / t); b.vel.z = (to.z - b.at.z) / t + .5f * DKT_FALLS * (t + DKT_STEP); to = foot - unit(b.vel - V3{ 0, 0, DKT_FALLS * t }) * DKT_BALL; }
}
void dkt_served(Game& f, Special& s, Dkt& q, int no, float late)      /* one comes out */
{
    q.out |= 1 << no; DktBomb* n = nullptr; for (auto& b : s_dkt_bombs) if (!b.of) { n = &b; break; } if (!n) return; DktBomb& b = *n; const uint32_t v = s.veh; const float left = no & 1 ? 1.f : -1.f; const V3 d{ std::cos(q.heading), std::sin(q.heading), 0 };
    b = DktBomb{}; b.of = v; b.no = no; b.lies = b.wants = -1; b.up = { 0, 0, 1 }; b.rear = q.rear; b.seed = player(v) * 7u + (uint32_t)no * 131u + s.target; b.at = b.was = out_there(v, dkt_hatch(b)); const float loud = no == 4 ? 1.f : .7f;
    if (q.rear) { b.turn = 40 * (float)no; b.way = d; dkt_throws(q, b, DKT_DOWN[1] + DKT_ROLL[1] * (float)no - q.serve, 1e6f); b.age = late; }
    else {      /* its place beside him: under a ceiling, not in a wall */
        b.shows = std::fmax(DKT_SHOWS - late, .02f); V3 to = DKT_SPOTS[no]; to.x *= left; to.z = std::fmin(to.z, std::fmax(q.sky - 3.5f - 1.3f * DKT_BALL, 7.f)); const V3 from = out_there(v, no == 4 ? V3{ 0, to.y, to.z - 2 } : V3{ left * 7.5f, to.y, to.z });
        if (no < 4 && !free_line(f, from, out_there(v, to + V3{ left * DKT_BALL, 0, 0 }))) { const float l = len(rv(f.local(0) + 0x40u) - from); to.x = left * std::fmax(7.5f + l - DKT_BALL, 8.f); } b.stuck = to; }
    const int i = (int)(n - s_dkt_bombs); const uint32_t mesh = dkt_mesh(v, 1); b.obj = mesh ? dkt_thing(f, mesh, DKT_GROWN) : dkt_thing(f, rd(0x14E1170u + 4 * 0xAu), DKT_GROWN); dkt_thing_at(b.obj, dkt_bomb_pose(b, b.at)); dkt_sized(b.obj, dkt_bomb_size(b)); if (b.obj) dkt_bomb_burns(f, b, i); wv(dkt_bomb(i) + 0x10, b.at, 1);
    bang(f, v, SALVO, b.at, .9f, .1f + .15f * (float)no); bang(f, v, 0x19289A4u /* the laugh of the big one, smaller and higher each time; the last one's is low */, b.at, loud, no == 4 ? -.15f : .35f + .12f * (float)no); puff(f, 0x15, b.at, 1); { const V3 flash = b.at + (q.rear ? front(v) * -3.f : side(v) * (left * 4)); puff(f, 0x12, flash, 1.6f); puff(f, 0x14, flash, 1.2f); } /* a flash beside the awning: his driver sees left, right, left */ if (no == 0) { rumble(f, v); shake(f, v, .3f); }
}
void dkt_leaps(Game& f, DktBomb& b)      /* over the road in a high arc, to its spot in the ring */
{
    b.shows = 0; b.age = 0; b.face = unit(dkt_viewer(b.at, b.at + V3{ 0, 0, 9 }) - b.at); const Special* s = find(b.of); if (!s || !alive(b.of)) { b.vel = { 0, 0, 0 }; return; } const Dkt& q = dkt_of(*s);
    const V3 me = place(b.of); Ground g; float road = me.z - 3; if (ground(f, me, 20, g)) road = g.z; dkt_throws(q, b, DKT_DOWN[0] + q.far_ / 350 + DKT_ROLL[0] * (float)b.no - q.serve, std::fmin(b.at.z + 14, road + q.sky - DKT_BALL - 1));
    b.turn = 150; b.way = { std::cos(q.heading), std::sin(q.heading), 0 }; bang(f, b.of, TOSS, b.at, 1, .2f); bang(f, b.of, A_LIT, b.at, .7f, .5f);
}
/* One of them bursts, on every PC. victim: whom the driver's PC has seen it on. */
void dkt_bursts(Game& f, uint32_t of, int no, V3 at, uint32_t victim)
{
    if (DktBomb* b = dkt_bomb_of(of, no)) dkt_bomb_ends(f, *b); if (Special* s = find(of)) dkt_of(*s).out |= 1 << no; const uint32_t seed = ((uint32_t)(int32_t)std::lround(at.x) * 7919u + (uint32_t)(int32_t)std::lround(at.y) * 104729u + (uint32_t)no) | 1u;
    bool end = true; for (const auto& b : s_dkt_bombs) end &= b.of != of;      /* the last one of this salvo: the largest fire */
    each_car([&](uint32_t v) {
        if (!enemy(of, v)) return; const V3 r = place(v) + V3{ 0, 0, .8f } - at; const float l = std::fmax(len(r) - half_of(v, unit(flat(r))), 0.f); const bool his = v == victim && l < 40; if (!his && (l > DKT_FACE_EDGE || !(free_line(f, at + V3{ 0, 0, 1.5f }, place(v) + V3{ 0, 0, 2 }) || object(f, vm_read16(f.local(0) + 0x2Au))))) return;
        const float near_ = his ? 1 : lim(1 - (l - DKT_FACE_FULL) / (DKT_FACE_EDGE - DKT_FACE_FULL), 0, 1); dkt_hurt(f, of, v, 1, DKT_FACE_BY + (DKT_FACE_DMG - DKT_FACE_BY) * near_, at); if (rf(v + V_SHIELD) > 0) return; rumble(f, v); shake(f, v, .3f + .4f * near_); if (hangs(v) || copter(v)) return;
        const float k = (too_heavy(v) ? .4f : 1.f) * (.4f + .6f * near_); const V3 out = unit(flat(r)); speeds(f, v, speed(v) + out * (15 * k) + V3{ 0, 0, 13 * k }, turning(v) + cross(V3{ 0, 0, 1 }, out) * (.8f * k) + V3{ 0, 0, (no & 1 ? .9f : -.9f) * k }); });
    hurt_things(f, of, at, DKT_FACE_EDGE, T_WIND, DKT_FACE_DMG, .1f); Ground g; const bool on = ground(f, at, 6, g); if (on) { V3 up_; hill_at(f, V3{ at.x, at.y, g.z }, 6, up_); rsx_hit& h = room_for(s_hits, s_nhits); a3(h.at, V3{ at.x, at.y, g.z }); a3(h.up, up_); h.strength = .5f; /* only the kernel: this ball is orange-red (seen), the burst is to be pink */ h.which = 1; h.seed = seed; dkt_fire_ring({ at.x, at.y, g.z }, up_, .72f, seed, true, end); } else dkt_fire_ring(at, { 0, 0, 1 }, .72f, seed, true, end, true);
    if (dkt_eye(at) < 600) { puff(f, 0x14, at, 2.2f); puff(f, 0x12, at + V3{ 0, 0, 1 }, 2.6f); puff(f, DKT_POP, at + V3{ 0, 0, 1 }, 1.3f); if (!on || !s_riders_seen) puff(f, 0x7E, at, 1.8f); } bang(f, of, BANG, at, 1, .1f + .14f * (float)no); bang(f, of, A_HIT, at, .8f, .4f); near_shake(f, at, .55f, 75);
    for (auto& b : s_dkt_bombs) if (b.of && b.wants < 0 && b.fuse <= 0 && b.shows <= 0) { const V3 r = b.at - at; const float l = len(r); if (l < DKT_CHAIN) b.fuse = DKT_FUSE; else if (l < 2 * DKT_CHAIN && b.lies < 0 && b.hops > 0 /* never on its way to the ring */) b.vel = b.vel + unit(flat(r)) * 22 + V3{ 0, 0, 20 }; }
    tell("bomb %d of player %u bursts at %.0f %.0f %.0f, %s", no, player(of), at.x, at.y, at.z, victim ? "on a car" : "on the road");
}
void dkt_landed(const DktBomb& b, V3 hit)      /* (for the measurements) */
{
    const Special* s = find(b.of); if (!s) return; const Dkt& q = dkt_of(*s); float best = 1e6f, off_ = 0; each_car([&](uint32_t v) { if (!enemy(b.of, v)) return; if (const float l = len(flat(place(v) - hit)); l < best) best = l, off_ = len(flat(place(v) - q.mid)); });
    tell("bomb %d of player %u FIRST BOUNCE %.0f %.0f %.0f after %.2f s, %.1f ft from the middle of the ring; the nearest enemy %.1f ft away, he is %.1f from the middle", b.no, player(b.of), hit.x, hit.y, hit.z, q.serve, len(flat(hit - q.mid)), best, off_);
}
void dkt_stays(DktBomb& b)      /* it bounces on inside the ring: the first time over its middle, the second time out to its own part of it, where it lies down */
{
    const Special* s = find(b.of); if (!s || b.hops > 2) return; const Dkt& q = dkt_of(*s); if (len(flat(b.at - q.mid)) > 70) return; const DktLand& k = DKT_BEATS[b.no]; const V3 d = b.way, sd{ d.y, -d.x, 0 }, own_ = b.no == 4 ? d : unit(sd * k.across + d * k.on), next{ -own_.y, own_.x, 0 };
    const V3 to = q.mid + (b.hops == 1 ? own_ * (b.no == 4 ? 6.f : -5.f) : b.no == 4 ? own_ * -4.f : unit(own_ + next * .7f) * 12), go = flat(to - b.at) * (DKT_FALLS / (2 * b.vel.z)); const float l = len(go); b.vel = V3{ 0, 0, b.vel.z } + go * (l > 60 ? 60 / l : 1.f);
}
void dkt_bomb_hits(Game& f, DktBomb& b, uint32_t v) { b.wants = 0; b.on = v; b.stuck = into(pose_of(v), Pose{ {}, {}, {}, b.at }).p; noise(f, b.of, CAR_HARD, body(v) + 0x40, true); }
void dkt_bomb_step(Game& f, DktBomb& b, float h)
{
    b.was = b.at; if (b.shows > 0) { if (b.wants >= 0) { b.wants += h; return; } b.at = dkt_laughs_at(b); if ((b.shows -= h) <= 0 || !alive(b.of)) dkt_leaps(f, b); return; }
    b.age += h; if (b.fuse > 0 && (b.fuse -= h) <= 0 && b.wants < 0) b.wants = 0; if (b.wants >= 0) { b.wants += h; if (b.on && alive(b.on)) { b.at = out_there(b.on, b.stuck); return; } }
    if (b.lies >= 0) {
        b.lies += h; const float x = b.lies / DKT_BLINKS, n = std::floor(x * 3); if (n > b.blinked && n < 3) { b.blinked = n; bang(f, b.of, A_LIT, b.at, .5f + .15f * n, .3f + .3f * n); } if (b.lies >= DKT_BLINKS && b.wants < 0) b.wants = 0;
        b.vel = b.vel * std::exp(-7 * h); const V3 to = b.at + flat(b.vel) * h; Ground g; if (len(flat(b.vel)) > 1 && free_line(f, b.at, to + unit(flat(b.vel)) * DKT_BALL) && ground(f, to, 8, g)) b.at = { to.x, to.y, g.z + DKT_BALL * .8f }; return; }
    b.vel.z -= DKT_FALLS * h; b.turn += DKT_TUMBLE * h; V3 to = b.at + b.vel * h; const V3 d = unit(b.vel);
    if (!free_line(f, b.at, to + d * DKT_BALL)) {
        const uint32_t o = f.local(0) + 0x20u, v = object(f, vm_read16(f.local(0) + 0x2Au)); const V3 hit = rv(o + 0x20u), n = unit(rv(o + 0x30u)); if (v == b.of && b.age < .6f) { b.at = to; return; } if (v && enemy(b.of, v)) { b.at = hit - d * .3f; dkt_bomb_hits(f, b, v); return; }
        const float in = dot(b.vel, n); if (in < 0) { const bool floor_ = n.z > .55f; b.vel = b.vel - n * (in * (floor_ ? 1.5f : 1.8f)); if (floor_) { if (!b.hops) dkt_landed(b, hit); b.hops++; b.up = n; b.vel.x *= .88f; b.vel.y *= .88f; const float least = b.rear ? 14.f : 35 - 6 * (float)b.hops; if (b.vel.z < least) b.vel.z = least; dkt_stays(b); }
            bang(f, b.of, CAR_HARD, hit, .75f, -.35f + .4f * (float)b.hops + (floor_ ? 0.f : .25f)); if (dkt_eye(hit) < 400) puff(f, 0x15, hit + n * .4f, .9f); if (floor_ && (b.hops >= 3 || b.age > DKT_LIES)) { b.lies = 0; b.blinked = -1; b.vel = b.vel * .55f; b.at = hit + n * (DKT_BALL * .8f); return; } }
        b.at = hit + n * DKT_BALL; return; }
    b.at = to; if (b.age > 7) b.wants = std::fmax(b.wants, 0.f);
}
void dkt_bomb_near(Game& f, DktBomb& b)      /* a line is thin: whoever it brushes counts, too */
{
    if (b.wants >= 0 || (b.rear && b.age < .12f) || b.shows > DKT_SHOWS - DKT_ON_THE_DOT - DKT_POPS) return; each_car([&](uint32_t v) {
        if (b.wants >= 0 || !enemy(b.of, v)) return; const Hull h = hull(v); const V3 r = b.at - place(v), l = V3{ dot(r, side(v)), dot(r, front(v)), dot(r, up(v)) } - h.mid; if (std::fabs(l.x) < h.half.x + DKT_MEETS && std::fabs(l.y) < h.half.y + DKT_MEETS && std::fabs(l.z) < h.half.z + DKT_MEETS + .5f) dkt_bomb_hits(f, b, v); });
}
void dkt_serve_tick(Game& f, Special& s, Dkt& q, float d)
{
    q.serve += d; for (int i = 0; i < DKT_BOMBS; i++) { const float at = q.rear ? .22f + .08f * (float)i : DKT_FIRST + DKT_EVERY * (float)i; if (q.serve >= at && !(q.out >> i & 1)) dkt_served(f, s, q, i, q.serve - at); }
    if (q.serve < .3f && q.serve < DKT_FIRST) { const float k = lim(q.serve / .08f, 0, 1) * (std::fmod(q.serve, .09f) < .04f ? .3f : 1.f); for (int i = 0; i < 2; i++) lamp(f, s, out_there(s.veh, q.rear ? V3{ i ? 3.f : -3.f, DKT_DOORS.y - 4, 4 } : DKT_HATCH[i] + V3{ i ? -5.f : 5.f, 0, -1 }), V3{ 4, .8f, 2.2f } * k, 40, i); }
    else for (int i = 0; i < 2; i++) { const DktBomb* l = nullptr; for (const auto& b : s_dkt_bombs) if (b.of == s.veh && b.no % 2 == i && (!l || b.no < l->no)) l = &b; if (!l) { dark(f, s, i); continue; } const float x = dkt_blink(*l); lamp(f, s, l->at + V3{ 0, 0, l->lies < 0 ? 0.f : 4.f }, (l->lies < 0 ? V3{ 4.2f, 1.1f, 2 } : V3{ 6, .5f, .7f } * (x < .4f ? 1.f : .25f)), 46, i); }      /* pink over the road, one light to each side */
    if (!own(s.veh)) return; const int all = (1 << DKT_BOMBS) - 1; bool any = false; DktBomb* first_ = nullptr; for (auto& b : s_dkt_bombs) if (b.of == s.veh) { any = true; if (b.wants >= 0 && (!first_ || b.wants > first_->wants)) first_ = &b; }
    if (first_ && (s.st == DKT_SERVE || s.t >= .1f)) { DktBomb& b = *first_; skull_place(s, b.at); const uint32_t v = b.on && alive(b.on) ? player(b.on) + 1u : 0; enter(f, s, DKT_FACE, (uint32_t)b.no << 8 | v); return; }      /* one at a time: each word has its own journey */
    if (q.out == all && !any && q.serve > 1.4f && s.t > .25f) done(f, s);
}

/* ---- the ring ---- */
/* It has been fired: where the five bounce first. A spot behind a wall, over an edge or on a roof goes nearer to the middle until it is good. */
void dkt_meant(Game& f, const Special& s, Dkt& q)
{
    Ground g; V3 m = skull_place(s); if (ground(f, m, 12, g)) m.z = g.z; q.mid = m; q.rise = { 0, 0, 1 }; hill_at(f, m, 12, q.rise); q.far_ = len(flat(m - place(s.veh))); q.warm = q.ring[q.rear].show > 0 ? q.ring[q.rear].in : 0; const V3 d{ std::cos(q.heading), std::sin(q.heading), 0 }, sd{ d.y, -d.x, 0 };
    for (int i = 0; i < DKT_BOMBS; i++) { q.land[i] = m; const V3 off_ = sd * DKT_BEATS[i].across + d * DKT_BEATS[i].on; if (i < 4) for (float k = 1; k > .2f; k -= .25f) { const V3 p = m + off_ * k; if (ground(f, V3{ p.x, p.y, m.z + 2 }, 24, g) && g.up > .5f && std::fabs(g.z - m.z) < 12 && free_line(f, m + V3{ 0, 0, 4 }, V3{ p.x, p.y, g.z + 4 })) { q.land[i] = { p.x, p.y, g.z }; break; } } }
}
/* Where they would come down if he fired now: on the enemy in front of him, as far on as that one will have driven by then (he is thought to go on turning a little); nobody: a fixed way ahead, nearer before a wall or an edge. The same for the ring, for the shot and for the computer's drivers.
 * To the rear: right behind him, or a little further, before who chases him. had: whom it followed a moment ago, he keeps it as long as he is hardly further away than another; pace and spin: how that one drives, smoothed (0: as he does now). */
struct DktGoal { V3 at; uint32_t on; bool good /* he is in reach where he will be then */; };
DktGoal dkt_goal(Game& f, uint32_t me, bool rear, uint32_t had = 0, const V3* pace = nullptr, float spin = 0, bool keep = false /* had: also when he is hidden just now */)
{
    const V3 p = place(me), u = flat(speed(me)), d = unit(flat(front(me))) * (rear ? -1.f : 1.f), sd{ d.y, -d.x, 0 }; uint32_t on = 0; float best = 1e9f;
    each_car([&](uint32_t v) {
        if (!enemy(me, v)) return; const V3 r = place(v) - p; const float l = dot(r, d), x = std::fabs(dot(r, sd)), wide = v == had ? 1.25f : 1.f, m = len(flat(r)) * (v == had ? .7f : 1.f); if (m >= best || std::fabs(r.z) > 35 || l < (rear ? 8 : 18) / wide || l > (rear ? 95 : 175) * wide || x > (8 + .3f * l) * wide || (!(v == had && keep) && !sees(f, me, v))) return; best = m; on = v; });
    const auto on_ground = [&](V3 q) { Ground g; if (ground(f, q, 45, g)) q.z = g.z; else q.z = p.z - 3.5f; return q; };
    if (rear) {      /* they leave .3 s after the press: from where he is then */
        const V3 from = p + u * .3f; V3 to = from + d * DKT_BEHIND; bool good = false; if (on) { const V3 r = place(on) + (pace ? *pace : flat(speed(on))) * 1.05f - from; to = from + d * lim(dot(r, d), DKT_BEHIND, 70) + sd * lim(dot(r, sd), -16, 16); good = len(flat(from + r - to)) < 14; }
        const V3 w = flat(to - p); return { skull_rest(f, p, unit(w), len(w)), on, good }; }
    if (!on) { const float t = DKT_DOWN[0] + 2 * DKT_ROLL[0] + .3f; return { skull_rest(f, p, d, std::fmax(DKT_EMPTY, 45 + std::fmax(dot(u, d), 0.f) * t)), 0, false }; }
    const V3 e = place(on), w = pace ? *pace : flat(speed(on)); if (!pace) spin = turning(on).z; V3 to = e; float t = 0; const float fast = len(w);
    for (int i = 0; i < 2; i++) { t = DKT_DOWN[0] + 2 * DKT_ROLL[0] + len(flat(to - p)) / 350; const float a = lim(.4f * spin * t, -1.f, 1.f), k = t * (std::fabs(a) > .01f ? std::sin(a) / a : 1), c = std::cos(a), n = std::sin(a); to = e + V3{ c * w.x - n * w.y, n * w.x + c * w.y, 0 } * k; }
    const V3 meant = to; const float far_ = dot(to - p - u * t, d), l = dot(to - p, d); if (far_ > DKT_WIDEST) to = to - d * (far_ - DKT_WIDEST); if (l < 30) to = to + d * (30 - l); { const float x = dot(to - p, sd), most = .7f * std::fmax(dot(to - p, d), 0.f) + 8; to = to + sd * (lim(x, -most, most) - x); }
    const V3 way = flat(to - e); const float go = len(way); return { go > 3 && fast > 3 ? skull_rest(f, e, way * (1 / go), go) : on_ground(e), on, len(flat(meant - to)) < 14 };
}
/* What his driver sees of it before he fires: it glides after that place, so that nothing jumps or trembles; when it has to go far (somebody else), it goes out there and comes up here. */
void dkt_aims(Game& f, Special& s, Dkt& q, bool alt, float d)
{
    const uint32_t v = s.veh; if (!own(v) || !person(v) || !s.hand || !alive(v) || s.st >= LINK_A || s.wait > 0 || rounds(f, s) < 1 || hangs(v)) return; { const uint32_t p = f.local(0x100); f.go(0xD28C0u, { p, rd(v + V_CAR) }); q.view = vm_read8(p); } if (q.view > 3) return;
    const int i = tm_look_behind((uint32_t)q.view); if (!i && !alt) return;      /* to the rear he has only the bombs, whatever is chosen */ auto& r = q.ring[i];
    if (r.on && !alive(r.on)) r.on = 0; if (r.on) { const V3 w = flat(speed(r.on)); r.pace = r.pace + (w - r.pace) * (1 - std::exp(-7 * d)); r.spin += (turning(r.on).z - r.spin) * (1 - std::exp(-5 * d)); }
    const bool fresh = r.show <= 0; if (fresh) r.asks = 0, r.on = 0, r.in = 0; const V3 goes = r.on ? r.pace : flat(speed(v)); r.goal = r.goal + goes * d; if (!fresh) r.at = r.at + goes * d;
    if ((r.asks -= d) <= 0) { r.asks = .05f; r.hid = !r.on || sees(f, v, r.on) ? 0 : r.hid + .05f; const DktGoal g = dkt_goal(f, v, i, r.on, r.on ? &r.pace : nullptr, r.spin, r.hid < .6f); r.goal = g.at; r.good = g.good; if (g.on != r.on) { r.on = g.on; if (g.on) r.pace = flat(speed(g.on)), r.spin = turning(g.on).z; } }
    if (fresh) r.at = r.goal, r.up = { 0, 0, 1 }; const V3 w = r.goal - r.at; if (len(flat(w)) > 48) return;      /* not wanted: it goes out, and comes up at the new place */ r.at = r.at + w * (1 - std::exp(-DKT_GLIDES * d)); r.want = true;
    Ground g; if (ground(f, V3{ r.at.x, r.at.y, r.goal.z }, 30, g)) r.at.z += (g.z - r.at.z) * (std::fabs(g.z - r.at.z) > 6 ? 1 : 1 - std::exp(-25 * d)); else r.want = false; V3 up_; hill_at(f, r.at, 12, up_); r.up = unit(r.up + (up_ - r.up) * (fresh ? 1 : 1 - std::exp(-12 * d)));
    r.in += ((r.on && r.good && len(flat(w)) < 14 ? 1.f : 0.f) - r.in) * (1 - std::exp(-10 * d));
}

/* ---- states ---- */
void dkt_enter(Game& f, Special& s, int was)
{
    Dkt& q = dkt_of(s); const uint32_t v = s.veh; five_words(DARKTOOTH, DKT_MAIN, DKT_ALT); if (s.st < LINK_A) { if (q.away || q.leg) dkt_head_ends(f, s, q, !alive(v)); return; } q.said = s.st >= DKT_SERVE;
    if (s.st == DKT_HEAD || (dkt_flight(s.st) && !q.leg)) {      /* (the first word was lost: what is missing goes by at once) */
        q.leg = DKT_WAKE; q.blow = 0; q.age = q.at = 0; q.lasts = DKT_WAKES; q.prey = s.st == DKT_HEAD ? s.target : 0; q.is = q.from = dkt_roof(v); q.way = unit(flat(front(v))); q.mark = skull_rest(f, place(v), q.way, DKT_AHEAD[0]); q.look = 0; q.lag = q.shift = q.turned = {}; q.eye = q.mark; q.seen = 0; if (const uint32_t e = dkt_prey(f, s, q)) q.lag = speed(e), q.seen = e, q.eye = place(e) + V3{ 0, 0, 1 };
        Ground g; const V3 p = place(v); const float road = ground(f, p, 12, g) ? g.z : p.z - 3.5f, r = roof_over(f, V3{ p.x, p.y, road }); q.high = r > 0 ? lim(r - DKT_OVER - DKT_CROWN - 1, 0, DKT_HIGH) : DKT_HIGH; q.low = r > 0 && r < DKT_LOW + DKT_CROWN + 8;
        if (s.st == DKT_HEAD) { hum(f, s, HYDRAULICS); bang(f, v, A_LIT, q.is.p, 1, -.2f); bang(f, v, A_BREATH, q.is.p, 1, .4f); shake(f, v, .35f); rumble(f, v); return; } dkt_tears(f, s, q); }
    if (s.st == DKT_BLOW) {
        if (!q.away) dkt_tears(f, s, q); const uint32_t n = s.target & 0x1Fu; q.blow = std::min((int)(s.target >> 10 & 3u), 2); const uint32_t e = n ? car_of(n - 1) : 0; if (!own(v)) { if (e) q.prey = handle(f, e); else q.prey = 0; }
        const V3 p = skull_place(s); Ground g; q.ground = ground(f, p, 5, g) && std::fabs(g.z - p.z) < 4; q.up = { 0, 0, 1 }; V3 at = p; if (q.ground) { at.z = g.z; hill_at(f, at, 9, q.up); } q.leg = DKT_DIVES; q.at = 0; q.lasts = DKT_DIVE; q.from = q.is; const V3 d = flat(at - q.from.p); if (len(d) > 3 && q.blow == 2) q.way = unit(d);
        q.spot = at; q.to = q.ground ? at + q.up * (DKT_CROWN * (q.low ? 1.2f : DKT_GIANT)) : at; if (e && len(flat(place(e) - at)) < 14 && q.blow < 2) q.to.z += 2; bang(f, v, storm_sound(GUST), q.is.p, 0, 0); bang(f, v, A_LIT, q.is.p, 1, .2f + .2f * (float)q.blow); }
    if (s.st == DKT_HOME) { if (!q.away) dkt_tears(f, s, q); q.blow = 3; q.leg = DKT_FLIES; q.at = 0; q.from = q.is; q.lasts = lim(len(q.is.p - dkt_roof(v).p) / 200, .85f, 1.5f); dark(f, s, 1); }
    if (s.st == DKT_SERVE) { q.serve = 0; q.out = 0; q.rear = s.target >> 11 & 1u; q.heading = (float)(s.target & 0xFFu) * (6.28319f / 256); dkt_meant(f, s, q); { Ground g; const V3 p = place(v); const float road = ground(f, p, 12, g) ? g.z : p.z - 3.5f, r = roof_over(f, V3{ p.x, p.y, road }); q.sky = r > 0 ? r : 1e6f; }  const V3 at = out_there(v, q.rear ? DKT_DOORS : V3{ 0, -6.8f, 7.6f }); bang(f, v, storm_sound(CLASHES), at, 1, .3f); bang(f, v, CRUNCH, at, .7f, .5f); rumble(f, v); }
    if (s.st == DKT_FACE) { if (was < DKT_SERVE) q.serve = 9, q.out = 31; const uint32_t n = s.target & 0x1Fu; dkt_bursts(f, v, (int)(s.target >> 8 & 7u), skull_place(s), n ? car_of(n - 1) : 0); }
}
void dkt_tick(Game& f, Special& s, float d)
{
    Dkt& q = dkt_of(s); if (s.st < LINK_A || s.over) return; if (dkt_flight(s.st)) dkt_head_tick(f, s, q, d); else dkt_serve_tick(f, s, q, d);
}
void dkt_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    Dkt& q = dkt_of(s); dkt_aims(f, s, q, alt, dt()); if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return; const uint32_t v = s.veh, e = aim(f, s, alt, rear); take_round(f, s); rumble(f, v); alt = alt || rear;      /* to the rear there are only the bombs */
    if (!alt) { enter(f, s, DKT_HEAD, handle(f, e)); return; } 
    const auto& r = q.ring[rear]; const V3 to = r.want && r.show > .4f ? r.at : dkt_goal(f, v, rear).at; V3 d = flat(to - place(v)); d = len(d) > 6 ? unit(d) : front(v) * (rear ? -1.f : 1.f);      /* exactly where the ring lies that he sees */
    skull_place(s, to); enter(f, s, DKT_SERVE, (rear ? 1u << 11 : 0) | ((uint32_t)(int32_t)std::lround(std::atan2(d.y, d.x) * (256 / 6.28319f)) & 0xFFu));
}
void dkt_off(Game& f, Special& s) { Dkt& q = dkt_of(s); if (q.away || q.leg) dkt_head_ends(f, s, q, !alive(s.veh)); }
/* The driver's view, at most 1.5 s each time, softly there and home. The bombs: up, so that he looks over his own burning head and sees them come down. The blows: nearer, over his roof, and towards whom the head strikes. */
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
    Dkt& q = dkt_of(s); const bool blows = dkt_flight(s.st) && !s.over && (q.blow > 0 || q.leg == DKT_DIVES) && q.leg != DKT_LAND, bombs = (s.st == DKT_SERVE || s.st == DKT_FACE) && !s.over && !q.rear && q.serve > .62f && q.serve < .62f + DKT_CLOSER - DKT_SETTLE; if (blows) q.closer += d; else if (!dkt_flight(s.st)) q.closer = 0;
    const float rise = smooth(lim((q.serve - .62f) / .5f, 0, 1)); View k = bombs || (s.st >= DKT_SERVE && s.st <= DKT_FACE) ? View{ 2 + 6 * rise, 3 + 16 * rise, 0, 8 + 22 * rise } : View{ -16, 0, -4, 16 }; const bool on = bombs || (blows && q.closer < DKT_CLOSER - DKT_SETTLE); if (!on && s.away > 0) s.away = std::fmax(s.away - d * (1 / DKT_SETTLE - 1), 1e-4f);      /* (look_so takes a second for the way home) */
    if (s.away <= 0 && !on) { q.turns = 0; return; } if (k.up > 0) k.up = std::fmin(k.up, std::fmax(q.sky - 3.5f - DKT_SEAT.z - 2, 0.f)); /* under a ceiling it stays where it is */ look_so(s, d, on, k, bombs ? .4f : .5f);
    float want = 0; if (blows) { const V3 r = (q.leg == DKT_DIVES ? q.spot : q.over) - place(s.veh); const float y = dot(r, front(s.veh)), x = dot(r, side(s.veh)); want = y > 5 ? lim(52 * x / y, -30, 30) : 0; } q.turns += (want - q.turns) * (1 - std::exp(-5 * d)); if (s.away <= 0 || std::fabs(q.turns) < .05f || !person(s.veh)) return; const float w = q.turns * s.away * s.away * (3 - 2 * s.away);
    if (const uint32_t c = dkt_camera(s.veh)) wv(c + 0x120, rv(c + 0x120) + V3{ w, 0, 0 });
}
constexpr float DKT_MIDDLE = .691f;      /* his middle axle stands 17.05 of the 24.66 ft behind the first one (numbers.json) */
void dkt_late(ppu_context* ctx, Game& f, Special& s, float d) { tm_newcar_middle(ctx, s.veh, DKT_MIDDLE); dkt_ducks(f, s, d); Dkt& q = dkt_of(s); const bool open = s.st >= DKT_SERVE && s.st <= DKT_FACE && !s.over && q.serve < 1.5f; if (!open && q.pink <= 0) return; q.pink = lim(q.pink + (open ? d / .09f : -d / .3f), 0, 1); tm_newcar_clip(ctx, s.veh, 227, q.pink); }      /* his shutters */
bool dkt_shows(const Special& s) { return !dkt_of(s).away; }      /* the head on his roof: not while it is away */
/* He has been drawn: the head and its hair go where they belong now. */
void dkt_drawn(Game& f, Special& s)
{
    Dkt& q = dkt_of(s); const uint32_t v = s.veh, slot = slot_of(s); if (!alive(v)) { for (int i = 0; i < 6; i++) if (q.hot[i] > 0) dkt_fire_ends(f, dkt_fire(slot, i)), q.hot[i] = 0; return; }
    q.is = dkt_pose(f, s, q); if (q.away) { dkt_thing_at(q.obj, q.is); dkt_sized(q.obj, dkt_big(q)); wv(dkt_point(slot), q.is.p, 1); }
    for (auto& b : s_dkt_bombs) if (b.of == v && b.shows > 0) { const Pose p = dkt_bomb_pose(b, dkt_laughs_at(b)); dkt_thing_at(b.obj, p); wv(dkt_bomb((int)(&b - s_dkt_bombs)) + 0x10, p.p, 1); }      /* the small ones beside him, too */ dkt_hair(f, s, q);
}
void dkt_on(Game& f, float d)
{
    s_dkt_six = 0; for (uint32_t i = 0; i < (uint32_t)SLOTS; i++) { Dkt& q = s_dkt[i]; if (!q.v) continue; const Special* s = find(q.v); for (auto& r : q.ring) { r.show = lim(r.show + (r.want ? d / .16f : -d / .12f), 0, 1); r.want = false; } q.warm = lim(q.warm + d / .15f, 0, 1); if (!s || !alive(q.v)) for (int k = 0; k < 6; k++) if (q.hot[k] > 0) dkt_fire_ends(f, dkt_fire(i, k)), q.hot[k] = 0; }
    for (auto& r : s_dkt_rings) if (r.on && (r.age += d) > 1.6f) r.on = false; bool any = false; for (const auto& b : s_dkt_bombs) any |= b.of != 0; if (!any) { s_dkt_left = 0; return; }
    s_dkt_left = std::fmin(s_dkt_left + d, .1f); for (; s_dkt_left >= DKT_STEP; s_dkt_left -= DKT_STEP) for (auto& b : s_dkt_bombs) if (b.of) dkt_bomb_step(f, b, DKT_STEP);
    for (auto& b : s_dkt_bombs) if (b.of) {
        dkt_bomb_near(f, b); const int i = (int)(&b - s_dkt_bombs); const V3 at = b.was + (b.at - b.was) * lim(s_dkt_left / DKT_STEP, 0, 1); if (b.shows <= 0) { dkt_thing_at(b.obj, dkt_bomb_pose(b, at)); wv(dkt_bomb(i) + 0x10, at, 1); if (b.age > .1f && !b.smoked) b.smoked = true, dkt_bomb_smokes(f, b, i); dkt_bomb_looks(f, b, at); } dkt_sized(b.obj, dkt_bomb_size(b));
        if (b.wants >= 0) { const Special* s = find(b.of); const bool told = s && alive(b.of) && s->st >= DKT_SERVE && s->st <= DKT_FACE && !s->over; if (own(b.of) ? !told : b.wants > (told ? .5f : .3f)) { const uint32_t v = b.on && alive(b.on) ? b.on : 0; dkt_bursts(f, b.of, b.no, b.at, v); } } }      /* he is dead, or his word is lost */
}
void dkt_frame() { static int after; if (s_nhits && !minion_here()) after = 14; if (after > 0) { after--; if (!minion_here()) show_minions(); } }      /* the bursts are drawn by the renderer's pass of Minion's riders */
void dkt_draw(rsx_five& o)
{
    /* The fires of rsx_five.h (kind 1 and 2: red fire with black smoke, 3: pink). A column that shoots up and is torn to pieces, a ring that runs out over the road; the third blow and the last bomb of a salvo are the largest. Seen on the bench by day and by night from 12 to 130 ft. */
    for (const auto& r : s_dkt_rings) if (r.on && !r.air) if (rsx_ring* p = more(o.ring, o.rings)) { const float x = r.age; a3(p->at, r.at); a3(p->up, r.up); p->radius = (4 + (r.pink ? 17 : 23) * (1 - std::exp(-4.5f * x))) * (.5f + .5f * r.how); p->kind = r.pink ? 3 : 1; p->width = r.pink ? 4.f : r.great ? 6.f : 4.5f; p->high = r.pink ? r.great ? 8.f : 6.f : r.great ? 11.f : 7.5f; p->strength = lim(1.1f - x / 1.3f, 0, 1); p->age = x; p->rgb[0] = 1; p->rgb[1] = r.pink ? .2f : .42f; p->rgb[2] = r.pink ? .55f : .1f; p->seed = r.seed; }
    for (int pink = 0; pink < 2; pink++) for (const auto& r : s_dkt_rings) if (r.on && r.pink == (pink != 0) && (!pink || o.columns < RSX_FIVE_COLUMNS - 4)) {      /* the head's first: there are 16 for everybody */
        const float x = r.age, lasts = r.pink ? r.great ? 1.1f : .85f : r.great ? 1.45f : 1.f; if (x >= lasts) continue; rsx_column* p = more(o.column, o.columns); if (!p) break; a3(p->at, r.at); if (r.air) p->at[2] -= 3; p->kind = r.pink ? 3 : 2; p->age = x; p->seed = r.seed;
        p->radius = (r.pink ? r.great ? 9.5f : 6.5f : r.great ? 14.5f : 9.f) * (.55f + .45f * (1 - std::exp(-14 * x))); p->high = (r.pink ? r.great ? 64.f : 44.f : r.great ? 105.f : 62.f) * (1 - std::exp(-10 * x)); p->strength = lim(1.25f * (1 - x / lasts), 0, 1); p->rgb[0] = 2.6f; p->rgb[1] = r.pink ? .5f : 1.05f; p->rgb[2] = r.pink ? 1.45f : .28f; }
    /* The ring: before the shot only in his driver's part of the screen, from the shot until the last one is down everybody sees it, hot: get out of there. Its own fire on the road (kind 5), nothing stands over it. */
    const auto ring = [&](V3 at, V3 up_, float show, float in, int one, uint32_t seed) { if (show <= 0) return; if (rsx_ring* p = more(o.ring, o.rings)) { a3(p->at, at); a3(p->up, up_); p->kind = 5; p->radius = DKT_RING - 2.5f * smooth(in); p->high = in; p->width = 10; p->strength = smooth(show); p->rgb[0] = 1; p->rgb[1] = .1f; p->rgb[2] = .5f; p->seed = seed | 1u; p->one = one; } };
    for (const auto& q : s_dkt) if (q.v) {
        const Special* s = find(q.v); if (!s) continue; const uint32_t seed = q.v; for (const auto& r : q.ring) ring(r.at, r.up, r.show, r.in, 1 + q.view, seed);
        if ((s->st == DKT_SERVE || s->st == DKT_FACE) && !s->over) { const float end = (q.rear ? DKT_DOWN[1] : DKT_DOWN[0] + q.far_ / 350) + 4 * DKT_ROLL[q.rear]; ring(q.mid, q.rise, lim((end + .35f - q.serve) / .35f, 0, 1), q.warm, 0, seed); } }
    int lying = 0; for (const auto& b : s_dkt_bombs) if (b.of && b.lies >= 0 && b.blinked >= 0 && lying < 10) { const float x = dkt_blink(b); if (x > .75f) continue; if (rsx_ring* p = more(o.ring, o.rings)) { lying++; a3(p->at, b.at - b.up * (DKT_BALL * .8f)); a3(p->up, b.up); p->kind = 3; p->radius = 3 + (DKT_FACE_EDGE - 3) * (1 - std::exp(-5 * x)); p->width = 1.5f; p->high = 1.8f; p->strength = lim(1.2f - x / .7f, 0, 1); p->age = x; p->rgb[0] = 1; p->rgb[1] = .1f; p->rgb[2] = .4f; p->seed = b.seed | 1u; } }      /* the nose blinks, and with it a pink ring as wide as its blast */
    for (const auto& q : s_dkt) if (q.v && q.away && q.leg == DKT_DIVES && q.ground) if (rsx_ring* p = more(o.ring, o.rings)) { const float x = lim(q.at / DKT_DIVE, 0, 1); a3(p->at, q.spot); a3(p->up, q.up); p->radius = DKT_EDGE - 7 * x; p->width = 1.6f; p->high = .4f; p->strength = .5f + .5f * x; p->age = q.at; p->rgb[0] = 1; p->rgb[1] = .1f; p->rgb[2] = .04f; p->seed = q.seed | 1u; }      /* the light on the road where it comes down */
}
void dkt_gone(Game& f, uint32_t v)
{
    for (uint32_t i = 0; i < (uint32_t)SLOTS; i++) if (Dkt& q = s_dkt[i]; q.v == v) { dkt_thing_ends(f, q.obj); for (int k = 0; k < 6; k++) dkt_fire_ends(f, dkt_fire(i, k)); hush(f, dkt_point(i)); q = Dkt{}; } for (auto& b : s_dkt_bombs) if (b.of == v) dkt_bomb_ends(f, b); else if (b.on == v) b.on = 0;
}
void dkt_prepare() { rsx_live_draw_five_prepare(); rsx_live_draw_riders_prepare(); rsx_live_draw_quakes_prepare(); }
/* The computer driver: is there use in it now? next: 0 the main one, 1 the alternate one, 2 to the rear. */
bool dkt_worth(Game&, const Special&, const Man&, const Sight& o, int next, float& hold)
{ hold = 0; if (!next) return o.l > 25 && o.l < 245 && o.c > .55f && std::fabs(o.r.z) < 45; if (next == 1) return o.l > 18 && o.l < 125 && o.c > .9f && std::fabs(o.r.z) < 12; return o.l > 14 && o.l < 70 && o.c < -.85f && o.pace > 20 && std::fabs(o.r.z) < 10; }
constexpr Kind DKT_KIND = {
    .says = "Dark Tooth", .ready = DKT_READY, .reach = 260, .has = dkt_has, .enter = dkt_enter, .tick = dkt_tick, .input = dkt_input, .aim = dkt_aim, .word = dkt_word, .may = dkt_may, .placed = dkt_placed, .runs_on = dkt_runs_on,
    .off = dkt_off, .follows = 1, .look = dkt_look, .late = dkt_late, .shows = dkt_shows, .free_shot = 3, .drawn = dkt_drawn,
    .on = dkt_on, .frame = dkt_frame, .draw = dkt_draw, .gone = dkt_gone, .prepare = dkt_prepare,
    .worth = dkt_worth, .rear = true };      /* the times and distances of the computer drivers are Minion's (the defaults) */

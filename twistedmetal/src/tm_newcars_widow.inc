// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- White Widow (part of tm_newcars_special.cpp) ---- our notes section 7
 *   Widowmaker   her eight eyes light, the turret swings round; a strand of silk hits the first enemy (10), its other end the next one within 130 ft of him (10). It creaks and goes tight for a second, then both are torn together
 *                and crash head on (35 each). Nobody else there: the other end sits in the road beside him, and he is snapped back into it.
 *   Brood        (alternate) an egg in a high bow, to the rear one that drops behind her; out of it 24 spiders that run to the nearest car, climb it, spin it in and gnaw for six seconds; then they burst, all at once:
 *                half of the 45 points is in that last blow, for as many of them as he has not shaken off.
 * WHO DECIDES. The PC of her driver: whom the strand hits, who the second one is or where it sits in the road, that it holds, tears or snaps; where the egg lands and whom the spiders have reached. All else every PC works out by its own clock
 * from the message on. The PC of a victim takes his points. Whoever is torn along is moved on every PC (a copy that only hears of it jerks), the pull before that only where he is driven.
 * WHICH WORD. SHOT, HIT: the first one. TIED: the second one, and in the three words of the place who the first one is; or 0, and the place is where the end sits in the road. SNAP: 1 they are torn together, 0 the strand has torn; its place: first,
 * second. EGG: at whom it is thrown (0: nobody, WWD_REAR: it drops behind her); its place: where it would land, from there it goes after him in the air on every PC. BROOD: whom they have. So each message can be the first one a PC gets to hear.
 * Once it has snapped nobody gets away any more: the crash comes when they meet, or when the time is up, on every PC once. Until then: turbo away from the other for .8 s tears it (it cannot snap while he does that), a wall between them cuts it,
 * a shield lets go. What is torn or bursts, the shreds and the spiders on a car, live in arrays of their own and longer than her use of it. By time, never by picture. */
constexpr bool WWD_READY = true;      /* true when it can be played; to try unfinished: TM_NEWCAR_READY=1 for every program of the test */
constexpr const char *WWD_MAIN = "Widowmaker", *WWD_ALT = "Brood";
enum { WWD_SHOT = 0x17, WWD_TIED = 0x18, WWD_SNAP = 0x19, WWD_EGG = 0x1A, WWD_BROOD = 0x1B, WWD_HIT = 0x1C };
/* ---- her body: the only place with numbers of her model (feet in her own space, from a tool of ours by 3.15 x (y, -(x + .3105), z) - 3.5 high) ---- */
constexpr V3 WWD_RING{ 0, -3.58f, 2.02f } /* the turret turns about it */, WWD_PIN{ 0, -1.69f, 2.96f } /* the gun's */, WWD_MUZZLE{ 0, 4.1f, 2.96f }, WWD_HATCH{ 0, -8.64f, -0.02f } /* behind, over the fans */, WWD_NOSE{ 0, 6.24f, 0.22f };
constexpr V3 WWD_EYE[8] = { { -0.91f, 3.89f, -0.69f }, { 0.91f, 3.89f, -0.69f }, { -1.28f, 3.3f, -0.5f }, { 1.28f, 3.3f, -0.5f }, { -0.64f, 2.98f, -0.14f }, { 0.64f, 2.98f, -0.14f }, { -1.38f, 2.58f, -0.25f }, { 1.38f, 2.58f, -0.25f } };      /* the glass of each, in the order in which they light */
constexpr float WWD_LOW = -8, WWD_HIGH = 40;      /* degrees. Clip 24: the turret, place 0..1 = -180..180 (+ = left); 227: the gun, LOW..HIGH up; 228: its recoil, 0..1 */
/* ---- the numbers ---- */
constexpr float WWD_FAR = 220, WWD_CONE = .3f, WWD_LEAVES = .38f, WWD_HITS = .45f /* after the button */, WWD_TIES = .4f /* after the hit */, WWD_FLINGS = .1f, WWD_SNAPS = 1.05f /* after it was tied */, WWD_NEAR = 130 /* from the first to the second */,
                WWD_ANCHOR = 56, WWD_DMG[2] = { 10, 35 }, WWD_FAST = 85, WWD_HEAVY = 45, WWD_JERK = 1100 /* feet a second in a second */, WWD_FLEE = .8f, WWD_LONG = 300 /* so far it goes */, WWD_TUG[2] = { 1.7f, 2.1f } /* seconds at most: to the other car, to the road */,
                WWD_OUT[2] = { 38, 46 }, WWD_UP[2] = { 42, 60 } /* how the crash throws them: two cars, one that hits the road */, WWD_SHREDS = 3, WWD_FLIES = 1.1f /* the silk of the crash */, WWD_LASHES = 1.1f /* a torn strand */, WWD_TAIL = .5f /* seconds of his way: so long is the silk behind one who is torn along */;
constexpr int WWD_USES = 8;      /* so many strands, and so many broods, at the same time: 18 cars */
/* how long the egg flies */ constexpr float wwd_flies(float l) { const float t = .4f + l / 210; return t < .65f ? .65f : t > 1.35f ? 1.35f : t; }
constexpr uint32_t WWD_REAR = 0xFFF; constexpr float WWD_HOMES = 80 /* feet a second that the egg goes after him while it flies */, WWD_LOBS = .4f, WWD_EGG_FAR = 160, WWD_EGG_AHEAD = 105, WWD_LIES = .5f, WWD_TWITCHES = .15f /* so long it lies there at least */, WWD_RUNS = 4, WWD_RUN = 75, WWD_SEEK = 45, WWD_CLIMB = 1.1f, WWD_GNAW = 6 /* seconds on him */, WWD_BITE = 2 /* all 24, every half second */, WWD_BURST = WWD_BITE * (1.5f / WWD_CLIMB + 10) /* the last blow of all 24: as much as all the bites before it */, WWD_BLOWS = 1.2f /* seconds that it is to be seen */, WWD_HOP = 40;
/* Silk in the air, bits of thread, the light in one of her eyes: rows of the program's particle tables that nobody uses (81 to 83: wishes_ground.md); 7F24C000..7F24C3FF: the eight lights of each of her, words as in HAND. */
constexpr uint32_t WWD_SILK = 0x81, WWD_THREADS = 0x82, WWD_GLINT = 0x83, WWD_MEM = 0x7F24C000u; static_assert(SLOTS * 32 <= 0x400);
constexpr uint32_t WWD_POINTS = WWD_MEM + 0x600u;      /* ..7F24C6FF: a place for each strand and each brood, their noises follow it (+400..51F: the arms, 18 cars) */ static_assert(2 * WWD_USES * 0x10 <= 0x100);
constexpr Look WWD_LOOKS[] = {
    { WWD_SILK,    0x51, 2, {  9, 20 }, 6,    { 0, 360 }, { .06f, .42f }, .3f, { .2f, 1.4f }, { 1.1f, 2.4f },  .05f, .06f, .002f, 30, { 0xD8D6D000, 0xD8D6D0A8, 0xD4D2CC96, 0xD0CEC87A, 0xCCCAC45C, 0xC8C6C03E, 0xC4C2BC20, 0xC0BEB800 } },
    { WWD_THREADS, 0x8E, 2, { 12, 34 }, 12,   { 0, 360 }, { .25f, 1.3f }, .3f, { .3f, 2 },    { .05f, .11f },  -1, -1, -1,           90, { 0xF0EEE8FF, 0xE8E6E0F8, 0xE0DED8E8, 0xD8D6D0D0, 0xD0CEC8B0, 0xC8C6C088, 0xC0BEB858, 0xB8B6B020 } },
    { WWD_GLINT,   0x0D, 0, {  3,  4 }, .8f,  { 0,   0 }, { 0, 0 },       1,   { 0, .02f },   { .75f, 1 },     -1, .01f, -1,         255, { 0xF4F8FFFF, 0xE8F2FFFF, 0xDCECFFFF, 0xD0E6FFFF, 0xC4E0FFE0, 0xB8DAFFB0, 0xACD4FF70, 0xA0CEFF20 } } };
void look_row(const Look& k);
void wwd_looks() { constexpr uint32_t mark = 0xF7CD78u + 0x58u * WWD_GLINT + 8; if (rf(mark) == WWD_LOOKS[2].life[0] && rf(mark + 8) == WWD_LOOKS[2].rate) return; for (const Look& k : WWD_LOOKS) look_row(k); }
constexpr uint32_t WWD_WINCH = 0x1928224u /* heli_mag_raise */, WWD_TEARS = 0x19281D4u /* heli_mag_detach */, WWD_GRABS = 0x19281ACu /* heli_mag_attach */;

struct Wwd { uint32_t v; int said, lit /* of her eyes */; float yaw, turns, up, kick, look, alone; uint32_t prey; float seen, aside, roof; /* the driver's view: how long it has been turned, how far, the ceiling over her */ float watch, swing, room, close, nigh, looks; bool sees; /* the one who is torn into the road: 0..1 it is with him, radians to the right, so far it may turn before a wall is in the way, so much of its distance is free there, the distance now, until it looks again; is he to be seen at all */ } s_wwd[SLOTS];
struct WwdTug { bool going, hopped, halt; V3 drive; float look, stuck, since, dust; V3 path[20]; float when[20]; int n; /* where he was, the newest first: the silk behind him */ };      /* how one of them is torn along */
struct WwdWeb {      /* one strand, from her button until its last shreds have gone */
    bool on, road /* its other end sits in the road */; uint32_t of, seed, who[2] /* handles */, car[2] /* their cars in this frame, 0: none */; bool had[2] /* the points of the strand */; int eyes;
    float t, hit, tied, snap, boom, tear; V3 at /* the end in the road, or where the second one was */, from, to, c; float length, wall, look, flee[2]; WwdTug tug[2]; uint32_t loop, next; bool low /* the crash is on the road */; V3 foot, up_, hit_at /* where the snap found them */[2]; } s_wwd_webs[WWD_USES];      /* seconds since: the button, .. ; below 0: not yet */
struct WwdShred { uint32_t v, seed; float left, all; } s_wwd_shreds[2 * WWD_USES];
struct WwdEgg { bool on, rear; int beats; uint32_t of, seed, prey, him; int phase /* 0 it waits and flies, 1 lies, 2 they run, 3 on him, 4 the last ones burst */; float t, fly, high, since, left, tick, seek, air, floor, spark, had, sit; bool jumped, blow /* they burst all at once */, low; V3 from, at, now_, up_, run, box[4] /* of him, as it was last: middle, side, front, half */, foot; int fell; uint32_t loop; } s_wwd_eggs[WWD_USES];

Wwd& wwd_at(uint32_t v, uint32_t slot) { Wwd& q = s_wwd[slot]; if (q.v != v) { q = Wwd{}; q.v = v; q.kick = 9; } return q; }
Wwd& wwd_of(const Special& s) { return wwd_at(s.veh, slot_of(s)); }
bool wwd_strand(int st) { return st == WWD_SHOT || st == WWD_HIT || st == WWD_TIED || st == WWD_SNAP; }
bool wwd_has(int st) { return st >= WWD_SHOT && st <= WWD_HIT; }
bool wwd_placed(int st) { return st == WWD_TIED || st == WWD_SNAP || st == WWD_EGG; }
bool wwd_runs_on(int was, int st) { return (wwd_strand(was) && wwd_strand(st)) || (was == WWD_EGG && st == WWD_BROOD); }
uint32_t wwd_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(WIDOW, wwd_of(s).said) : 0; }
void wwd_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) wwd_of(*s).said = what; five_words(WIDOW, WWD_MAIN, WWD_ALT); hurt(f, from, v, T_WIND, points, at); }
bool wwd_turbo(uint32_t v) { return rf(v + 0xAA38u) > .1f && (rf(v + 0x4D70u) > 0 || !own(v)); }      /* the button, as every PC has it, and something in the tank. (+3E3C is a byte for something else: above 0 all the time in some cars) */
void wwd_silk(Game& f, V3 p, float k) { puff(f, WWD_SILK, p, k); puff(f, WWD_THREADS, p, k); }
void wwd_eye(Game& f, uint32_t v, uint32_t slot, int i, bool on)
{
    const uint32_t d = WWD_MEM + 32 * slot + 4 * (uint32_t)i, m = body(v) + 0x10; if (rd(d)) f.go(0x694390u, { d, 0 }); wr(d, 0); if (!on) return; const uint32_t p = f.local(0x100); wv(p, WWD_EYE[i]);
    if (const uint32_t e = f.go(0x691BE8u, { m + 0x30, m, WWD_GLINT, 0, p, 0, 0 }, { 1.f })) { wr(e + 0x15DCu, rd(e + 0x15DCu) & 0x7FFFFFFFu); wr(d, e); f.go(0x6918D0u, { d }); }
}
void wwd_shut(Game& f, uint32_t v, uint32_t slot) { Wwd& q = s_wwd[slot]; for (; q.lit > 0; q.lit--) wwd_eye(f, v, slot, q.lit - 1, false); }
bool wwd_shield(uint32_t v) { return rf(v + V_SHIELD) > 0; }
WwdWeb* wwd_web(uint32_t v) { WwdWeb* k = nullptr; for (auto& w : s_wwd_webs) if (w.on && w.of == v && w.boom < 0 && w.tear < 0 && (!k || w.t < k->t)) k = &w; return k; }
WwdEgg* wwd_egg(uint32_t v) { WwdEgg* k = nullptr; for (auto& e : s_wwd_eggs) if (e.on && e.of == v && (!k || e.t < k->t)) k = &e; return k; }
uint32_t wwd_point(const WwdWeb& w) { return WWD_POINTS + 0x10u * (uint32_t)(&w - s_wwd_webs); }
uint32_t wwd_point(const WwdEgg& e) { return WWD_POINTS + 0x10u * (uint32_t)(WWD_USES + (&e - s_wwd_eggs)); }

/* ---- places ---- */
V3 wwd_gun(uint32_t v, V3 p)      /* a point of the gun -> the world, as the turret stands now */
{
    const Special* s = find(v); const Wwd q = s ? wwd_of(*s) : Wwd{}; p = about_x(p, WWD_PIN, q.up) - WWD_RING; const float a = q.yaw * .0174533f, c = std::cos(a), n = std::sin(a);
    return out_there(v, V3{ c * p.x - n * p.y, n * p.x + c * p.y, p.z } + WWD_RING);
}
V3 wwd_muzzle(uint32_t v) { return wwd_gun(v, WWD_MUZZLE); }
V3 wwd_mid(uint32_t v) { const Hull h = hull(v); return out_there(v, h.mid); }
V3 wwd_grab(uint32_t v, V3 to)      /* where the strand sits on him: on the side that looks there, half way up */
{ const V3 m = wwd_mid(v), w = unit(flat(to - m)); return m + w * (half_of(v, w) * .92f) + up(v) * .5f; }
V3 wwd_end(const WwdWeb& w, V3 to) { return !w.road && w.car[1] ? wwd_grab(w.car[1], to) : w.at + V3{ 0, 0, .2f }; }
V3 wwd_apart(const WwdWeb& w) { return !w.road && w.car[1] ? place(w.car[1]) : w.at; }
bool wwd_open(Game& f, V3 a, V3 b)      /* a parked car, a post, a crest does not count as a wall: one of three heights is enough, and cars are looked through */
{ for (float h : { 1.f, 4.f, 8.f }) if (free_line(f, a + V3{ 0, 0, h }, b + V3{ 0, 0, h }) || object(f, vm_read16(f.local(0) + 0x2Au))) return true; return false; }
bool wwd_way(Game& f, V3 a, V3 b)      /* ground to be torn over all the way from one to the other: no pit, no edge */
{
    V3 d = flat(b - a); const float l = len(d); d = unit(d); Ground g; if (!ground(f, a, 40, g)) return false; float z = g.z;
    for (float at = 10; at < l; at += 10) { V3 q = a + d * at; q.z = z; if (!ground(f, q, 24, g) || g.moves || z - g.z > 14 || deadly(f, V3{ q.x, q.y, g.z + 2 })) return false; z = g.z; }
    return true;
}
bool wwd_can(Game& f, uint32_t v) { return !wwd_shield(v) && !hangs(v) && !in_her_eye(v) && rd(v + V_TYPE) != 922 /* the second boss: nothing of the program pulls him either */; (void)f; }
uint32_t wwd_second(Game& f, uint32_t me, uint32_t one)      /* the enemy nearest to the first one */
{
    struct { uint32_t v; float l; } c[19]; int n = 0; const V3 p = place(one);
    each_car([&](uint32_t v) { if (v == one || !enemy(me, v)) return; const float l = len(place(v) - p); if (l > WWD_NEAR) return; int i = n++; for (; i > 0 && c[i - 1].l > l; i--) c[i] = c[i - 1]; c[i] = { v, l }; });
    for (int i = 0; i < n; i++) if (wwd_can(f, c[i].v) && wwd_open(f, p, place(c[i].v)) && wwd_way(f, p, place(c[i].v))) return c[i].v;
    return 0;
}
V3 wwd_anchor(Game& f, uint32_t v)      /* nobody is near him: a place in the road beside him, before a wall if one stands there */
{
    const V3 p = place(v), go = flat(speed(v)), y = len(go) > 12 ? unit(go) : unit(flat(front(v))), x{ y.y, -y.x, 0 }; const float s = chance() < .5f ? -1.f : 1.f; V3 best = p; float most = -1;
    const V3 way[6] = { x * s, x * -s, unit(x * s - y), unit(x * -s - y), y * -1, y }; for (int i = 0; i < 6; i++) { const V3 q = skull_rest(f, p, way[i], WWD_ANCHOR); const float l = len(flat(q - p)) - 5.f * (float)(i / 2); if (l > most) most = l, best = q; if (most > 40) break; }
    return best;
}

/* ---- the strand ---- */
void wwd_shred(uint32_t v, float secs, uint32_t seed) { if (!v) return; WwdShred* k = &s_wwd_shreds[0]; for (auto& q : s_wwd_shreds) if (q.v == v) { k = &q; break; } else if (q.left < k->left) k = &q; *k = { v, seed, secs, secs }; }
void wwd_hush(Game& f, WwdWeb& w) { hush(f, wwd_point(w)); w.loop = 0; }
WwdWeb& wwd_new(Game& f, Special& s)
{
    const auto old = [](const WwdWeb& w) { return w.t + (w.boom >= 0 || w.tear >= 0 ? 100.f : 0.f); }; WwdWeb* k = &s_wwd_webs[0]; for (auto& w : s_wwd_webs) if (!w.on) { k = &w; break; } else if (old(w) > old(*k)) k = &w;
    static uint32_t count; WwdWeb& w = *k; if (w.on) wwd_hush(f, w); w = WwdWeb{}; w.on = true; w.of = s.veh; w.seed = (++count * 2654435761u + player(s.veh)) | 1u; w.hit = w.tied = w.snap = w.boom = w.tear = -1; w.to = place(s.veh) + front(s.veh) * 60; return w;
}
void wwd_tear(Game& f, WwdWeb& w, const char* why)      /* it is over without a crash */
{
    if (w.tear >= 0 || w.boom >= 0) return; w.tear = 0; const V3 m = wwd_muzzle(w.of), a = w.hit < 0 ? m : w.car[0] ? wwd_grab(w.car[0], w.tied < 0 ? m : wwd_apart(w)) : w.from, b = w.hit < 0 ? w.to : w.tied < 0 ? m : wwd_end(w, a); w.from = a; w.to = b; w.c = (a + b) * .5f;      /* a miss falls down, too */
    wwd_hush(f, w); if (w.hit >= 0) { bang(f, w.of, WWD_TEARS, w.c, .9f, .6f); for (uint32_t v : w.car) if (v) { wwd_shred(v, 1.2f, w.seed); wwd_silk(f, wwd_mid(v), .7f); } bang(f, w.of, storm_sound(CLASHES), w.c, .7f, .8f); puff(f, 0x15, w.c, 1.3f); for (float x : { .25f, .5f, .75f }) wwd_silk(f, a + (b - a) * x, 1.1f); }
    tell("the strand of player %u ends after %.2f s: %s", player(w.of), w.t, why);
}
void wwd_strikes(Game& f, WwdWeb& w, int i)      /* it hits him: once */
{
    const uint32_t v = w.car[i]; if (w.had[i] || !v) return; w.had[i] = true; const V3 p = wwd_grab(v, i ? place(w.car[0] ? w.car[0] : w.of) : place(w.of));
    wwd_hurt(f, w.of, v, 0, WWD_DMG[0], p); if (wwd_shield(v)) return; rumble(f, v); shake(f, v, .5f); if (!hangs(v)) shove(f, v, speed(v) + unit(flat(place(w.of) - place(v))) * (i ? 0.f : 6.f) + V3{ 0, 0, 3 }, turning(v) + V3{ 0, 0, i ? -.6f : .6f });
    bang(f, w.of, WWD_GRABS, p, 1.1f, .4f); bang(f, w.of, storm_sound(CLASHES), p, .8f, -.3f); wwd_silk(f, p, 1);
    tell("the strand of player %u has player %u as the %s one, %.0f ft from her", player(w.of), player(v), i ? "second" : "first", len(place(v) - place(w.of)));
}
void wwd_thrown(uint32_t v) { for (auto& e : s_wwd_eggs) if (e.on && e.phase == 3 && e.him == v) e.jumped = true, e.floor = 0; }      /* a blow that lifts him is no jump of his: no spider falls off him */
V3 wwd_throw(Game& f, uint32_t from, uint32_t v, float most)      /* where to and how fast: only as far as the ground goes on. On a bridge or a ledge along it, or straight up */
{
    const V3 p = place(v); const auto room = [&](V3 d) { return len(flat(skull_rest(f, p, d, 90) - p)); }; V3 best = throw_way(f, from, v); float l = room(best);
    if (l < 60) { const V3 a = best; for (int i = 1; i < 16; i++) { const float w = .3927f * (float)((i + 1) / 2) * (i & 1 ? 1.f : -1.f), c = std::cos(w), n = std::sin(w); const V3 d{ a.x * c - a.y * n, a.x * n + a.y * c, 0 }; if (const float k = room(d); k > l + 5) l = k, best = d; if (l > 80) break; } }
    return best * std::fmin(most, .6f * std::fmax(l - 8, 0.f));
}
void wwd_crash(Game& f, WwdWeb& w)      /* once, on every PC */
{
    w.boom = 0; wwd_hush(f, w); const uint32_t a = w.car[0], b = w.road ? 0 : w.car[1]; const V3 pa = a ? wwd_mid(a) : w.at, pb = b ? wwd_mid(b) : w.road ? w.at + V3{ 0, 0, 1.5f } : pa; w.c = a && b ? (pa + pb) * .5f : a ? pa + (pb - pa) * lim(6 / (len(pb - pa) + .1f), 0, 1) : pb;
    for (int i = 0; i < 2; i++) if (const uint32_t v = i ? b : a) {
        wwd_strikes(f, w, i); if (!alive(v)) continue; wwd_hurt(f, w.of, v, 0, WWD_DMG[1], w.c); rumble(f, v); jolt(f, v, 1.2f); if (wwd_shield(v)) continue; wwd_shred(v, WWD_SHREDS, w.seed + (uint32_t)i); if (hangs(v) || rd(v + V_TYPE) == 922 || !on_wheels(v)) continue;
        const float k = too_heavy(v) ? .45f : 1.f, UP = WWD_UP[w.road]; const V3 go = wwd_throw(f, i ? a ? a : w.of : b ? b : w.of, v, WWD_OUT[w.road]), out = unit(go); wwd_thrown(v);
        speeds(f, v, (go + V3{ 0, 0, UP }) * k, rd(v + V_TYPE) == 909 ? V3{} : V3{ 1.3f * out.y, -1.3f * out.x, i ? -5.5f : 5.5f } * k); tell("the crash throws player %u with %.0f %.0f ft/s", player(v), go.x * k, go.y * k); }
    Ground g; const bool low = ground(f, w.c, w.road ? 16 : 9, g), one = w.road; const V3 c = w.c; near_jolt(f, c, one ? 1.6f : 1.4f, 160) /* (tm_newcars_thumper.inc) */; shake(f, w.of, .45f); rumble(f, w.of); w.low = low; if (low) { w.foot = { c.x, c.y, g.z }; hill_at(f, w.foot, 6, w.up_); quake(f, w.foot, w.up_, unit(flat(pa - pb)), one ? 1.f : .75f, w.seed); }
    for (const auto& n : { std::pair<uint32_t, V3>{ WWD_TEARS, { 1.4f, -.2f, 0 } }, { CAR_HARD, { 1.5f, -.3f, 0 } }, { CRUNCH, { 1.2f, .1f, 0 } }, { storm_sound(CLASHES), { 1.2f, .5f, 0 } }, { A_THUMP, { one ? 1.6f : 1.1f, one ? -.8f : .1f, 0 } }, { A_SLAB, { one ? 1.7f : .9f, -.7f, 0 } } }) bang(f, w.of, n.first, c, n.second.x, n.second.y);
    puff(f, 0x12, c, one ? 2.8f : 2.2f); puff(f, 0x14, c, one ? 2.6f : 2); puff(f, 0x8E, c, 3.5f); puff(f, 0x15, c, 2.6f); wwd_silk(f, c, 4); wwd_silk(f, c + V3{ 0, 0, 4 }, 3); puff(f, 0x2A, c, 2); if (low) { const V3 p = w.foot + V3{ 0, 0, .5f }; puff(f, 0x7A, p, one ? 1.6f : 1.1f); puff(f, 0x53, p, one ? 1.4f : .8f); if (one) puff(f, 0x5D, p, 1.1f); }
    tell("snap: the strand of player %u brings %s together after %.2f s", player(w.of), b ? "two cars" : "him and the road", w.snap);
}
const WwdWeb* wwd_tears_at(uint32_t v) { const WwdWeb* k = nullptr; for (const auto& w : s_wwd_webs) if (w.on && w.snap >= 0 && w.boom < 0 && w.tear < 0 && (w.car[0] == v || (!w.road && w.car[1] == v)) && (!k || player(w.of) < player(k->of))) k = &w; return k; }      /* two of them have him: the lower player number */
void wwd_pull(Game& f, WwdWeb& w, int i, V3 way, float l, float d)      /* before the physics of this frame */
{
    const uint32_t v = w.car[i]; WwdTug& q = w.tug[i]; if (!v || wwd_shield(v) || hangs(v) || rd(v + V_TYPE) == 922 || wwd_tears_at(v) != &w) return;
    if (own(v)) if (const uint32_t pad = rd(v + V_PAD)) { wf(pad + 0x5C, 0); wf(pad + 0x60, 0); wf(pad + 0x68, 0); }
    const V3 p = place(v), u = speed(v), o = turning(v), x = front(v), z = up(v); const bool flies = copter(v), truck = rd(v + V_TYPE) == 909; const float most = too_heavy(v) ? WWD_HEAVY : WWD_FAST; q.since += d;
    if (!q.going) { q.going = true; q.drive = flat(u); }
    if ((q.look -= d) <= 0) { q.look = .04f; Ground g; const V3 e = p + way * lim(most * .15f + 9, 0, l); q.halt = !ground(f, e, 45, g) || deadly(f, V3{ e.x, e.y, g.z + 2 }); }      /* nobody is torn over an edge */
    if (q.since > .15f && dot(u, way) < .3f * dot(q.drive, way)) q.stuck += d; else q.stuck = 0;
    const V3 dif = way * (q.halt ? 0.f : most) - q.drive; const float n = len(dif), can = WWD_JERK * d; q.drive = q.drive + dif * (n > can ? can / n : 1); V3 to = q.drive; to.z = u.z;
    if (flies) to.z = lim((wwd_apart(w).z + 4 - p.z) * 2, -14, 14); else if (!q.hopped && !q.halt) {      /* off the road: tyres would eat every push. The one that goes into the road is flung up first and comes down where the end sits; under a roof lower */
        q.hopped = true; float high = w.road ? lim(l * .9f, 14, 50) : lim(l * .4f, 14, 44); if (const float roof = roof_over(f, p); roof > 0) high = std::fmin(high, std::sqrt(256 * lim(roof - 9, .4f, 99))); to.z = std::fmax(u.z, high * (too_heavy(v) ? .4f : 1.f)); }
    if (w.road && !flies && q.since > .12f && l < 34) if (const float dive = (w.at.z + 3 - p.z) / std::fmax((l - 6) / most, .05f); dive < to.z) to.z = std::fmax(dive, -120.f);      /* nose first into the road, not over it */
    if ((q.dust -= d) <= 0) { q.dust = .09f; puff(f, 0x7A, p - V3{ 0, 0, 2.6f }, .5f); puff(f, WWD_SILK, p + V3{ 0, 0, 1 }, .7f); }      /* he can be followed with the eye */
    const float along = dot(x, way), across = x.x * way.y - x.y * way.x, turn = along >= 0 ? std::atan2(across, along) : std::atan2(-across, -along); const V3 level{ z.y, -z.x, 0 };      /* the end that is nearer to it goes first */
    speeds(f, v, to, truck ? o : V3{ o.x * (1 - lim(6 * d, 0, 1)), o.y * (1 - lim(6 * d, 0, 1)), lim(turn * 7, -7, 7) } + level * (20 * d));
}
void wwd_trail(WwdTug& q, V3 p, float t)      /* a place of his way every .03 s */
{
    if (q.n && t - q.when[0] < .03f) return; for (int i = std::min(q.n, 19); i > 0; i--) q.path[i] = q.path[i - 1], q.when[i] = q.when[i - 1]; q.path[0] = p; q.when[0] = t; q.n = std::min(q.n + 1, 20);
}
void wwd_tug(Game& f, WwdWeb& w, float d)
{
    if (!w.road && w.car[1]) w.at = place(w.car[1]) - V3{ 0, 0, 2.5f }; else w.road = true;      /* the second one is gone: to where he was */
    const uint32_t a = w.car[0], b = w.road ? 0 : w.car[1]; if (!a && !b) { wwd_tear(f, w, "there is nobody any more"); return; } if (a) wwd_trail(w.tug[0], wwd_mid(a), w.snap); if (b) wwd_trail(w.tug[1], wwd_mid(b), w.snap);
    const V3 pa = a ? place(a) : w.from, pb = b ? place(b) : w.at, r = flat(pb - pa); const float l = len(r); const V3 way = r * (1 / (l + .01f)); const float close = (a ? std::fmax(dot(speed(a), way), 0.f) : 0) - (b ? std::fmin(dot(speed(b), way), 0.f) : 0);
    const float gap = l - (a ? half_of(a, way) : 0) - (b ? half_of(b, way) : -4.f); const bool held_ = (!a || w.tug[0].stuck > .14f) && (!b || w.tug[1].stuck > .14f);
    if (gap < close * d + 1 || w.snap > WWD_TUG[w.road] || held_ || (a && wwd_shield(a) && !b)) { wwd_crash(f, w); return; }
    if (a) wwd_pull(f, w, 0, way, l, d); if (b) wwd_pull(f, w, 1, way * -1, l, d);
}
void wwd_holds(Game& f, WwdWeb& w, float d)      /* tied, not yet snapped: both feel it */
{
    const bool arrived = w.tied >= WWD_FLINGS; if (arrived && !w.had[1] && !w.road) wwd_strikes(f, w, 1); if (arrived && w.road && !w.had[1]) { w.had[1] = true; bang(f, w.of, CLANK, w.at, 1.2f, -.5f); bang(f, w.of, storm_sound(CLASHES), w.at, .8f, -.5f); quake(f, w.at, { 0, 0, 1 }, unit(flat(front(w.of))), .4f, w.seed); puff(f, 0x7A, w.at + V3{ 0, 0, .4f }, .7f); puff(f, 0x15, w.at + V3{ 0, 0, .8f }, 1.4f); wwd_silk(f, w.at + V3{ 0, 0, 1 }, 1.6f); }
    if (!arrived) return; const uint32_t a = w.car[0], b = w.road ? 0 : w.car[1]; if (!a) return; const V3 pb = wwd_apart(w), r = flat(pb - place(a)); const float l = len(r); if (w.length <= 0) w.length = std::fmax(l + 4, 45.f);
    for (int i = 0; i < 2; i++) if (const uint32_t v = i ? b : a) {
        const V3 way = r * ((i ? -1.f : 1.f) / (l + .01f)); const bool flees_ = wwd_turbo(v) && dot(unit(flat(front(v))), way) < -.5f; w.flee[i] = flees_ ? w.flee[i] + (bot(v) ? .5f : 1.f) * d /* a computer driver is on his turbo out of habit half the time: that is no escape */ : std::fmax(w.flee[i] - .5f * d, 0.f);
        if (hangs(v) || wwd_shield(v) || rd(v + V_TYPE) == 922) continue; const float out = -dot(flat(speed(v)), way), over = l - w.length, heavy = too_heavy(v) ? .8f : 1.f; float pull = 20 * d; if (over > 0 && out > 0) pull += std::fmin(out, (60 + 5 * over) * d);
        shove(f, v, speed(v) + way * (pull * heavy), turning(v)); }
    if ((w.look -= d) <= 0) { w.look = .1f; w.wall = wwd_open(f, place(a), pb + V3{ 0, 0, w.road ? 2.f : 0.f }) ? 0 : w.wall + .1f; }
}
void wwd_room(Game& f, const WwdWeb& w, float d);      /* the view of who drives her, below */
void wwd_webs(Game& f, float d)
{
    for (auto& w : s_wwd_webs) if (w.on) {
        w.t += d; for (int i = 0; i < 2; i++) { w.car[i] = w.who[i] ? object(f, w.who[i]) : 0; if (w.car[i] && !alive(w.car[i])) w.car[i] = 0; }
        if (w.tear >= 0) { if ((w.tear += d) > WWD_LASHES) w = WwdWeb{}; continue; } if (w.road && w.tied > WWD_SNAPS - .25f && w.boom < .3f) wwd_room(f, w, d); if (w.boom >= 0) { if ((w.boom += d) > WWD_FLIES) w = WwdWeb{}; continue; }
        if (w.t > 8 || (w.tied < 0 && w.hit > 2.5f)) { wwd_tear(f, w, "nobody has said how it goes on"); continue; }
        if (w.car[0]) w.from = place(w.car[0]); if (w.hit >= 0) w.hit += d; if (w.hit >= 0 && w.car[0]) wwd_strikes(f, w, 0);
        if (w.snap >= 0) { w.snap += d; w.tied += d; wwd_tug(f, w, d); } else if (w.tied >= 0) { w.tied += d; wwd_holds(f, w, d); }
        if (!w.on || w.hit < 0 || w.tear >= 0 || w.boom >= 0) continue; const V3 a = w.car[0] ? place(w.car[0]) : w.from, b = w.tied < 0 ? wwd_muzzle(w.of) : wwd_apart(w); wv(wwd_point(w), (a + b) * .5f, 1);
        loop_set(f, w.loop, WWD_WINCH, 1.3f, lim(-.5f + 1.4f * std::fmax(w.tied, 0.f) / WWD_SNAPS, -1, 1)); }
    for (auto& q : s_wwd_shreds) if (q.v) { q.left -= d; if (q.left <= 0 || !alive(q.v)) q = WwdShred{}; }
}

/* ---- the egg and what comes out of it ---- */
V3 wwd_lands(Game& f, const Special& s, bool rear, uint32_t e)
{
    const uint32_t me = s.veh; const V3 p = place(me); const V3 y = unit(flat(front(me))); const float pace = dot(speed(me), y);
    if (rear) return pace > 25 ? skull_rest(f, p, y, pace * (WWD_LOBS + .15f)) : skull_rest(f, p, y * -1, 17);      /* it lies where she is when it leaves the hatch */
    if (!e) return skull_rest(f, p, y, WWD_EGG_AHEAD); const V3 go = flat(speed(e)); const float l = len(go); Ground g; if (l < 3 || !ground(f, place(e), 14, g)) return mark_spot(f, s, e);
    float t = 1.4f; for (int i = 0; i < 4; i++) t = WWD_LOBS + wwd_flies(len(place(e) + go * t - p)) + WWD_LIES + .1f; return skull_rest(f, place(e), go * (1 / l), lim(l * t, 0, 150));      /* where he will be when it bursts */
}
/* Minion's box is as high as his turret, which stands in the middle of a wide, much lower deck: what lies on him by the box alone hangs in the air beside it. All places here on the small car, as he was drawn (mn_big), measured on his finished model. */
bool wwd_deck(uint32_t v) { const TmNewCar* c = tm_newcar_body(v); return c && c->entry->special == MINION; }
V3 wwd_on_deck(V3 p) { if (std::hypot(p.x, p.y) > 3.85f * MINION_BIG) p.z = std::fmin(p.z, mn_height(3.2f - .75f * std::fmax(p.y / MINION_BIG - 7, 0.f))); return p; }      /* beside the turret: no higher than the deck, before y 7 its slope */
V3 wwd_spot(uint32_t v, uint32_t seed, int i) { const Hull h = hull(v); const V3 p = h.mid + V3{ (1.7f * dice(seed, i) - .85f) * h.half.x, (1.7f * dice(seed, i + 50) - .85f) * h.half.y, h.half.z * (.5f + .5f * dice(seed, i + 90)) }; return out_there(v, wwd_deck(v) ? wwd_on_deck(p) : p); }
void wwd_dies(Game& f, WwdEgg& e, const char* why)      /* the last ones burst */
{
    if (e.phase == 4) return; const int was = e.phase; hush(f, wwd_point(e)); e.loop = 0; e.phase = 4; e.since = 0; const V3 p = was == 3 && e.him ? wwd_mid(e.him) : was < 2 ? e.now_ : e.run; bang(f, e.of, FIZZLE, p, 1.1f, .7f); wwd_silk(f, p, 1.1f); puff(f, 0x2A, p + V3{ 0, 0, 1 }, .5f); puff(f, 0x15, p, .5f);
    tell("the brood of player %u ends: %s (%.1f points, %.0f%% of them left)", player(e.of), why, e.had, 100 * e.left);
}
void wwd_box(WwdEgg& e, uint32_t v) { const Hull h = hull(v); e.box[0] = out_there(v, h.mid); e.box[1] = side(v); e.box[2] = front(v); e.box[3] = h.half; }
void wwd_blows(Game& f, WwdEgg& e, uint32_t v, int sit)      /* the end of it: all that still sit on him burst at once */
{
    const float how = (float)sit / 24; wwd_box(e, v); hush(f, wwd_point(e)); e.loop = 0; e.phase = 4; e.since = 0; e.blow = true; const V3 p = e.box[0]; Ground g; e.low = ground(f, p, 14, g); if (e.low) { e.foot = { p.x, p.y, g.z }; hill_at(f, e.foot, 5, e.up_); }
    const float points = WWD_BURST * how; e.had += points; wwd_hurt(f, e.of, v, 1, points, p + V3{ 0, 0, 4 }); rumble(f, v); jolt(f, v, 1.2f); near_jolt(f, p, .8f * how, 90); shake(f, e.of, .25f); rumble(f, e.of);
    wwd_thrown(v); if (alive(v) && !wwd_shield(v) && !hangs(v) && on_wheels(v) && rd(v + V_TYPE) != 922) { const float k = (too_heavy(v) ? .4f : 1.f) * how; shove(f, v, speed(v) + V3{ 0, 0, WWD_HOP * k }, turning(v) + V3{ 0, 0, (e.seed & 2 ? 2.2f : -2.2f) * k }); } if (alive(v)) wwd_shred(v, 1.6f, e.seed);
    for (const auto& n : { std::pair<uint32_t, V3>{ BANG, { .7f, .5f, 0 } }, { FIZZLE, { 1.5f, -.2f, 0 } }, { WWD_TEARS, { 1.3f, .2f, 0 } }, { CRUNCH, { 1, .5f, 0 } }, { storm_sound(CLASHES), { 1.1f, .3f, 0 } }, { A_THUMP, { 1, .2f, 0 } } }) bang(f, e.of, n.first, p, n.second.x * (.5f + .5f * how), n.second.y);
    puff(f, 0x12, p, 1.4f + how); puff(f, 0x15, p, 1.4f + 1.4f * how); puff(f, 0x2A, p + V3{ 0, 0, 1 }, 1.4f); wwd_silk(f, p, 1.6f + 2 * how); wwd_silk(f, p + V3{ 0, 0, 3 }, 1 + 2 * how); if (e.low) puff(f, 0x7A, e.foot + V3{ 0, 0, .5f }, .9f);
    tell("the brood of player %u bursts on player %u: %d of them, %.1f, %.1f points in all", player(e.of), player(v), sit, points, e.had);
}
WwdEgg& wwd_lays(Game& f, Special& s, V3 at, bool rear)
{
    const auto old = [](const WwdEgg& e) { return e.t + (e.phase == 4 ? 100.f : 0.f); }; WwdEgg* k = &s_wwd_eggs[0]; for (auto& e : s_wwd_eggs) if (!e.on) { k = &e; break; } else if (old(e) > old(*k)) k = &e;
    WwdEgg& e = *k; static uint32_t count; if (e.on) hush(f, wwd_point(e)); e = WwdEgg{}; e.on = true; e.of = s.veh; e.at = at; e.rear = rear; e.left = 1; e.seed = (++count * 2654435761u + player(s.veh)) | 1u;
    e.now_ = e.from = rear ? out_there(s.veh, WWD_HATCH) : wwd_muzzle(s.veh); e.fly = rear ? .45f : wwd_flies(len(at - e.now_)); e.run = at; e.up_ = { 0, 0, 1 }; return e;
}
void wwd_climbs(Game& f, WwdEgg& e, uint32_t v)      /* they have reached him */
{
    e.phase = 3; e.him = v; e.prey = handle(f, v); e.since = e.spark = 0; e.tick = .5f; e.air = e.floor = 0; e.jumped = true; wwd_box(e, v); hush(f, wwd_point(e)); wv(wwd_point(e), place(v), 1); e.loop = loop_on(f, e.of, LOOP_CRACKLE, wwd_point(e), .8f, 1);
    bang(f, e.of, CLANK, place(v), .8f, .8f); rumble(f, v); shake(f, v, .3f); tell("the brood of player %u climbs player %u", player(e.of), player(v));
}
/* The heart of the brood on him: from 1.2 beats a second to 6 when it bursts. How many there have been at t; when number n was; how bright it is (0..1). */
constexpr float WWD_BEAT = 1.2f, WWD_HURRY = (6 - WWD_BEAT) / (2 * WWD_GNAW);
float wwd_beats(float t) { return t * (WWD_BEAT + WWD_HURRY * t); }
float wwd_beat_at(float n) { return (std::sqrt(WWD_BEAT * WWD_BEAT + 4 * WWD_HURRY * n) - WWD_BEAT) / (2 * WWD_HURRY); }
float wwd_glows(const WwdEgg& e) { const float t = e.since, x = t - wwd_beat_at(std::floor(wwd_beats(t))), soon = lim(t / WWD_GNAW, 0, 1); return lim(lim(x / .03f, 0, 1) * std::exp(-6.5f * x) * (.45f + .55f * soon) + .10f + .45f * soon * soon * soon, 0, 1) * std::fmax(e.left, .35f) * e.sit; }
void wwd_gnaws(Game& f, WwdEgg& e, float d)
{
    const uint32_t v = object(f, e.prey); if (!v || !alive(v)) { e.him = 0; wwd_dies(f, e, "he is dead"); return; } e.him = v; e.since += d; e.run = place(v); wwd_box(e, v); wv(wwd_point(e), place(v), 1);
    const float before = e.left; const bool air = on_wheels(v) && f.virt(v, 0x15C) & 0xFFu; if (air) { e.floor = 0; e.air += d; } else { e.air = 0; if ((e.floor += d) > .15f) e.jumped = false; }
    if (e.air > .1f && !e.jumped) { e.jumped = true; e.left *= .5f; tell("he jumps: %.0f%% of the brood is left", 100 * e.left); } if (wwd_turbo(v)) e.left *= std::pow(.5f, d); if (wwd_shield(v)) e.left *= std::pow(.02f, d);
    const int sit = (int)(24 * e.left + .5f); if (const int was = (int)(24 * before + .5f); sit < was) { e.fell += was - sit; for (int i = 0; i < 3 && i < was - sit; i++) puff(f, WWD_SILK, wwd_spot(v, e.seed, e.fell + i), .4f); }
    if ((e.seek -= d) <= 0) { e.seek = .1f; const V3 m = e.box[0]; Ground g; e.low = ground(f, m, 14, g); if (e.low) { e.foot = { m.x, m.y, g.z }; hill_at(f, e.foot, 5, e.up_); } } else if (e.low) e.foot.x = e.box[0].x, e.foot.y = e.box[0].y;
    e.sit = lim(e.since / WWD_CLIMB, 0, 1); if (sit < 1) { wwd_dies(f, e, "he has shaken them off"); return; }
    for (; e.tick <= e.since && e.tick <= WWD_GNAW; e.tick += .5f) { const float points = WWD_BITE * (float)sit / 24 * lim(e.tick / WWD_CLIMB, 0, 1); e.had += points; wwd_hurt(f, e.of, v, 1, points, place(v) + V3{ 0, 0, 4 }); rumble(f, v); }
    if ((e.spark -= d) <= 0) { e.spark = .11f; const V3 p = wwd_spot(v, e.seed, 200 + (int)(e.since * 60)); if (chance() < e.sit * (float)sit / 24) { puff(f, 0x15, p, .55f); if (chance() < .3f) noise_at(f, e.of, CLANK, p, .22f, .9f); } }
    if (const int n = (int)wwd_beats(e.since); n > e.beats) { e.beats = n; const float x = lim(e.since / WWD_GNAW, 0, 1); noise_at(f, e.of, A_THUMP, place(v), .22f + .4f * x, -.35f + .7f * x); }      /* it beats faster and faster */
    const float soon = lim(e.since - (WWD_GNAW - 1), 0, 1); loop_set(f, e.loop, LOOP_CRACKLE, .5f + (.7f + .6f * soon) * (float)sit / 24, 1); if (e.since >= WWD_GNAW + .05f) wwd_blows(f, e, v, sit);
}
void wwd_runs(Game& f, WwdEgg& e, float d)      /* over the road, to whoever is nearest */
{
    e.since += d; if ((e.seek -= d) <= 0) {
        e.seek = .1f; const uint32_t had = e.prey ? object(f, e.prey) : 0; uint32_t best = 0; float near_ = had && alive(had) && !wwd_shield(had) && len(place(had) - e.run) < 60 ? (best = had, len(place(had) - e.run) - 12) : WWD_SEEK;
        each_car([&](uint32_t v) { if (!enemy(e.of, v) || wwd_shield(v)) return; const float l = len(place(v) - e.run); if (l < near_) near_ = l, best = v; }); e.prey = handle(f, best); }
    const uint32_t v = e.prey ? object(f, e.prey) : 0; V3 go{}; if (v && alive(v)) { const V3 r = flat(place(v) - e.run); const float l = len(r), run = l < 26 ? WWD_RUN + .6f * std::fmin(len(speed(v)), 130.f) /* close by they leap */ : WWD_RUN * lim(e.since / .15f, 0, 1); go = r * (std::fmin(run * d, l) / (l + .001f)); }
    if (len(go) > 0) { V3 q = e.run + go; Ground g; if (ground(f, q, 14, g) && std::fabs(g.z - e.run.z) < 3 + 2.5f * len(go)) { q.z = g.z; const V3 h{ 0, 0, 2 }; if (free_line(f, e.run + h, q + h + unit(go) * .5f) || vm_read16(f.local(0) + 0x2Au)) e.run = q; } }      /* a wall, an edge: they stop there */
    wv(wwd_point(e), e.run, 1); loop_set(f, e.loop, LOOP_CRACKLE, .9f, .9f);
    if (!s_five_seen && (e.spark -= d) <= 0) { e.spark = .05f; for (int i = 0; i < 2; i++) puff(f, WWD_SILK, about(e.run + V3{ 0, 0, .8f }, 4), .3f); }
}
bool wwd_reached(const WwdEgg& e, uint32_t v) { const V3 r = place(v) - e.run; return std::fabs(r.z) < 9 && len(flat(r)) < half_of(v, unit(flat(r))) + 2.5f; }
void wwd_eggs(Game& f, float d)
{
    for (auto& e : s_wwd_eggs) if (e.on) {
        const float was = e.t; e.t += d;
        if (e.phase == 4) { if ((e.since += d) > (e.blow ? WWD_BLOWS : .8f)) e = WwdEgg{}; continue; } if (e.phase == 3) { wwd_gnaws(f, e, d); continue; } if (e.phase == 2) { wwd_runs(f, e, d); continue; }
        if (e.phase == 0) {
            if (e.t < WWD_LOBS) { e.now_ = e.rear ? out_there(e.of, WWD_HATCH) : wwd_muzzle(e.of); continue; }
            if (was < WWD_LOBS) {      /* now */
                e.from = e.now_ = e.rear ? out_there(e.of, WWD_HATCH) : wwd_muzzle(e.of); e.high = e.rear ? 1.5f : lim(.22f * len(e.at - e.from), 9, 30); if (Special* s = find(e.of); s && !e.rear) wwd_of(*s).kick = 0;
                if (!e.rear) { const float over = roof_over(f, e.at), mine = roof_over(f, place(e.of) - V3{ 0, 0, 3 }), low = over > 0 && mine > 0 ? std::fmin(over, mine) : over + mine; if (low > 0) e.high = lim(low - 10, 1, e.high); }
                bang(f, e.of, TOSS, e.from, 1.2f, .3f); bang(f, e.of, A_ROCKET, e.from, .5f, 1); wwd_silk(f, e.from, .8f); rumble(f, e.of); shake(f, e.of, .2f); wv(wwd_point(e), e.from, 1); }
            if (const uint32_t c = e.prey ? object(f, e.prey) : 0; c && alive(c)) {      /* after him, as far as it can in the time that is left */
                const float rest = lim(WWD_LOBS + e.fly - e.t, 0, 2); const V3 q = place(c) + flat(speed(c)) * (rest + .1f), r = flat(q - e.at); const float l = len(r); if (l > .5f) { const V3 to = skull_rest(f, e.at + V3{ 0, 0, 2 }, r * (1 / l), std::fmin(l, WWD_HOMES * d)); if (len(flat(to - e.from)) < WWD_EGG_FAR + 40) e.at = to; } }
            const float x = lim((e.t - WWD_LOBS) / e.fly, 0, 1); const V3 to = e.at + V3{ 0, 0, 2 }; e.now_ = e.from + (to - e.from) * x + V3{ 0, 0, 4 * e.high * x * (1 - x) };
            if (x >= 1) { e.prey = 0; e.phase = 1; e.since = 0; bang(f, e.of, CLANK, to, .9f, -.8f); bang(f, e.of, CRUNCH, to, .35f, .8f); puff(f, 0x7A, e.at + V3{ 0, 0, .3f }, .2f); hill_at(f, e.at, 4, e.up_); }
            continue; }
        e.since += d; bool touched = false; each_car([&](uint32_t v) { touched |= enemy(e.of, v) && len(place(v) - e.now_) < (e.rear ? 9.f : 13.f); }); if (e.since < (touched ? WWD_TWITCHES : WWD_LIES)) continue;
        e.phase = 2; e.since = e.seek = 0; e.run = e.at; const V3 p = e.now_; bang(f, e.of, FIZZLE, p, 1.2f, .4f); bang(f, e.of, TOSS, p, .8f, .9f); bang(f, e.of, WWD_TEARS, p, 1, .6f); wwd_silk(f, p, 2.6f); puff(f, 0x12, p, 1.1f); puff(f, 0x15, p, 1.2f); e.loop = loop_on(f, e.of, LOOP_CRACKLE, wwd_point(e), .9f, .9f); tell("the egg of player %u bursts at %.0f %.0f %.0f", player(e.of), e.at.x, e.at.y, e.at.z); }
}

/* ---- states ---- */
uint32_t wwd_aim(Game& f, const Special& s, bool alt, bool rear) { return alt ? rear ? 0 : nearest(f, s.veh, WWD_EGG_FAR, WWD_CONE) : nearest(f, s.veh, WWD_FAR, WWD_CONE, rear ? -1.f : 1.f); }      /* the strand to the rear: the turret goes all the way round */
bool wwd_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so: is it possible? */
{
    if (st < LINK_A) return true;      /* it is over */
    if (st == WWD_EGG) return len(skull_place(s) - place(s.veh)) < 420; if (st == WWD_SNAP) return target < 2; if (st == WWD_TIED && !target) return len(skull_place(s) - place(s.veh)) < 700;
    const uint32_t v = target ? object(f, target) : 0; return wwd_has(st) && v && enemy(s.veh, v) && len(place(v) - place(s.veh)) < 900;
}
void wwd_enter(Game& f, Special& s, int was)
{
    if (s.st < LINK_A || s.st == WWD_SNAP || s.st == WWD_BROOD) wwd_shut(f, s.veh, slot_of(s));
    if (s.st < LINK_A) {      /* over: what has left the barrel no longer belongs to her, but a strand that has not snapped yet lets go */
        if (WwdWeb* w = wwd_web(s.veh); w && w->snap < 0) wwd_tear(f, *w, "she has let go"); if (WwdEgg* e = wwd_egg(s.veh); e && was == WWD_EGG && e->phase < 3) wwd_dies(f, *e, "she is no more, or nobody came"); return; }
    five_words(WIDOW, WWD_MAIN, WWD_ALT); wwd_looks(); Wwd& q = wwd_of(s); q.said = !wwd_strand(s.st); if (s.st == WWD_SHOT || s.st == WWD_EGG) q.roof = roof_over(f, place(s.veh) - V3{ 0, 0, 3 }); const uint32_t v = s.veh, him = s.st != WWD_EGG && s.st != WWD_SNAP && s.target ? object(f, s.target) : 0;
    if (s.st == WWD_EGG) {
        WwdEgg& e = wwd_lays(f, s, skull_place(s), s.target == WWD_REAR); if (const uint32_t c = e.rear || !s.target ? 0 : object(f, s.target); c && enemy(v, c)) e.prey = s.target; bang(f, v, A_BREATH, e.now_, 1, .8f); puff(f, 0x2A, e.now_, .25f); (void)e; return; }
    if (s.st == WWD_BROOD) { WwdEgg* e = wwd_egg(v); if (!him) return; if (!e || e->phase > 2) { e = &wwd_lays(f, s, place(him), false); e->run = place(him) - V3{ 0, 0, 3 }; e->t = 3; } wwd_climbs(f, *e, him); return; }
    WwdWeb* k = wwd_web(v); if (s.st == WWD_SHOT || !k) k = &wwd_new(f, s); WwdWeb& w = *k;
    if (s.st == WWD_SHOT) { w.who[0] = s.target; w.car[0] = him; if (him) w.to = place(him); s.loop = loop_on(f, v, A_SERVO, body(v) + 0x40, 1, .7f); return; }
    if (s.st == WWD_HIT) w.who[0] = s.target; else if (s.st == WWD_SNAP) { if (s.place[0]) w.who[0] = s.place[0]; if (s.place[1] && !w.road) w.who[1] = s.place[1]; }
    else if (s.target) { w.who[0] = s.place[0]; w.who[1] = s.target; w.road = false; } else { w.road = true; w.at = skull_place(s); w.who[1] = 0; }
    for (int i = 0; i < 2; i++) { const uint32_t c = w.who[i] ? object(f, w.who[i]) : 0; w.car[i] = c && alive(c) && enemy(v, c) ? c : 0; if (!w.car[i]) w.who[i] = 0; }
    if (w.hit < 0) { w.hit = 0; hush(f, body(v) + 0x40); s.loop = 0; if (w.car[0]) { wv(wwd_point(w), place(w.car[0]), 1); w.loop = loop_on(f, v, WWD_WINCH, wwd_point(w), 1.2f, -.5f); } }      /* (a PC that has not heard of the shot begins here, too) */
    if (s.st == WWD_HIT) { wwd_strikes(f, w, 0); w.next = w.car[0] ? handle(f, wwd_second(f, v, w.car[0])) : 0; return; }      /* next: only for the turret, it turns there already */
    if (s.st == WWD_TIED) { w.tied = 0; q.kick = 0; const V3 m = wwd_muzzle(v); bang(f, v, A_ROCKET, m, 1, .9f); bang(f, v, TOSS, m, .9f, .5f); wwd_silk(f, m, .8f); rumble(f, v); tell("player %u ties player %u to %s", player(v), w.car[0] ? player(w.car[0]) : 99u, w.car[1] ? "another car" : "the road"); return; }
    if (!s.target) { wwd_tear(f, w, "her driver's PC says so"); return; }
    if (w.tied < 0) w.tied = WWD_SNAPS, w.road = w.road || !w.car[1], w.at = w.road && w.car[0] && len(w.at) < 1 ? place(w.car[0]) + side(w.car[0]) * 40 : w.at; w.snap = 0; if (w.car[1] && !w.road) wwd_strikes(f, w, 1); wwd_hush(f, w); const V3 c = w.car[0] ? place(w.car[0]) : w.at; bang(f, v, WWD_TEARS, c, 1.3f, .8f); bang(f, v, TOSS, c, 1, -.4f);
    for (int i = 0; i < 2; i++) if (const uint32_t c2 = w.car[i]) { w.hit_at[i] = wwd_mid(c2); wwd_silk(f, w.hit_at[i], 1.4f); rumble(f, c2); shake(f, c2, .5f); }
}
void wwd_says(Special& s, const WwdWeb& w) { s.place[0] = w.who[0] & 0xFFFu; s.place[1] = w.road ? 0 : w.who[1] & 0xFFFu; s.place[2] = 0; }
void wwd_shoots(Game& f, Special& s, WwdWeb& w)      /* her eyes, one after another; then the first shot */
{
    const uint32_t v = s.veh; if (w.car[0]) w.to = wwd_grab(w.car[0], place(v));
    for (; w.eyes < 8 && s.t >= .02f + .042f * (float)w.eyes; w.eyes++) { Wwd& q = wwd_of(s); wwd_eye(f, v, slot_of(s), w.eyes, true); q.lit = std::max(q.lit, w.eyes + 1); noise_at(f, v, CLANK, out_there(v, WWD_EYE[w.eyes]), .4f, -.7f + .22f * (float)w.eyes); }
    lamp(f, s, out_there(v, WWD_NOSE), V3{ 1.5f, 1.7f, 2 } * ((float)w.eyes / 8), 34, 0);
    if (w.eyes < 9 && s.t >= WWD_LEAVES) { w.eyes = 9; wwd_of(s).kick = 0; const V3 m = wwd_muzzle(v); bang(f, v, A_ROCKET, m, 1.1f, .7f); bang(f, v, TOSS, m, 1, .2f); wwd_silk(f, m, .9f); rumble(f, v); shake(f, v, .3f); }
    if (s.t < WWD_HITS || !own(v)) { if (s.t > 2) { wwd_tear(f, w, "nobody has said that it hit"); done(f, s); } return; }
    const uint32_t e = w.car[0]; const float l = e ? len(place(e) - place(v)) : 0;
    if (!e && boss_here()) { const V3 y = front(v); for (float at = 14; at < WWD_FAR; at += 12) if (hurt_things(f, v, place(v) + y * at + V3{ 0, 0, 3 }, 14, T_WIND, WWD_DMG[0] + WWD_DMG[1], 1) > 0) { w.to = place(v) + y * at; bang(f, v, WWD_TEARS, w.to, 1.2f, 0); wwd_silk(f, w.to, 2); break; } }
    const char* why = !e ? "there is nobody any more" : wwd_shield(e) ? "it slides off his shield" : l > WWD_FAR + 50 ? "he is too far away" : !wwd_can(f, e) ? "somebody else holds him" : !wwd_open(f, place(v), place(e)) ? "a wall stands between" : nullptr;
    if (why) { tell("player %u misses: %s", player(v), why); wwd_tear(f, w, why); done(f, s); return; } enter(f, s, WWD_HIT, handle(f, e));
}
void wwd_tick(Game& f, Special& s, float d)
{
    if (s.st < LINK_A || s.over) return; const bool mine = own(s.veh);
    if (!wwd_strand(s.st)) {
        WwdEgg* e = wwd_egg(s.veh); if (!e) { done(f, s); return; } if (e->t > WWD_LOBS && !e->rear) { const bool on = e->phase == 3; const float beat = .7f + .3f * std::sin(e->t * 23), k = e->phase == 0 ? .8f : e->phase == 1 ? 1 + 1.6f * lim(e->since / WWD_LIES, 0, 1) : e->phase == 2 ? .6f + 3 * std::exp(-6 * e->since) : on ? .9f : 0.f; lamp(f, s, (on ? e->box[0] + V3{ 0, 0, 4 } : e->phase < 2 ? e->now_ : e->run + V3{ 0, 0, 3 }), V3{ 3.2f, .3f, .2f } * (k * beat), 36, 0); }      /* a red light goes with them */
        if (s.st == WWD_BROOD) { if (s.t > 1.3f) done(f, s); return; }
        if (boss_here() && e->phase == 2 && (s.spark -= d) <= 0) { s.spark = .5f; hurt_things(f, s.veh, e->run, 24, T_WIND, 6, .45f); }
        if (mine && e->phase == 2 && e->prey) if (const uint32_t v = object(f, e->prey); v && enemy(s.veh, v) && !wwd_shield(v) && wwd_reached(*e, v)) { enter(f, s, WWD_BROOD, handle(f, v)); return; }
        if (e->phase == 2 && e->since > WWD_RUNS + (mine ? 0 : .5f)) wwd_dies(f, *e, "nobody came"); if (e->phase == 4) done(f, s); return; }
    WwdWeb* k = wwd_web(s.veh);
    if (!k) {      /* it has torn or crashed */
        const WwdWeb* w = nullptr; for (const auto& q : s_wwd_webs) if (q.on && q.of == s.veh) w = &q; if (w && w->boom >= 0 && w->boom < .5f) lamp(f, s, w->c + V3{ 0, 0, 5 }, V3{ 8, 9, 11 } * ((1 - w->boom / .5f) * (1 - w->boom / .5f)), 130, 0); else dark(f, s, 0); if (s.t > .5f && (!w || w->boom < 0 || w->boom > .5f)) done(f, s); return; }
    WwdWeb& w = *k; if (s.st == WWD_SHOT) { wwd_shoots(f, s, w); return; } if (s.st == WWD_SNAP && w.snap >= 0 && (w.car[0] || w.car[1])) lamp(f, s, wwd_mid(w.car[0] ? w.car[0] : w.car[1]) + V3{ 0, 0, 5 }, V3{ 3.6f, 4.5f, 6.2f } * lim(w.snap / .12f, 0, 1), 46, 0); /* a cold light flies with him */ else if (s.t > .15f || s.st != WWD_HIT) dark(f, s, 0); if (s.t > 7) { done(f, s); return; } if (!mine || s.st == WWD_SNAP) return;
    const uint32_t a = w.car[0], b = w.road ? 0 : w.car[1];
    if (s.st == WWD_HIT) {
        if (s.t < WWD_TIES) return; if (!a || wwd_shield(a) || hangs(a)) { wwd_says(s, w); enter(f, s, WWD_SNAP, 0); return; }
        const uint32_t e = wwd_second(f, s.veh, a); if (e) { s.place[0] = w.who[0] & 0xFFFu; s.place[1] = s.place[2] = 0; enter(f, s, WWD_TIED, handle(f, e)); } else { skull_place(s, wwd_anchor(f, a)); enter(f, s, WWD_TIED, 0); }
        return; }
    const float l = a ? len(flat(wwd_apart(w) - place(a))) : 0; const char* why = !a || (!w.road && !b) ? "one of them is dead" : wwd_shield(a) || (b && wwd_shield(b)) ? "a shield" : hangs(a) || (b && hangs(b)) ? "somebody else holds one of them" : w.wall > .3f ? "a wall cuts it" : w.flee[0] >= WWD_FLEE || w.flee[1] >= WWD_FLEE ? "turbo tears it" : l > WWD_LONG ? "too long" : nullptr;
    if (why) { tell("the strand of player %u lets go: %s", player(s.veh), why); wwd_says(s, w); enter(f, s, WWD_SNAP, 0); return; }
    if (s.t >= WWD_SNAPS && (!wwd_turbo(a) || bot(a) || w.flee[0] <= .05f) && (!b || !wwd_turbo(b) || bot(b) || w.flee[1] <= .05f)) { wwd_says(s, w); enter(f, s, WWD_SNAP, 1); }      /* while one of them pulls away with his turbo it cannot snap */
}
void wwd_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return;
    if (alt || (rear && bot(s.veh))) { const uint32_t e = rear ? 0 : aim(f, s, true, false); skull_place(s, wwd_lands(f, s, rear, e)); take_round(f, s); rumble(f, s.veh); enter(f, s, WWD_EGG, rear ? WWD_REAR : handle(f, e)); return; }
    const uint32_t e = aim(f, s, false, rear); if (!e && !boss_here()) { nobody(f, s); return; } take_round(f, s); rumble(f, s.veh); enter(f, s, WWD_SHOT, handle(f, e));
}
void wwd_off(Game& f, Special& s) { hush(f, body(s.veh) + 0x40); }
/* What happens to them happens 100 ft away behind her own roof: for the last moments before the crash and the crash, for the egg's bow until it bursts, the view rises over her, comes nearer and turns to them, her own car stays at the lower edge of the
 * picture. 1.5 s at most a use, softly there and home again (look_so has the numbers of the camera); behind her it only rises. */
constexpr float WWD_SEES = 1.f /* and half a second home: 1.5 in all */, WWD_ASIDE = .55f /* so far it turns, radians */; constexpr View WWD_VIEW = { -5, 9, 0, 22 };
/* One alone is torn into the road, and by then she has often passed him: the view goes all the way round to him, as Spectre's to his crash (spe_look, spe_room; the same limits): from just before the snap until the crash has been seen, half a second there
 * and half a second home, 1.5 s when he flies as long as usual. Fast, it turns less far, so that she still sees where she drives. Two of them: the view above, the middle between them. */
constexpr float WWD_TURNS = .1f /* so long before the snap */, WWD_STAYS = .35f /* so long after the crash */, WWD_SWINGS = .5f;
bool wwd_torn_off(const WwdWeb& w) { return w.on && w.road && w.tear < 0 && w.tied >= 0 && (w.snap >= 0 ? w.boom < WWD_STAYS : w.tied > WWD_SNAPS - WWD_TURNS && w.tied < WWD_SNAPS + WWD_TURNS /* he holds against it: it does not wait */); }
V3 wwd_sight(const WwdWeb& w) { return w.boom >= 0 ? w.c : w.car[0] ? place(w.car[0]) * .4f + w.at * .6f : w.at; }      /* where the end sits in the road he comes down: more there than at him, so it turns to the right side from the first moment on, and he flies into the middle of the picture */
float wwd_rises(const Wwd& q) { return q.roof > 0 ? lim(q.roof - 12, 0, WWD_VIEW.up) : WWD_VIEW.up; }
void wwd_room(Game& f, const WwdWeb& w, float d)      /* how far can it go round her before a wall is in the way? A line from over her roof to each place on its way, every 15 degrees, seven or more tenths of it free */
{
    const uint32_t me = w.of; Special* s = find(me); if (!s || !person(me) || !alive(me)) return; Wwd& q = wwd_of(*s); if ((q.looks -= d) > 0) return; q.looks = .05f; uint32_t row = 0; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u) && !row; i++) row = spe_camera(me, i); if (!row) return;
    const V3 y = unit(flat(front(me))), x{ y.y, -y.x, 0 }, p = place(me), r = wwd_sight(w) - p, k = rv(row + 0xC) + V3{ 0, -WWD_VIEW.back, wwd_rises(q) }, from = p + V3{ 0, 0, std::fmax(6.f, .6f * k.z) }; float to = std::atan2(dot(r, x), dot(r, y)); if (q.watch > 0 && to * q.swing < 0 && std::fabs(to) > 1.6f) to = std::copysign(3.1416f, q.swing);
    q.close = 1; q.room = 0; const float way = to < 0 ? -1.f : 1.f; for (int i = 0; i < 10; i++) {
        const float a = .262f * (float)i, c = std::cos(a), n = way * std::sin(a); const V3 b = p + x * (c * k.x + n * k.y) + y * (c * k.y - n * k.x) + V3{ 0, 0, k.z }; float open = 1; if (!free_line(f, from, b)) open = lim((len(rv(f.local(0) + 0x40u) - from) - 2.5f) / len(b - from), 0, 1);
        if (open < .7f && i) break; if (i) q.close = std::fmin(q.close, open); q.room = a; if (a > std::fabs(to)) break; }
}
void wwd_look(Special& s, float d)
{
    Wwd& q = wwd_of(s); V3 to; bool want = false, him = false; const bool was = s.away > 0 || q.watch > 0;
    for (const auto& w : s_wwd_webs) if (w.of == s.veh && wwd_torn_off(w)) {
        him = alive(s.veh); const V3 r = wwd_sight(w) - place(s.veh); float a = std::atan2(dot(r, side(s.veh)), dot(r, front(s.veh))); if (q.watch > 0) a = q.swing + (a - q.swing) - 6.28319f * std::round((a - q.swing) / 6.28319f);
        const float far_ = std::fmin(2.3f - 1.1f * smooth((len(speed(s.veh)) - 50) / 70), q.room); if (q.watch <= 0) q.sees = std::fabs(a) < far_ + .85f && len(flat(r)) > 12;
        const float off_ = .16f + .26f * smooth((std::fabs(a) - .5f) / .9f); a = lim(a - std::copysign(std::fmin(std::fabs(a), off_), a), -far_, far_); q.swing = q.watch <= 0 ? a : q.swing + (a - q.swing) * (1 - std::exp(-9 * d)); break; }
    him &= q.sees; q.nigh = q.watch <= 0 ? q.close : q.nigh + (q.close - q.nigh) * (1 - std::exp(-9 * d)); q.watch = d > 5 ? 0 : lim(q.watch + d / (him ? WWD_SWINGS : -WWD_SWINGS), 0, 1);
    for (const auto& w : s_wwd_webs) if (w.on && w.of == s.veh && w.tear < 0 && w.tied > WWD_SNAPS - .05f && w.boom < .7f && !(w.road && q.watch > 0)) want = true, to = w.boom >= 0 ? w.c : w.car[0] ? (place(w.car[0]) + wwd_apart(w)) * .5f : w.at;
    if (!want) if (const WwdEgg* e = s.st == WWD_EGG || s.st == WWD_BROOD ? wwd_egg(s.veh) : nullptr; e && !e->rear && e->t > WWD_LOBS && (e->phase < 2 || (e->phase < 4 && e->since < .5f))) want = true, to = e->phase == 3 ? e->run : e->at;
    if (want) q.seen += d; else if (s.away <= 0) q.seen = 0; const bool on = want && q.seen < WWD_SEES;
    if (want) { const V3 r = to - place(s.veh); const float a = std::atan2(dot(r, side(s.veh)), dot(r, front(s.veh))), go = std::fabs(a) > 1.9f ? 0 : lim(a, -WWD_ASIDE, WWD_ASIDE); q.aside = s.away <= 0 ? go : q.aside + (go - q.aside) * (1 - std::exp(-6 * d)); }
    if (on || s.away > 0) s.away = lim(s.away + d / (on ? .35f : -.5f), 0, 1); if (!person(s.veh) || !(was || s.away > 0 || q.watch > 0)) return;
    const float w = smooth(q.watch), k = std::fmax(smooth(s.away), w), a = q.aside * smooth(s.away) * (1 - w) + q.swing * w, c = std::cos(a), n = std::sin(a), up_ = wwd_rises(q), near_ = 1 - (1 - q.nigh) * w; const auto turned = [&](V3 p) { return V3{ c * p.x + n * p.y, c * p.y - n * p.x, p.z }; };
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        uint32_t cam = 0; const uint32_t row = spe_camera(s.veh, i, &cam); if (!row) continue; const V3 look = rv(row); V3 stand = rv(row + 0xC) + V3{ 0, -WWD_VIEW.back * k, up_ * k }; stand.x *= near_; stand.y *= near_;
        wv(cam + 0x120, turned(look + V3{ 0, WWD_VIEW.ahead * k, WWD_VIEW.look * k })); wv(cam + 0x130, turned(stand)); }
}
/* ---- the turret: on every PC for itself ---- */
#include "tm_newcars_widow_fold.inc"
/* How low the gun may point where the turret stands, degrees (five/wwidow/numbers.json, turret.lowest; every 5 degrees, left and right alike): over the arches of her rear wheels it lifts itself, as in the model it was made from, 1.22 degrees for each it turns. */
float wwd_floor(float yaw, float in)
{
    static constexpr signed char OUT[37] = { -8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-1,9,17,18,15,3,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8 }, IN[37] = { -8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-8,-1,9,17,17,-8,-8,-8,-8,-8,9,11,9,-8,-8,-8,-8,-8,-8,-8 };
    float low = WWD_LOW; const float a = std::fabs(yaw); for (int i = 0; i < 37; i++) low = std::fmax(low, (float)(in <= 0 ? OUT[i] : in >= 1 ? IN[i] : std::max(OUT[i], IN[i])) - 1.2222f * std::fmax(std::fabs(a - 5.f * (float)i) - 2.5f, 0.f)); return low;
}
void wwd_late(ppu_context* ctx, Game& f, Special& s, float d)
{
    const uint32_t v = s.veh; wwd_fold(f, v, slot_of(s), d); if (!alive(v)) return; Wwd& q = wwd_of(s); V3 to; float left = 0; bool aims = false; const WwdWeb* w = wwd_web(v); const WwdEgg* e = s.st == WWD_EGG && !s.over ? wwd_egg(v) : nullptr; q.kick += d;
    if (w && !s.over && s.st == WWD_SHOT) aims = true, to = w->car[0] ? place(w->car[0]) + V3{ 0, 0, 1 } : w->to, left = WWD_LEAVES - .04f - s.t;
    else if (w && !s.over && s.st == WWD_HIT) { const uint32_t n = s.t > .1f && w->next ? object(f, w->next) : 0; const uint32_t c = n ? n : w->car[0]; if (c) aims = true, to = place(c) + V3{ 0, 0, 1 }, left = n ? WWD_TIES - .04f - s.t : 0; }
    else if (e && !e->rear && e->t < WWD_LOBS + .1f) { aims = true; to = e->at; to.z += .55f * len(flat(e->at - place(v))); left = WWD_LOBS - .05f - e->t; }
    else { if ((q.look -= d) <= 0) { q.look = .15f; if (const uint32_t c = nearest(f, v, 280)) q.prey = handle(f, c), q.alone = 0; } q.alone += d; const uint32_t c = q.prey && q.alone < 1.5f ? object(f, q.prey) : 0; if (c && alive(c)) to = place(c) + V3{ 0, 0, 1 }; else to = out_there(v, V3{ 0, 200, 3 }); }
    const V3 r = to - out_there(v, WWD_RING); const float a = dot(r, side(v)), b = dot(r, front(v)), h = dot(r, up(v)) - (WWD_PIN.z - WWD_RING.z), l = std::sqrt(a * a + b * b); const float up_ = lim(std::atan2(h, std::fmax(l, 1.f)) * 57.29578f, WWD_LOW, WWD_HIGH); float way = (l < 2 ? 0 : std::atan2(-a, b) * 57.29578f) - q.yaw; way -= 360 * std::floor(way / 360 + .5f);
    if (aims) { const float k = d >= left ? 1.f : d / left; q.yaw += way * k; q.up += (up_ - q.up) * k; q.turns = 0; }      /* it is there in time, however far it has to go */
    else { for (float rest = std::fmin(d, .1f); rest > 0; rest -= 1.f / 240) { const float t = std::fmin(rest, 1.f / 240), want = std::copysign(std::fmin(150.f, std::sqrt(700 * std::fabs(way))), way); q.turns += lim(want - q.turns, -700 * t, 700 * t); q.yaw += q.turns * t; way -= q.turns * t; } if (std::fabs(way) < .2f && std::fabs(q.turns) < 12) q.yaw += way, q.turns = 0; q.up += lim(up_ - q.up, -45 * d, 45 * d); }
    q.yaw -= 360 * std::floor(q.yaw / 360 + .5f); q.up = std::fmax(q.up, wwd_floor(q.yaw, wwd_folded(v))); const int ok = (int)tm_newcar_clip(ctx, v, 24, (q.yaw + 180) / 360) & (int)tm_newcar_clip(ctx, v, 227, (q.up - WWD_LOW) / (WWD_HIGH - WWD_LOW)) & (int)tm_newcar_clip(ctx, v, 228, q.kick < .4f ? q.kick / .4f : 0);
    static int said; if (said < 4) { said++; tell("White Widow of player %u: turret %s", player(v), ok ? "turns" : "has no clips"); }
}
#include "tm_newcars_widow_fans.inc"
void wwd_on(Game& f, float d) { wwd_webs(f, d); wwd_eggs(f, d); wwd_fans(f, d); }
/* While the renderer does not draw them: the program's bolts for the strand. */
void wwd_drawn(Game& f, Special& s)
{
    const WwdWeb* w = s_five_seen ? nullptr : wwd_web(s.veh); if (!w || (w->hit < 0 && s.t < WWD_LEAVES)) { for (int i = 0; i < 2; i++) cut(f, s.bolt[i]); return; }
    const uint32_t m = PLACE + 0x40u * slot_of(s); const V3 to = w->tied < 0 ? wwd_muzzle(s.veh) : w->road || !w->car[1] ? w->at : V3{}; upright(m, to); const uint32_t b = w->tied >= 0 && !w->road && w->car[1] ? body(w->car[1]) + 0x10 : m;
    if (const uint32_t a = w->car[0]) for (int i = 0; i < 2; i++) s.bolt[i] = streak(f, s.bolt[i], body(a) + 0x10, { 0, 0, .6f + .5f * (float)i }, b, b == m ? V3{} : V3{ 0, 0, .6f + .5f * (float)i }, BOLT);
}
/* ---- to the renderer: several times a frame, nothing is counted here ---- */
rsx_strand* wwd_line(rsx_five& o, V3 a, V3 b, float sag, float thick, float tight, float torn, float age, uint32_t seed, float glow = 0, float whip = 0)
{ rsx_strand* r = more(o.strand, o.strands); if (!r) return nullptr; a3(r->a, a); a3(r->b, b); r->sag = sag; r->thick = thick; r->tight = lim(tight, 0, 1); r->torn = lim(torn, 0, 1); r->age = age; r->kind = 0; r->seed = seed | 1u; r->glow = lim(glow, 0, 1); r->whip = lim(whip, 0, 1); return r; }
struct WwdLoop { V3 q[6]; int n; };      /* its corners, on the car, from the middle of his box */
WwdLoop wwd_loop(const Hull& h, bool deck, int loop, uint32_t seed)
{
    const V3 e = h.half; const float y = e.y * (-.5f + .38f * (float)loop) /* over the cabin; a bonnet lies much lower than the box */, lean = e.y * (.32f * dice(seed, loop) - .16f), s = loop & 1 ? -1.f : 1.f;
    if (!deck) return { { { -s * e.x * 1.04f, y - lean, -.75f * e.z }, { -s * e.x * .86f, y - .4f * lean, .92f * e.z }, { s * e.x * .86f, y + .4f * lean, .92f * e.z }, { s * e.x * 1.04f, y + lean, -.75f * e.z } }, 4 };
    static constexpr V3 AT[3][3] = { { { 5.2f, -8.7f, -1.2f }, { 5.3f, -8.7f, 2.75f }, { 4.1f, -8.7f, 3.25f } } /* over the deck behind the exhausts: a narrow place */, { { 5.3f, 1.9f, -1.2f }, { 5.55f, 1.9f, 2.6f }, { 3.1f, 1.9f, 6 } } /* from the edges of the deck over the turret, before the hatch */, { { 5.3f, 5.85f, -1.2f }, { 5.55f, 5.85f, 2.6f }, { 3.7f, 5.85f, 3.3f } } /* over the deck before the turret, under the barrels */ };      /* the foot at the wheels, the edge of the deck, the top */
    WwdLoop r{ {}, 6 }; for (int k = 0; k < 3; k++) { const V3 a = AT[loop % 3][k]; const float l = lean / e.y * (loop % 3 ? 3.75f : 1.9f) * (1 - .3f * (float)k); r.q[k] = mn_big(-s * a.x, a.y - l, a.z) - h.mid; r.q[5 - k] = mn_big(s * a.x, a.y + l, a.z) - h.mid; } return r;
}
void wwd_wraps(rsx_five& o, uint32_t v, float how, float torn, float tight, float age, uint32_t seed, float thick = .34f, float glow = 0, int loops = 3)      /* three loops round him, each up one side, over the roof and down the other; how: 0..1 of them there */
{
    const Hull h = hull(v); const bool deck = wwd_deck(v); const int parts = deck ? 5 : 3; for (int i = 0; i < parts * loops; i++) {
        const float x = how * (float)(parts * loops) - (float)i; if (x <= 0) return; const int part = i % parts; const WwdLoop l = wwd_loop(h, deck, i / parts, seed); const V3 a = l.q[part], b = a + (l.q[part + 1] - a) * lim(x, 0, 1);
        if (!wwd_line(o, out_there(v, h.mid + a), out_there(v, h.mid + b), part == parts / 2 ? -.35f : 0, thick, tight, torn, age, seed + 31u * (uint32_t)i, glow)) return; }
}
void wwd_coat(rsx_five& o, V3 mid, V3 x, V3 y, V3 half, float much, float age, uint32_t seed, float glow = 0)      /* threads all over him */
{ if (much <= .01f) return; if (rsx_coat* r = more(o.coat, o.coats)) { a3(r->at, mid); a3(r->x, x); a3(r->y, y); a3(r->half, half); r->much = lim(much, 0, 1); r->age = age; r->kind = 1; r->seed = seed | 1u; r->glow = lim(glow, 0, 1); } }
void wwd_coat(rsx_five& o, uint32_t v, float much, float age, uint32_t seed, float glow = 0) { const Hull h = hull(v); wwd_coat(o, out_there(v, h.mid), side(v), front(v), h.half, much, age, seed, glow); }
void wwd_rays(rsx_five& o, V3 c, int n, float near_, float far_, float thick, float t, float life, uint32_t seed)      /* silk in all directions: it flies out bright, slows down, falls */
{
    for (int i = 0; i < n; i++) {
        const float a = 6.2832f * ((float)i + dice(seed, 300 + i)) / (float)n, z = -.05f + .9f * dice(seed, 330 + i), m = std::sqrt(1 - z * z), out = (near_ + (far_ - near_) * dice(seed, 360 + i)) * (1 - std::exp(-5 * t)); const V3 dir{ m * std::cos(a), m * std::sin(a), z }, fall{ 0, 0, -11 * t * t };
        wwd_line(o, c + dir * (.35f * out) + fall, c + dir * (out + 3) + fall * 1.6f, 1 + 5 * t, thick, 0, t / life, t, seed + 97u * (uint32_t)i, 1 - 1.8f * t, .5f); }
}
void wwd_ring(rsx_five& o, V3 foot, V3 up_, float reach, float width, float high, float t, float life, V3 rgb, uint32_t seed)      /* the blow runs out through the road */
{ const float x = t / life; if (x >= 1) return; if (rsx_ring* r = more(o.ring, o.rings)) { a3(r->at, foot); a3(r->up, up_); r->radius = 2 + reach * (1 - std::exp(-3.6f * x)); r->width = width; r->high = high * (1 - x); r->strength = (1 - x) * (1 - .4f * x); r->age = t; a3(r->rgb, rgb); r->kind = 0; r->seed = seed | 1u; } }
/* The silk that one who is torn along draws behind him: ribbons that wind round his way and spread, bright at his car, so the eye goes with him to the crash; behind the crash they fall. */
void wwd_tail(rsx_five& o, const WwdWeb& w, int who, int ribbons, int steps)
{
    const WwdTug& q = w.tug[who]; const float gone = w.boom < 0 ? 0 : w.boom / .7f; if (q.n < 2 || gone >= 1) return; const float now = w.boom < 0 && w.car[who] ? w.snap : q.when[0]; const V3 here = w.boom < 0 && w.car[who] ? wwd_mid(w.car[who]) : q.path[0];
    const auto was = [&](float t) { V3 a = here; float ta = now; for (int i = 0; i < q.n; i++) { if (q.when[i] <= t) return q.path[i] + (a - q.path[i]) * ((t - q.when[i]) / std::fmax(ta - q.when[i], 1e-4f)); a = q.path[i]; ta = q.when[i]; } return a; };
    const float longest = w.car[who] && person(w.car[who]) ? .16f /* it ends before his own camera */ : WWD_TAIL, first = q.when[q.n - 1]; const V3 way = unit(flat(here - q.path[q.n - 1])), x{ way.y, -way.x, 0 };
    for (int k = 0; k < ribbons; k++) {
        const auto point = [&](float age) { const float t = now - age, an = 6.2832f * ((float)k + .5f * dice(w.seed, 500 + k)) / (float)ribbons + 7.5f * t, r = 2.2f + (7 + 6 * dice(w.seed, 520 + k)) * (age + (w.boom < 0 ? 0.f : w.boom)); return was(t) + x * (std::cos(an) * r) + V3{ 0, 0, std::sin(an) * r * .7f + .8f - (w.boom < 0 ? 0.f : 14 * w.boom * w.boom) }; };
        V3 a = point(0); for (int j = 1; j <= steps; j++) { const float u = (float)j / (float)steps, age = longest * u * (.55f + .45f * u); const bool last = now - age <= first; const V3 b = point(last ? now - first : age); const V3 over = unit(b - a) * .7f; /* the pieces lie a little over each other: no neck between them */ if (!wwd_line(o, a - over, b + over, 0, 1 - .55f * u, 0, .9f * gone, now, w.seed + 211u * (uint32_t)k, (1 - .65f * u) * (1 - gone), .3f)) return; if (last) break; a = b; } }
}
float wwd_bow(const WwdWeb& w)      /* how high the first shot arches, a share of its length: seen from behind her a straight strand is only a dot. Under a roof flat */
{ const Special* s = find(w.of); return s && wwd_of(*s).roof > 0 ? .015f : .085f; }
void wwd_draw(rsx_five& o)
{
    int uses = 0; for (const auto& w : s_wwd_webs) uses += w.on; for (const auto& e : s_wwd_eggs) uses += e.on; const bool many = uses > 4; const int loops = many ? 2 : 3;      /* the strands have to do for all of them */
    for (const auto& w : s_wwd_webs) if (w.on) {      /* first what everybody has to see: the strand itself */
        if (w.boom >= 0) continue; const V3 m = wwd_muzzle(w.of); const uint32_t a = w.car[0];
        if (w.tear >= 0) { if (w.t > WWD_LEAVES) { const float x = w.tear / WWD_LASHES; const V3 fall{ 0, 0, -7 * w.tear * w.tear }; wwd_line(o, w.from + fall, w.to + fall, 4 * w.tear, 1.7f, 0, .3f + .7f * x, w.t, w.seed, 1 - .7f * x * x, w.hit < 0 ? .3f : 1.f); if (w.hit >= 0) wwd_rays(o, w.c, many ? 4 : 9, 7, 24, .6f, w.tear, .8f, w.seed); } continue; }      /* both halves lash back to where they are held */
        if (w.hit < 0) { const float x = (w.t - WWD_LEAVES) / (WWD_HITS - WWD_LEAVES); if (x > 0) { const V3 e = m + (w.to - m) * lim(x, 0, 1); wwd_line(o, m, e, -wwd_bow(w) * len(e - m), 1.3f, .3f, 0, w.t, w.seed, 1); } continue; }
        if (!a) continue; if (w.tied < 0) { const V3 p = wwd_grab(a, m); wwd_line(o, p, m, (.02f - (wwd_bow(w) + .02f) * std::exp(-7 * w.hit) * std::cos(17 * w.hit)) * len(m - p), 1.3f, lim(w.hit * 2, 0, .6f), 0, w.t, w.seed, .4f + .6f * std::exp(-4 * w.hit)); continue; }
        const V3 far_ = wwd_apart(w), p = wwd_grab(a, far_), e = wwd_end(w, place(a)), q = m + (e - m) * lim(w.tied / WWD_FLINGS, 0, 1); const float t = w.snap >= 0 ? 1.f : smooth(w.tied / WWD_SNAPS), flee = std::fmax(w.flee[0], w.flee[1]) / WWD_FLEE;
        wwd_line(o, p, q, .11f * len(q - p) * (1 - t) * (1 - lim(flee * 2, 0, 1)), w.snap >= 0 ? 1.9f : 1.3f + .3f * t, std::fmax(t, lim(flee * 2, 0, 1)), .7f * lim(flee, 0, 1), w.t, w.seed, w.snap >= 0 ? 1.f : .3f + .7f * std::fmax(t * t, std::exp(-5 * w.tied)));
        if (w.snap >= 0 && w.snap < .6f) for (int i = 0; i < 2; i++) if (w.car[i] && (!i || !w.road)) wwd_rays(o, w.hit_at[i], many ? 3 : 7, 6, 17, .5f, w.snap, .6f, w.seed + 71u * (uint32_t)i);      /* what held him to the road bursts */
        if (w.road && w.tied > WWD_FLINGS) { const float x = smooth((w.tied - WWD_FLINGS) / .15f); for (int i = 0; i < (many ? 4 : 7); i++) { const float an = 6.2832f * ((float)i + .6f * dice(w.seed, 400 + i)) / (many ? 4.f : 7.f), l = (5 + 4 * dice(w.seed, 420 + i)) * x; wwd_line(o, w.at + V3{ 0, 0, 1.6f }, w.at + V3{ std::cos(an) * l, std::sin(an) * l, .25f }, .3f, .5f, t, 0, w.t, w.seed + 53u * (uint32_t)i, .3f + .7f * t); } } }      /* where it sits in the road: a star of threads */
    for (const auto& w : s_wwd_webs) if (w.on && w.boom >= 0) {      /* the crash: silk in all directions, the road goes up; as big with one as with two */
        const bool again = std::any_of(s_wwd_webs, s_wwd_webs + (&w - s_wwd_webs), [&](const WwdWeb& q) { return q.on && q.boom >= 0 && std::fabs(q.boom - w.boom) < .25f && len(q.c - w.c) < 25; });      /* (the same for two crashes) */
        if (w.low && !again) { wwd_ring(o, w.foot, w.up_, w.road ? 54.f : 42.f, w.road ? 7.f : 5.5f, w.road ? 3.f : 1.9f, w.boom, .95f, V3{ 1.3f, 1.7f, 2.6f }, w.seed + 3);
            if (rsx_column* r = more(o.column, o.columns)) { const float x = w.boom / WWD_FLIES; a3(r->at, w.foot); r->radius = (w.road ? 4.5f : 3.4f) + 3.5f * x; r->high = (w.road ? 46.f : 34.f) * (1 - std::exp(-7 * w.boom)); r->strength = (1 - x) * (1 - x); r->age = w.boom; a3(r->rgb, V3{ 1, 1, 1 }); r->kind = 1; r->seed = w.seed | 1u; } }
        wwd_rays(o, w.c, many ? 9 : 18, 16, w.road ? 46.f : 40.f, .7f, w.boom, WWD_FLIES, w.seed); }
    for (auto& e : s_wwd_eggs) if (e.on && !(e.phase == 0 && e.t < WWD_LOBS)) if (rsx_swarm* r = more(o.swarm, o.swarms)) {
        const bool egg = e.phase < 2; r->seed = e.seed; r->left = e.blow ? e.left * lim(1 - e.since / .18f, 0, 1) : e.phase == 4 ? e.left * lim(1 - e.since / .7f, 0, 1) : e.left; r->state = egg ? 0 : e.phase - 1; r->age = egg ? e.t : e.phase == 2 ? e.since : e.t; a3(r->at, egg ? e.now_ : e.run); a3(r->egg, egg ? e.now_ : e.at);
        r->big = egg ? .5f + .95f * smooth((e.t - WWD_LOBS) / (.4f * e.fly)) : 1.4f; r->burst = e.blow ? e.since + .001f : 0; const float bite = e.since < .5f ? 0 : std::exp(-7 * (e.since - .5f * std::floor(e.since * 2)));
        r->glow = e.phase == 0 ? .5f + .25f * std::sin(e.t * 19) : e.phase == 1 ? .6f + .4f * lim(e.since / WWD_LIES, 0, 1) : e.phase == 2 ? .55f : e.phase == 3 ? std::fmax(.25f * bite, wwd_glows(e)) : e.blow ? 1.f : .4f;
        if (e.phase >= 3) { const uint32_t v = e.him && alive(e.him) ? e.him : 0; if (v) { const Hull h = hull(v); a3(r->car, wwd_mid(v)); a3(r->x, side(v)); a3(r->y, front(v)); a3(r->half, h.half); } else if (e.blow) { a3(r->car, e.box[0]); a3(r->x, e.box[1]); a3(r->y, e.box[2]); a3(r->half, e.box[3]); } r->climbed = e.sit; } }
    for (const auto& e : s_wwd_eggs) if (e.on) {
        if (e.phase == 0 && e.t >= WWD_LOBS && !e.rear) { const float x = (e.t - WWD_LOBS - .3f) / .5f; if (x < 1) { const V3 m = wwd_muzzle(e.of); wwd_line(o, m, e.now_, .05f * len(e.now_ - m), .45f, .1f, x, e.t, e.seed + 7, .7f, .25f); } }      /* the thread it hangs on tears */
        if (e.phase == 3 && e.him && alive(e.him)) { const float x = e.since / WWD_GNAW, soon = lim(e.since - (WWD_GNAW - 1), 0, 1); wwd_coat(o, e.him, (.15f + .85f * lim(x * 1.2f, 0, 1)) * std::fmax(e.left, .3f) * e.sit, e.since, e.seed, wwd_glows(e)); wwd_wraps(o, e.him, lim(e.since / 3.5f, 0, 1), 0, soon, e.since, e.seed + 11, .26f, .15f + .6f * soon, loops); }      /* they spin him in */
        if (e.phase == 3 && e.low) for (int k = 0, n = (int)wwd_beats(e.since); k < (many ? 0 : person(e.him) ? 1 /* close to his own eyes one is enough */ : 2) && n - k >= 0; k++) {      /* each beat of their heart runs out over the road under him */
            const float t = e.since - wwd_beat_at((float)(n - k)), x = t / .6f; if (x >= 1) break; if (o.rings >= RSX_FIVE_RINGS - 6) break; if (rsx_ring* r = more(o.ring, o.rings)) { a3(r->at, e.foot); a3(r->up, e.up_); r->radius = 5 + 19 * (1 - std::exp(-3 * x)); r->width = 1.7f; r->high = .1f; r->strength = (1 - x) * (.35f + .65f * lim(e.since / WWD_GNAW, 0, 1)) * std::fmax(e.left, .35f) * e.sit; r->age = t; a3(r->rgb, V3{ 3.4f, .20f, .10f }); r->kind = 0; r->seed = (e.seed + 131u * (uint32_t)(n - k)) | 1u; } }
        const bool again = std::any_of(s_wwd_eggs, s_wwd_eggs + (&e - s_wwd_eggs), [&](const WwdEgg& q) { return q.on && q.blow && std::fabs(q.since - e.since) < .25f && len(q.box[0] - e.box[0]) < 25; });      /* two that burst on one car at the same moment: one pillar, one ring */
        if (e.blow) { if (e.low && !again) { wwd_ring(o, e.foot, e.up_, 42, 6, 1.7f, e.since, .85f, V3{ 3.8f, .34f, .18f }, e.seed + 3);
                if (rsx_column* c = more(o.column, o.columns)) { const float x = e.since / .9f, big = person(e.him) ? 1.f : 1.7f /* twice as high, to be seen from 120 ft; round his own car it stays as slim as it was */; a3(c->at, e.foot); c->radius = big * (5 - 2.5f * lim(x, 0, 1)); c->high = 24 + 80 * (1 - std::exp(-9 * e.since)); c->strength = x < 1 ? (.65f + .35f * e.left /* a third of them left: still a pillar */) * (1 - x) * (1 - .6f * x) : 0; c->age = e.since; a3(c->rgb, V3{ 3.2f, .35f, .22f }); c->kind = 0; c->seed = e.seed | 1u; if (x >= 1) o.columns--; } }
            wwd_rays(o, e.box[0], many ? 8 : 16, 28, 84, person(e.him) ? .6f : 1.15f, e.since, 1.1f, e.seed); } }
    for (const auto& w : s_wwd_webs) if (w.on && w.boom < 0 && w.tear < 0 && w.hit >= 0) {
        const float t = w.snap >= 0 ? 1.f : .5f * smooth(w.tied / WWD_SNAPS), g = w.snap >= 0 ? .8f : .15f; if (w.car[0]) { wwd_coat(o, w.car[0], .75f * smooth(w.hit / .6f), w.hit, w.seed + 5); wwd_wraps(o, w.car[0], w.hit / .35f, 0, t, w.hit, w.seed + 5, .4f, g, loops); }
        if (!w.road && w.car[1] && w.tied > WWD_FLINGS) { wwd_coat(o, w.car[1], .75f * smooth((w.tied - WWD_FLINGS) / .6f), w.tied, w.seed + 6); wwd_wraps(o, w.car[1], (w.tied - WWD_FLINGS) / .35f, 0, t, w.tied, w.seed + 6, .4f, g, loops); } }
    for (const auto& w : s_wwd_webs) if (w.on && w.snap >= 0 && w.tear < 0) for (int i = 0; i < 2; i++) wwd_tail(o, w, i, many ? 2 : 4, many ? 3 : 5);
    for (const auto& q : s_wwd_shreds) if (q.v && alive(q.v)) {      /* what is left on them, and loose ends in the wind */
        const float t = 1 - q.left / q.all; wwd_coat(o, q.v, .8f * (1 - t), t * q.all, q.seed + 5); if (!many) wwd_wraps(o, q.v, 1, .15f + .85f * t, 0, t * q.all, q.seed + 5); const Hull h = hull(q.v); const V3 u = speed(q.v); const float l = lim(len(u) * .08f, 2, 9);
        for (int i = 0; i < (many ? 2 : 4); i++) { const V3 on = h.mid + V3{ (i & 1 ? .9f : -.9f) * h.half.x, (i & 2 ? .6f : -.8f) * h.half.y, .8f * h.half.z }, a = out_there(q.v, wwd_deck(q.v) ? wwd_on_deck(on) : on); const float w = t * q.all * (9 + (float)i) + (float)i; wwd_line(o, a, a - unit(u + V3{ 0, 0, 2 }) * l + side(q.v) * (.9f * std::sin(w)) + V3{ 0, 0, .7f * std::sin(1.7f * w) }, .5f, .34f, 0, t, t * q.all, q.seed + 13u * (uint32_t)i); } }
}
void wwd_gone(Game& f, uint32_t v)
{
    wwd_fold_gone(f, v);
    for (auto& q : s_wwd) if (q.v == v) { wwd_shut(f, v, (uint32_t)(&q - s_wwd)); q = Wwd{}; } for (auto& q : s_wwd_shreds) if (q.v == v) q = WwdShred{};
    for (auto& w : s_wwd_webs) if (w.on) { if (w.of == v) { wwd_hush(f, w); w = WwdWeb{}; } else for (int i = 0; i < 2; i++) if (w.car[i] == v) w.car[i] = 0, w.who[i] = 0; }
    for (auto& e : s_wwd_eggs) if (e.on) { if (e.of == v) { hush(f, wwd_point(e)); e = WwdEgg{}; } else if (e.him == v) e.him = 0, e.prey = 0; }
}
float wwd_locked(const Special& s) { return s.st == WWD_SHOT ? lim(s.t / WWD_HITS, 0, 1) : s.st == WWD_HIT ? 1.f : -1.f; }
bool wwd_worth(Game&, const Special&, const Man&, const Sight& o, int next, float& hold)
{
    hold = 0; const float comes = -dot(o.vel, o.way); if (next == 2) return o.c < -.85f && o.l > 18 && o.l < 75 && comes > 15 && std::fabs(o.r.z) < 10;      /* he follows her: the egg drops in his way */
    if (wwd_shield(o.v)) return false; return next == 1 ? o.c > .4f && o.l > 30 && o.l < WWD_EGG_FAR - 10 && o.off < 40 && std::fabs(o.r.z) < 25 : o.c > .4f && o.l > 20 && flees(o) < WWD_FAR - 15;
}
constexpr Kind WWD_KIND = {
    .says = "White Widow", .ready = WWD_READY, .reach = WWD_FAR,
    .has = wwd_has, .enter = wwd_enter, .tick = wwd_tick, .input = wwd_input, .aim = wwd_aim, .word = wwd_word, .may = wwd_may, .placed = wwd_placed, .runs_on = wwd_runs_on,
    .off = wwd_off, .follows = 0, .look = wwd_look, .late = wwd_late, .locked = wwd_locked, .free_shot = 2, .drawn = wwd_drawn,
    .on = wwd_on, .draw = wwd_draw, .gone = wwd_gone, .prepare = [] { rsx_live_draw_five_prepare(); rsx_live_draw_quakes_prepare(); },
    .worth = wwd_worth, .rest = 1.4f };

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ---- Spectre, 931: Dead Ringer and Ghost Ride (part of tm_newcars_special.cpp) ---- our notes 5 says what they shall be.
 *   Dead Ringer   (main) a ghost of his own car drives out of him, hunts one enemy through walls and hills, slides into his car, steers it for 1.6 s, drives up out of his roof, turns over and comes down on him: 15 + 40.
 *   Ghost Ride    (alternate) for 3.5 s he is the ghost himself, 15 % faster: shots and cars go through him, whoever he drives through loses 30, once: ice bursts round him, he is white with frost for 1.5 s, and his ghost is torn along for a moment.
 * WHO DECIDES. The PC of Spectre's driver: that he fires, at whom, whom the ghost has met, when it leaves him, whom he has driven through, when he is solid again. Every PC moves its own picture of the ghost by its own clock; a hit is taken
 * on the PC of the victim when the word comes (state and victim, message 0x5B), and only there his car is steered. A state that opens with a word lost is said again quickly in its first third of a second.
 * The ghost is a thing of its own (SpeGhost): its last blow falls although the use is over. Everything goes by seconds, never by pictures. */
constexpr bool SPE_READY = true;
constexpr const char *SPE_MAIN = "Dead Ringer", *SPE_ALT = "Ghost Ride";      /* the line that names a hit */
enum { SPE_GHOST = 0x17 /* the ghost leaves him; word: its prey, or 0 */, SPE_INSIDE = 0x18 /* it is in somebody's car; word: the victim */, SPE_CRASH = 0x19 /* it comes down on him; word: the victim */, SPE_RIDE = 0x1A /* he is the ghost himself */, SPE_THROUGH = 0x1B /* he drives through somebody; word: the victim */ };
/* The numbers to play with: feet, seconds, points. */
constexpr float SPE_REACH = 320, SPE_OUT = .2f /* it drives out of him */, SPE_LIFE = 4, SPE_STRAIGHT = 300 /* with nobody to hunt */, SPE_IN = 15, SPE_DOWN = 40, SPE_HOLD = 1.6f, SPE_LANDS = .7f, SPE_HIGH = 17 /* over his roof before it turns over */,
                SPE_PULL = 1.45f /* radians a second to the side; half of it against his hands */, SPE_RIDE_TIME = 3.5f, SPE_RIDE_FLICKERS = 3, SPE_RIDE_DMG = 30, SPE_RIDE_QUICK = 1.15f, SPE_RIDE_MOST = 3 /* so long after its end he may still be inside somebody */;
/* How the ghost drives (12-30: it was 160, less than who drives away from it; a car with its turbo on does 235 to 305). At 60 pictures a second it goes 5.5 to 7.5 ft from one to the next, a car is 17 ft long: one still sees a car. */
constexpr float SPE_FAST = 330, SPE_CATCH = 125 /* so much faster than who flees from it, and than he who sent it */, SPE_MOST = 450, SPE_LEAP = 170 /* so much faster than he it leaves him */, SPE_SLOW = 60 /* while it turns round */,
                SPE_GRIP = 860 /* ft/s a second to the side: 150 degrees a second at full speed, a circle of 127 ft */, SPE_SPIN = 5.5f /* radians a second at most: slow, it slides round on 11 ft */, SPE_GAINS = 700, SPE_BRAKES = 1200;
/* His own parts, in the car's space (x right, y front, z up, origin 3.5 ft over the road), from Spectre.blend: game = (3.61 Y, -3.61 (X - middle), 3.61 Z - 3.5). Until his body is there the lender's stands in their place. */
constexpr V3 SPE_LAMP{ 2.26f, 8.12f, -1.55f } /* the middle of the pair of front lamps on the right side; left: x turned round */, SPE_TAIL{ 1.8f, -8.6f, -1.24f }, SPE_WHEEL{ 3.1f, 4.6f, -3.5f } /* where a front tire stands on the road; the rear ones: y -5.0 */, SPE_HALF{ 3.96f, 8.72f, 2.36f };
constexpr V3 SPE_ICE{ .32f, .74f, 1.7f };      /* the light of all of it */
/* What one sees of it from 60 to 130 ft away, and behind the own car: only for the eye, no rule asks for these. */
constexpr float SPE_FROZEN = 1.5f /* so long frost lies on a car */, SPE_DARK = 1 /* and his lamps are out */, SPE_RIP = .9f /* a ghost that is torn out of somebody goes along so long */, SPE_PILLAR = 1.35f /* the column of cold light where a ghost comes down */, SPE_TALL = 115 /* its height */,
                SPE_WATCH_IN = .5f, SPE_WATCH_FROM = -.1f /* the view goes to him who is hit: so long after the ghost has left his roof .. */, SPE_WATCH_TO = .9f /* .. until then: the ghost comes down at .7 */, SPE_WATCH_OUT = .5f /* 1.5 s in all */;

/* Frost, snow, a burning lamp, shards of ice: rows of the program's particle tables that nobody uses (74 to 77: wishes_ground.md). */
constexpr uint32_t SPE_FROST = 0x74, SPE_SNOW = 0x75, SPE_GLINT = 0x76, SPE_SHARDS = 0x77;
constexpr Look SPE_LOOKS[] = {
    { SPE_FROST,  0x51, 0, { 18, 40 }, 1.5f, {  0, 160 }, { .02f, .12f }, .2f,  { .3f, 1.8f }, { 1.5f, 3.2f }, .02f, .055f, .003f, 60, { 0x88C0FF00, 0x88C0FF60, 0x80B8FF54, 0x78B0FF44, 0x70A8FF34, 0x68A0FF24, 0x6098FF14, 0x5890FF00 } },
    { SPE_SNOW,   0x8E, 0, { 10, 24 }, 4,    {  0, 360 }, { .15f, .7f },  .55f, { 1, 4 },      { .06f, .12f }, -1, -1, -1,   255,  { 0xC0E4FFFF, 0xA0D4FFFF, 0x80C0FFFF, 0x68ACFFE0, 0x5498FFC0, 0x4488FF98, 0x3878FF60, 0x2C68FF20 } },
    { SPE_GLINT,  0x0D, 0, {  3,  4 }, .8f,  {  0,   0 }, { 0, 0 },       1,    { 0, .08f },   { 1.1f, 1.5f }, -1, .02f, -1,  255,  { 0xD8F0FFFF, 0xB8E0FFFF, 0x98D0FFFF, 0x80C0FFFF, 0x68B0FFE0, 0x54A0FFB0, 0x4490FF70, 0x3480FF20 } },
    { SPE_SHARDS, 0x8E, 2, { 12, 30 }, 32,   {  0, 360 }, { .7f, 2.6f },  .2f,  { 3, 9 },      { .10f, .28f }, -1, -1, -1,   36 /* they all begin at once: more of it is one white picture */,  { 0xD8F0FFFF, 0xB0DCFFFF, 0x88C4FFFF, 0x6CB0FFF0, 0x549CFFD0, 0x4488FFA0, 0x3478FF60, 0x2868FF20 } } };
void look_row(const Look& k);
void spe_looks() { constexpr uint32_t mark = 0xF7CD78u + 0x58u * SPE_GLINT + 8; if (rf(mark) == SPE_LOOKS[2].life[0] && rf(mark + 8) == SPE_LOOKS[2].rate) return; for (const Look& k : SPE_LOOKS) look_row(k); }

enum { SPE_NONE, SPE_HUNTS, SPE_SITS, SPE_FALLS, SPE_THROWN /* a shield does not let it in */, SPE_FADES };
struct SpeGhost {      /* a ghost of his car */
    int is; uint32_t host /* handle: whose car it is in */, seed; float age, t /* of the phase */, v, top /* at least so fast on a free road */, yaw, lean, climb, there, torn, look, fall, spin, dist;
    V3 at, x, y, z, was, from /* where the phase began */, go /* its speed when nobody steers it */; bool struck /* the first points are taken */, blown, soft; float pull, eye; int gas;      /* on the victim's PC: which way it steers him, until it looks again, may it step on the gas */
};
struct SpeTrack { V3 p[24], s[24]; int n; float age, rest; };      /* the way of the tires on the road, the newest first, and to the side there */
struct Spe {
    uint32_t v; int said; SpeGhost g; SpeTrack track; float wait /* until the ghost comes out */; bool starts, rides; float ride, there /* 1 he is solid */, want, clap, top; uint32_t had /* by player: he has gone through them */, next[4]; int nnext; float hold, clear;
    uint32_t body /* a second picture of his car, while the renderer has no ghosts of its own */, light[2], tone; float flash; V3 flash_at; bool mist, hid; uint8_t views[3] /* in which views he and the two in him were drawn before we hid them; 0: not hidden */;
    bool bare, plain;      /* the renderer has no room for his own ghost (then half of him stays to be seen), for the one that hunts */
    uint32_t him; float out, along, watch, swing; bool sees; float room, close, looks, nigh;      /* whose car the ghost is in; the view of who drives him: with the ghost that leaves him, with himself as the ghost, to the one who is hit (0..1 each); where that one is, radians to the left of straight ahead; is he to be seen at all; so far it may turn before a wall is in the way, and so much of its distance is free there; until it looks again; the distance now */
} s_spe[SLOTS];
struct SpeStar { V3 at, up; float t, size; uint32_t seed; } s_spe_star[16];     /* frost that runs out over the road */
struct SpeChill {      /* who has frost on him: one a car */
    uint32_t v, seed; float t, next, from, most /* 0..1 of him is white: from .. to */, grows, last /* s: until it is white, until it has thawed */, dark /* so long his lamps are out */; bool pale /* he is half a ghost himself */; uint8_t lamps /* those that we put out */;
} s_spe_chill[SLOTS];
struct SpeRip { uint32_t of, seed; float t, side_; V3 at, x, y, z /* whom it is torn out of, as he stood */, goes /* his speed */, end, away; } s_spe_rip[8];      /* a ghost that he tears out of somebody and drags along */
struct SpePillar { uint32_t v, seed; V3 at; float t, hit /* since the ghost came down; below 0: not yet */; } s_spe_pillar[8];
Spe& spe_of(const Special& s) { Spe& q = s_spe[slot_of(s)]; if (q.v != s.veh) { q = Spe{}; q.v = s.veh; q.there = q.want = 1; } return q; }

bool spe_has(int st) { return st >= SPE_GHOST && st <= SPE_THROUGH; }
uint32_t spe_word(const Special& s, uint32_t type) { return type == T_WIND ? five_text(SPECTRE, spe_of(s).said) : 0; }
/* Points: only by this, on every PC the same moment, and only for a hit that the owner's PC has said. */
void spe_hurt(Game& f, uint32_t from, uint32_t v, int what, float points, V3 at) { if (Special* s = find(from)) spe_of(*s).said = what; five_words(SPECTRE, SPE_MAIN, SPE_ALT); hurt(f, from, v, T_WIND, points, at); }
/* The nearest one to a place, walls or not: what hunts him goes through them. */
uint32_t spe_nearest(uint32_t me, V3 p, float reach) { uint32_t e = 0; each_car([&](uint32_t v) { if (!enemy(me, v)) return; if (const float l = len(place(v) - p); l < reach) reach = l, e = v; }); return e; }
uint32_t spe_aim(Game&, const Special& s, bool alt, bool) { return alt ? 0 : spe_nearest(s.veh, place(s.veh), SPE_REACH); }
bool spe_may(Game& f, Special& s, int st, uint32_t target)      /* a message says so */
{ const uint32_t v = target ? object(f, target) : 0; return st < SPE_GHOST || !target || (v && v != s.veh && (enemy(s.veh, v) || !alive(v))); }
bool spe_runs_on(int was, int st) { return (was >= SPE_GHOST && was <= SPE_CRASH && st >= SPE_GHOST && st <= SPE_CRASH) || (was >= SPE_RIDE && was <= SPE_THROUGH && st >= SPE_RIDE && st <= SPE_THROUGH); }

/* ---- what is drawn of a car ---- */
/* The drawn object: +8 how much of it is there (the program lets its wrecks fade with it; seen in the game: from .5 up he is solid, at .05 there is nothing left), +0xC in which views (none: neither picture nor shadow; the people in him are objects of
 * their own). Nothing of the rules asks for these two, so he is alive, is hit and stands on the road as before. */
constexpr uint32_t SPE_O_THERE = 8, SPE_O_VIEWS = 0xC, SPE_O_IS = 0xF;
float spe_share(float there) { return there >= .995f ? 1.f : .05f + .45f * lim(there, 0, 1); }
void spe_hide(uint32_t at, uint8_t& was, bool off) { const uint8_t m = vm_read8(at); if (off) { if (m) was = m, vm_write8(at, 0); } else if (was) { if (!m) vm_write8(at, was); was = 0; } }
void spe_see(Spe& q, float there)      /* 1 as he is, 0 nothing of him, nor of who sits in him */
{
    const uint32_t v = q.v;
    const uint32_t o = body(v); if (!o) return; const bool none = there < .02f; wf(o + SPE_O_THERE, none ? 0.f : spe_share(there)); spe_hide(o + SPE_O_VIEWS, q.views[0], none); int n = 0;
    for (const uint32_t who : { rd(v + 0x150u), rd(v + 0x218u) }) { n++; if (const uint32_t p = who ? rd(who + 0x54u) : 0) if (const uint32_t i = rd(p + 8)) spe_hide(i + SPE_O_VIEWS, q.views[n], there < .5f); }
}
/* While the renderer has no ghosts (rsx_five.h), or no room for one more, a second object with the look of his own car stands for one: half there, in the colour of ice. */
constexpr uint32_t SPE_O_LEFT = 0x0172966Au, SPE_O_SCENE = 0x00F51B10u;
void spe_no_body(Game& f, uint32_t& o) { if (o && rd(SPE_O_SCENE)) f.go(0x3B6294u, { rd(SPE_O_SCENE) + 0x1D0u, o }); o = 0; }
void spe_body(Game& f, uint32_t& o, uint32_t like, const SpeGhost& g, float there, bool plain)
{
    if ((s_five_seen && !plain) || there <= .02f || !like || !rd(like)) { if (o) vm_write8(o + SPE_O_VIEWS, 0); return; }
    if (!o) { if (!rd(SPE_O_SCENE) || vm_read16(SPE_O_LEFT) < 24) return; o = f.go(0x3B6264u); if (!o) return; }
    if (rd(o) != rd(like)) { f.go(0x9A2020u, { o, rd(like) }); wf(o + 0x5C, rf(like + 0x5C)); vm_write8(o + SPE_O_IS, (uint8_t)((vm_read8(o + SPE_O_IS) | 0x80u) & ~0x60u)); }
    vm_write8(o + SPE_O_VIEWS, 0xFF); wf(o + SPE_O_THERE, spe_share(std::fmin(there, .99f))); wv(o + 0x10, g.x); wv(o + 0x20, g.y); wv(o + 0x30, g.z); wv(o + 0x40, g.at, 1);
}
void spe_lamp(Game& f, uint32_t& l, V3 at, V3 rgb, float reach) { if (!l) { if (!(l = f.go(0x68A120u))) return; wf(l + 0x1C, reach); f.go(0x689DA0u, { l }); } wv(l, at, 1); wv(l + 0x10, rgb, reach); }
void spe_dark(Game& f, uint32_t& l) { if (l) f.go(0x68A1B8u, { l }); l = 0; }

/* ---- the ghost ---- */
uint32_t spe_matrix(const Special& s) { return PLACE + 0x40u * slot_of(s); }
V3 spe_at(const SpeGhost& g, V3 p) { return g.at + g.x * p.x + g.y * p.y + g.z * p.z; }
void spe_phase(SpeGhost& g, int is) { g.is = is; g.t = 0; g.from = g.at; g.eye = 0; g.torn = 0; }
void spe_star(V3 at, V3 up_, float size, uint32_t seed) { SpeStar* s = &s_spe_star[0]; for (auto& i : s_spe_star) if (i.t > s->t || !i.size) { s = &i; if (!i.size) break; } *s = { at, up_, 0, size, seed }; }
void spe_burst(Game& f, uint32_t who, V3 at, V3 up_, float size, uint32_t seed)      /* a blow of cold: light, shards, a star of frost on the road */
{
    Ground g; V3 road = at; if (ground(f, at, 12, g)) { road.z = g.z + .1f; spe_star(road, up_, size, seed); }
    if (size > 20) puff(f, 0x12, at, .025f * size); puff(f, 0x0D, at, .06f * size); puff(f, SPE_SHARDS, at, .05f * size); puff(f, SPE_SHARDS, road + V3{ 0, 0, 1 }, .035f * size); (void)who;
    if (!s_five_seen) { const uint32_t p = five_point(SPECTRE, seed % 9u); wv(p, road + up_ * .5f, 1); f.go(0x5A3340u, { p, 0, hi(road), lo(road), hi(up_), lo(up_, 0), 0, 3 }, { size * 1.2f, size * 3 }); }
}
/* The lamps of a car (seven records of 0x70 at +0xAAD0, loader.md 7; the first four are head and brake lights): "broken" is set, as when one is shot, and taken back. */
void spe_lamps(SpeChill& c, bool out)
{ if (!c.v || copter(c.v)) return; for (uint32_t i = 0; i < 4; i++) { const uint32_t at = c.v + 0xAAE0u + 0x70u * i; if (out) { if (!rd(at)) wr(at, 0x01000000u), c.lamps |= (uint8_t)(1u << i); } else if (c.lamps >> i & 1u && rd(at) == 0x01000000u) wr(at, 0); } if (!out) c.lamps = 0; }
float spe_white(const SpeChill& c) { return (c.from + (c.most - c.from) * smooth(c.t / c.grows)) * (1 - smooth((c.t - c.last + .7f) / .7f)); }      /* how much of him */
void spe_thaws(SpeChill& c) { spe_lamps(c, false); if (c.pale && c.v && body(c.v)) wf(body(c.v) + SPE_O_THERE, 1); c = SpeChill{}; }
void spe_chills(uint32_t v, float most, float grows, float last, float dark, bool pale)      /* frost on him; if he has some, it goes on from there */
{
    if (!v || !alive(v)) return; SpeChill* c = nullptr; for (auto& i : s_spe_chill) if (i.v == v) c = &i; if (!c) for (auto& i : s_spe_chill) if (!i.v) { c = &i; break; } if (!c) return;
    const float is = c->v ? spe_white(*c) : 0; const uint32_t seed = c->v ? c->seed : player(v) * 7331u + 3u; spe_thaws(*c); c->v = v; c->seed = seed; c->from = is; c->most = std::fmax(most, is); c->grows = grows; c->last = last; c->dark = dark; c->pale = pale; if (dark > 0) spe_lamps(*c, true);
}
/* A tall column of cold light where a ghost comes down: thin as long as it is over his roof, then it shoots up. The driver who fired sees it from everywhere. */
void spe_pillar(uint32_t v, V3 at, uint32_t seed) { SpePillar* p = &s_spe_pillar[0]; for (auto& i : s_spe_pillar) if (!i.seed) { p = &i; break; } else if (i.t > p->t) p = &i; *p = { v, seed | 1u, at, 0, -1 }; }
/* It is torn out of him: from where he stands to a place ahead of the one who drives through him and to the side, where his driver sees it; it turns over and comes apart. */
V3 spe_round(V3 v, V3 k, float a) { const float c = std::cos(a), s = std::sin(a); return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c)); }
void spe_rips(uint32_t me, uint32_t v, uint32_t seed) { SpeRip* r = &s_spe_rip[0]; for (auto& i : s_spe_rip) if (!i.seed) { r = &i; break; } else if (i.t > r->t) r = &i; *r = { me, seed | 1u, 0, dot(place(v) - place(me), side(me)) < 0 ? -1.f : 1.f, place(v) + V3{ 0, 0, .3f }, side(v), front(v), up(v), speed(v), place(v), speed(v) }; }
V3 spe_ripped(const SpeRip& r)      /* where it is */
{
    const uint32_t me = r.of; const float t = r.t; if (!me) return r.end; const V3 with = place(me) + flat(front(me)) * (15 - 5 * t) + flat(side(me)) * (r.side_ * (6.5f + 3 * t)) + V3{ 0, 0, 1.8f + 6.5f * t * t }; const float k = smooth(t / .24f); return (r.at + r.goes * t) * (1 - k) + with * k;
}
/* The road under it: from picture to picture along its slope; where there is none (it is in a house, in a hill) or its prey stands on another height it goes straight there. */
void spe_drives(Game& f, Special& s, Spe& q, float d)
{
    SpeGhost& g = q.g; const uint32_t e = object(f, s.target), prey = s.target && e && alive(e) && !ghost(e) ? e : 0; const V3 r = prey ? place(prey) - g.at : flat(g.y) * 200, go = prey ? speed(prey) : V3{}; const float off_ = dot(go, unit(flat(r))) /* so fast he flees from it */, top = lim(off_ + SPE_CATCH, g.top, SPE_MOST);
    float in = len(r) / top; in = lim(len(r + go * in) / top, 0, .7f); const V3 w = r + go * in; const float l = len(flat(w)) + .01f;      /* it drives to where he will be */
    float by = prey ? std::atan2(w.x, w.y) - g.yaw : 0; by -= 6.28319f * std::round(by / 6.28319f); const float can = std::fmin(SPE_SPIN, SPE_GRIP / std::fmax(g.v, 1.f)), turn = lim(by, -can * d, can * d); g.yaw += turn; const float rate = d > 0 ? turn / d : 0; g.lean += (lim(rate * .22f, -.7f, .7f) - g.lean) * lim(9 * d, 0, 1);
    /* The circle through the place where he will be: no faster than its grip holds on it, so whoever is behind or beside it is not circled for ever. It brakes and slides round. Who flees takes that place along: then so much faster. */
    const bool behind = std::fabs(by) > 1.571f; const float circle = l / (2 * (behind ? 1.f : std::sin(std::fabs(by))) + .001f), holds = std::fmin(.8f * SPE_SPIN * circle, std::sqrt(.8f * SPE_GRIP * circle)); float want = !prey ? g.top : behind ? SPE_SLOW : lim(holds + std::fmax(off_, 0.f), SPE_SLOW, top);
    if (prey && !own(s.veh)) want = std::fmin(want, std::fmax(off_, 0.f) + 30 + 14 * std::fmax(len(r) - 14, 0.f));      /* another PC says whom it meets: here it stays with him until that word is there, and does not shoot past */
    g.v += lim(want - g.v, -SPE_BRAKES * d, SPE_GAINS * d);
    const V3 way{ std::sin(g.yaw), std::cos(g.yaw), 0 }; g.was = g.at; const float step = g.v * d, quick = std::fmax(1.f, g.v / 160) /* up and down it is as quick as ahead */; V3 p = g.at + way * step; g.dist += step;
    const float steep = prey ? w.z / l : 0; const bool line = prey && (l < 70 * quick || std::fabs(steep) > .3f || std::fabs(w.z) > 45); Ground h; const bool road = ground(f, p, 22, h) && !h.moves && h.up > .5f && h.z + 3.5f - p.z < 5.5f + .5f * step; float z = p.z; g.soft = !road;
    if (line) z += lim(w.z * lim(step / l * 1.6f, 0, 1), -90 * quick * d, 90 * quick * d); else if (road && h.z + 3.5f > p.z - 3) z += (h.z + 3.5f - z) * lim(22 * quick * d, 0, 1); else if (road || !prey) { g.fall += 60 * quick * d; z -= g.fall * d; if (road && z < h.z + 3.5f) z = h.z + 3.5f; } else z += lim(w.z * lim(step / l, 0, 1), -40 * quick * d, 40 * quick * d);      /* over a drop it falls slowly, like a thing without weight */
    if (line || (road && z <= h.z + 3.6f)) g.fall = 0; if (road && z < h.z + 3.3f) z = std::fmin(h.z + 3.3f, std::fmax(z, p.z + std::fmax(step, 1.f))) /* up a step of the road in two pictures, not in one */; const float slope = step > .001f ? (z - g.at.z) / step : 0; p.z = z; g.at = p; g.climb += (lim(slope, -1.2f, 1.2f) - g.climb) * lim(12 * quick * d, 0, 1);
    const V3 y = unit(V3{ way.x, way.y, g.climb }), across = unit(cross(y, V3{ 0, 0, 1 })), z0 = cross(across, y); const float c = std::cos(g.lean), k = std::sin(g.lean); g.y = y; g.x = across * c - z0 * k; g.z = z0 * c + across * k;
}
/* In his car: the two do not quite cover each other, and it shakes. */
void spe_sits(SpeGhost& g, uint32_t v)
{
    const float t = g.t, a = .10f * std::sin(9.1f * t) + .05f * std::sin(23 * t), b = .11f * std::sin(7.3f * t + 1), c = .07f * std::sin(12 * t + 2); const V3 x = side(v), y = front(v), z = up(v); const V3 at = place(v) + x * (.75f * std::sin(6.7f * t)) + y * (.6f * std::sin(5.1f * t + 1)) + z * (.45f + .35f * std::sin(8.3f * t));
    const V3 y2 = unit(y + x * a + z * c), x2 = unit(cross(y2, unit(z + x * b))), z2 = cross(x2, y2); const float u = 1 - lim(t / .14f, 0, 1), k = 1 - u * u /* it comes in as fast as it drove */; g.at = g.from * (1 - k) + at * k; if (k >= 1) g.at = at; g.x = x2; g.y = y2; g.z = z2;
}
/* Up out of his roof, over, and down on him. */
void spe_falls(SpeGhost& g, uint32_t v)
{
    const V3 x = v ? side(v) : g.x, y = v ? front(v) : g.y, z = v ? up(v) : g.z, base = v ? place(v) : g.from; const float u = lim(g.t / SPE_LANDS, 0, 1), high = u < .5f ? SPE_HIGH * std::sin(3.14159f * u) : SPE_HIGH - (SPE_HIGH - 4.6f) * (u - .5f) * (u - .5f) * 4, a = 3.14159f * smooth(lim((u - .08f) / .87f, 0, 1)) * 1.0f, c = std::cos(a), s = std::sin(a);
    if (g.blown) { g.at = base + z * (4.6f - 5 * lim((g.t - SPE_LANDS) * 2.5f, 0, 1)); } else g.at = base + V3{ 0, 0, 1 } * high + y * (2.4f * s); if (!v) return; g.x = x; g.y = y * c + z * s; g.z = z * c - y * s;
}
void spe_ends(Game& f, Special& s, Spe& q) { SpeGhost& g = q.g; if (!g.is) return; g = SpeGhost{}; hush(f, spe_matrix(s) + 0x30); q.tone = 0; for (uint32_t i = 0; i < 4; i++) ended(f, s, i); q.mist = false; }
void spe_blow(Game& f, Special& s, Spe& q)      /* it has come down */
{
    SpeGhost& g = q.g; g.blown = true; const uint32_t me = s.veh, v = object(f, g.host); const V3 at = v ? place(v) + V3{ 0, 0, 2 } : g.at; const V3 up_ = v ? up(v) : V3{ 0, 0, 1 }; hush(f, spe_matrix(s) + 0x30); q.tone = 0;
    spe_burst(f, me, at, up_.z > .6f ? up_ : V3{ 0, 0, 1 }, 26, g.seed); q.flash = 1.5f; q.flash_at = at + V3{ 0, 0, 5 };
    bool stands = false; for (auto& p : s_spe_pillar) if (p.seed == (g.seed | 1u) && p.hit < 0) p.hit = 0, stands = true; if (!stands) { spe_pillar(0, at, g.seed); for (auto& p : s_spe_pillar) if (p.seed == (g.seed | 1u) && p.hit < 0) p.hit = 0; }
    bang(f, me, storm_sound(STRIKES), at, 1.5f, -.6f); bang(f, me, CRUSH_BANG, at, 1.5f, -1); bang(f, me, A_BOMB, at, .8f, -.7f); near_shake(f, at, 1.1f, 120);
    if (!v || !alive(v)) return; const bool shield = rf(v + V_SHIELD) > 0; spe_hurt(f, me, v, 0, SPE_DOWN, at + V3{ 0, 0, 12 }); if (shield) return; spe_chills(v, 1, .1f, SPE_FROZEN, SPE_DARK, false); rumble(f, v); shake(f, v, 1.2f); if (hangs(v) || !own(v)) return;
    const float k = too_heavy(v) ? .4f : 1.f; move(f, v, speed(v) * (1 - .35f * k) + V3{ 0, 0, 11 * k }, turning(v) + side(v) * (.5f * k) + front(v) * (g.seed & 1 ? .9f * k : -.9f * k));      /* his springs give way, then he jumps */
}
void spe_strikes(Game& f, Special& s, Spe& q, uint32_t v)      /* into his car: the first points */
{
    SpeGhost& g = q.g; g.struck = true; const uint32_t me = s.veh; if (!v || !alive(v)) return; const V3 at = place(v); puff(f, SPE_SHARDS, at + V3{ 0, 0, 1 }, 1); puff(f, 0x0D, at + V3{ 0, 0, 2 }, .8f); q.flash = .7f; q.flash_at = at + V3{ 0, 0, 6 };
    bang(f, me, storm_sound(STRIKES), at, 1, .25f); bang(f, me, A_SCREAM, at, .9f, -.3f); shake(f, v, .7f); rumble(f, v); rumble(f, me); if (!(rf(v + V_SHIELD) > 0)) spe_chills(v, .6f, SPE_HOLD, SPE_HOLD + SPE_LANDS + .8f, 0, false) /* it gets white round him while the ghost sits in there */; spe_hurt(f, me, v, 0, SPE_IN, g.from);
}
/* It steers. Only on the PC that drives him: to the side where there is road, half as hard when he steers against it, and never over an edge. */
void spe_steers(Game& hook, SpeGhost& g, uint32_t v, float d)
{
    if (g.t > SPE_HOLD + .3f /* the word that it leaves him is lost: his hands are his again */ || !own(v) || !on_wheels(v) || hangs(v) || ghost(v) || rf(v + V_SHIELD) > 0) return; Game f(hook.c, 0x600); const uint32_t pad = rd(v + V_PAD); if (!pad) return; const V3 y = unit(flat(front(v))), x{ y.y, -y.x, 0 };
    if ((g.eye -= d) <= 0) {
        g.eye = .2f; const auto shut = [&](float to) { const char* why = ahead(f, v, unit(y + x * to), 60, nullptr, nullptr, false); return why && why != IN_AIR; }; if (g.pull == 0) g.pull = g.seed & 2 ? 1.f : -1.f; const bool here = shut(g.pull); if (here) g.pull = shut(-g.pull) ? g.pull : -g.pull;
        g.gas = here && shut(g.pull) ? -1 : ahead(f, v, y, 40 + len(speed(v)), nullptr, nullptr, false) ? 0 : 1; }
    if (g.gas < 0) return; const float hand = rf(pad + 0xC0), k = hand * g.pull < -.3f ? .5f : 1.f, in = smooth(g.t / .25f), fast = len(flat(speed(v))); wf(pad + 0xC0, lim(hand * .6f + g.pull * .9f * k * in, -1, 1)); if (g.gas > 0) { wf(pad + 0x5C, std::fmax(rf(pad + 0x5C), .85f * in)); wf(pad + 0x68, 0); }
    Ground h; if (!ground(f, place(v), 7, h)) return; V3 w = turning(v), go = speed(v); const float rate = -g.pull * SPE_PULL * k * in * lim(.25f + fast / 45, 0, 1), was = w.z; w.z += lim(rate - w.z, -8 * d, 8 * d); (void)was;
    const float a = rate * .7f * d, c = std::cos(a), s = std::sin(a); go = { go.x * c - go.y * s, go.x * s + go.y * c, go.z }; speeds(f, v, go, w);
}
/* The place of a camera that follows this car, in the title's own table (look-at, place; both from the car, whose heading is taken level): 0 if there is none here or it is not behind him. */
uint32_t spe_camera(uint32_t v, uint32_t i, uint32_t* cam_ = nullptr)
{
    const uint32_t cam = CAMERAS + 0x24A0u * i, at = vm_read8(cam + 0x21u), view = rd(cam + 0x174u); if (rd(cam - 0x1E30u + 0x24A0u) != 1 || at >= TM_DRIVERS || at != vm_read8(cam + 0x20u) || rd(BY_PLAYER + 4 * at) != v || view < 1 || (view > 3 && view != 5)) return 0;
    if (cam_) *cam_ = cam; return 0xF382B8u + 0xC0u * rd(v + 0x6Cu) + 0x18u * view;
}
constexpr V3 SPE_WATCH{ 0, 3, 4.5f };      /* nearer and higher */
/* The view is about to turn round him: how far can it go? The title's own camera follows the car's way and asks for no wall; this one swings to where he has not been. So a line from over his roof to each place on its way, every 15 degrees, seven or more tenths of it free. */
void spe_room(Game& f, Spe& q, float d)
{
    if ((q.looks -= d) > 0 || !person(q.v) || !q.him || !body(q.him)) return; q.looks = .05f; uint32_t row = 0; for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u) && !row; i++) row = spe_camera(q.v, i); if (!row) return;
    const V3 y = unit(flat(front(q.v))), x{ y.y, -y.x, 0 }, r = place(q.him) - place(q.v), k = rv(row + 0xC) + SPE_WATCH, from = place(q.v) + V3{ 0, 0, std::fmax(6.f, .6f * k.z) }; float to = std::atan2(-dot(r, x), dot(r, y)); if (q.watch > 0 && to * q.swing < 0 && std::fabs(to) > 1.6f) to = std::copysign(3.1416f, q.swing);
    q.close = 1; q.room = 0; const float way = to < 0 ? -1.f : 1.f; for (int i = 0; i < 10; i++) {
        const float a = .262f * (float)i, c = std::cos(a), n = way * std::sin(a); const V3 b = place(q.v) + x * (c * k.x - n * k.y) + y * (n * k.x + c * k.y) + V3{ 0, 0, k.z }; float open = 1; if (!free_line(f, from, b)) open = lim((len(rv(f.local(0) + 0x40u) - from) - 2.5f) / len(b - from), 0, 1);
        if (open < .7f && i) break; if (i) q.close = std::fmin(q.close, open); q.room = a; if (a > std::fabs(to)) break; }
}
/* Every ghost once a frame, whatever its owner's state is by now. */
void spe_haunts(Game& f, Special& s, Spe& q, float d)
{
    SpeGhost& g = q.g; const uint32_t me = s.veh; q.him = 0; if (!g.is) return; g.age += d; g.t += d; uint32_t v = g.host ? object(f, g.host) : 0; q.him = v; if (g.is == SPE_FALLS || (g.is == SPE_SITS && g.t > SPE_HOLD - .25f)) spe_room(f, q, d); if (v && !alive(v)) v = 0;
    if ((g.is == SPE_SITS || (g.is == SPE_FALLS && !g.blown)) && g.host && !v) { spe_phase(g, SPE_FADES); g.go = { 0, 0, 16 }; }      /* whom it sat in is dead: it leaves the wreck */
    if (g.is == SPE_HUNTS && !g.host) if (const uint32_t e = object(f, s.target); e && alive(e) && rf(e + V_SHIELD) > 0 && len(place(e) - g.at) < 15) g.host = s.target, v = e;
    if (v && (g.is == SPE_HUNTS || g.is == SPE_SITS) && rf(v + V_SHIELD) > 0) { spe_phase(g, SPE_THROWN); V3 out = unit(flat(g.at - place(v)) - flat(g.y) * .6f); g.go = out * 45 + V3{ 0, 0, 34 }; g.spin = 6; bang(f, me, ZAP, place(v), 1, -.4f); bang(f, me, FIZZLE, place(v), .8f, -.6f); puff(f, SPE_SHARDS, g.at, 1); g.host = 0; }
    switch (g.is) {
    case SPE_HUNTS: spe_drives(f, s, q, d); g.there = lim(g.age / .1f, 0, 1); if (g.age > SPE_LIFE + 1.5f) { spe_phase(g, SPE_FADES); g.go = g.y * (g.v * .5f); } break;      /* (a copy whose word of the end was lost) */
    case SPE_SITS: spe_sits(g, v); g.there = 1; spe_steers(f, g, v, d); break;
    case SPE_FALLS: spe_falls(g, v); g.there = 1; if (!g.blown && g.t >= SPE_LANDS) spe_blow(f, s, q); if (g.blown) { g.torn = lim((g.t - SPE_LANDS) / .35f, 0, 1); g.there = 1 - g.torn; if (g.torn >= 1) spe_ends(f, s, q); } break;
    case SPE_THROWN: case SPE_FADES: {
        const bool thrown = g.is == SPE_THROWN; const float k = lim(g.t / (thrown ? .7f : .5f), 0, 1); if (thrown) g.go.z -= 64 * d; g.at = g.at + g.go * d; if (thrown) { const float c = std::cos(g.spin * d), n = std::sin(g.spin * d); const V3 y = g.y * c + g.z * n, z = g.z * c - g.y * n; g.y = y; g.z = z; }
        g.torn = k; g.there = 1 - k * k; if (k >= 1) spe_ends(f, s, q); } break; }
    if (!g.is) return; const uint32_t m = spe_matrix(s); wv(m, g.x); wv(m + 16, g.y); wv(m + 32, g.z); wv(m + 48, g.at, 1);
    if (g.is == SPE_HUNTS || g.is == SPE_SITS || g.is == SPE_FALLS) loop_set(f, q.tone, 0x192874Cu, g.is == SPE_FALLS ? 1.3f : g.is == SPE_SITS ? 1.2f : 1.1f * lim(g.age * 4, 0, 1), g.is == SPE_HUNTS ? -.9f + .45f * lim(g.v / SPE_FAST, 0, 1) : g.is == SPE_SITS ? -.6f + 1.2f * lim(g.t / SPE_HOLD, 0, 1) : 1.f);      /* the dirge climbs until it falls */
}
/* What hangs on a ghost: snow under it, always; frost and burning lamps only as long as the renderer has no ghosts of its own (it says so when it is asked for the first one). */
void spe_dressed(Game& f, Special& s, Spe& q, uint32_t m)
{
    lasting(f, s, 1, SPE_SNOW, m, { 0, -2, -2.6f }, 1.2f); q.mist = !s_five_seen; if (!q.mist) { ended(f, s, 0); ended(f, s, 2); ended(f, s, 3); return; }
    lasting(f, s, 0, SPE_FROST, m, { 0, -7, -1.5f }, 1.1f); for (uint32_t i = 0; i < 2; i++) lasting(f, s, 2 + i, SPE_GLINT, m, { i ? SPE_LAMP.x : -SPE_LAMP.x, SPE_LAMP.y + .3f, SPE_LAMP.z }, 1);
}
void spe_undressed(Game& f, Special& s, Spe& q) { if (q.mist && s_five_seen && (q.g.is || q.rides)) { q.mist = false; ended(f, s, 0); ended(f, s, 2); ended(f, s, 3); } }
void spe_comes(Game& f, Special& s, Spe& q)      /* out of him */
{
    SpeGhost& g = q.g; const uint32_t me = s.veh; g = SpeGhost{}; g.is = SPE_HUNTS; static uint32_t n; g.seed = (player(me) * 7919u + ++n * 104729u) | 1u; g.at = g.was = g.from = place(me); const V3 y = unit(flat(front(me))); g.yaw = std::atan2(y.x, y.y); g.x = side(me); g.y = front(me); g.z = up(me); g.climb = g.y.z;
    const uint32_t e = object(f, s.target); const float mine_ = dot(speed(me), y); const bool ahead_ = !e || dot(unit(flat(place(e) - g.at)), y) > .5f; g.top = lim(mine_ + SPE_CATCH, SPE_FAST, SPE_MOST); g.v = ahead_ ? lim(mine_ + SPE_LEAP, 240, SPE_MOST) : lim(mine_ + 60, SPE_SLOW, 260);      /* out of him at once like a shot; who is behind him it has to turn round for */
    const uint32_t m = spe_matrix(s); wv(m, g.x); wv(m + 16, g.y); wv(m + 32, g.z); wv(m + 48, g.at, 1); hush(f, m + 0x30); q.tone = loop_on(f, me, 0x192874Cu, m + 0x30, .3f, -.9f); q.track.n = 0;
    spe_dressed(f, s, q, m);
    bang(f, me, DISCHARGE, g.at, 1, -.7f); puff(f, 0x0D, spe_at(g, { 0, 8, 0 }), .5f); puff(f, SPE_SHARDS, spe_at(g, { 0, 7, 0 }), .7f); rumble(f, me); shake(f, me, .3f);
}
/* The frost its tires leave: a point every seven feet. */
void spe_tracks(Game& f, SpeTrack& t, V3 at, V3 x, bool on, float d)
{
    t.age += d; if (!on) { if (t.age > 2.5f) t.n = 0; return; } Ground g; if (!ground(f, at, 7, g) || g.up < .5f) { if (t.age > .3f) t.n = 0; return; } const V3 p{ at.x, at.y, g.z + .06f }; if (t.n && t.age > .6f) t.n = 0;
    if (t.n && len(flat(p - t.p[0])) < .1f) return; if (t.n < 2 || len(flat(p - t.p[1])) > 7) { for (int i = std::min(t.n, 23); i > 0; i--) t.p[i] = t.p[i - 1], t.s[i] = t.s[i - 1]; t.n = std::min(t.n + 1, 24); } t.p[0] = p; t.s[0] = unit(flat(x)); t.age = 0;
}

/* Cars go through him: his body gets a number of its own in the engine's table of what meets what (one word of 32 bits a kind of thing: the filter is at the physics world +0x7C, its table at +0x34; cars are kind 2, 19 to 31
 * are used by nobody). That kind meets all that a car meets, but no car and no other ghost: several of him at once are no question, and no other body is touched. `passes` alone (points of contact that count for nothing) did not
 * do it: the two cars still threw each other over (seen online). */
constexpr uint32_t SPE_MEETS = 30, SPE_PHYSICS = 0x11C9264u, SPE_FILTER = 0xEF8940u /* what the first word of the filter says */;
/* The way back must not fail once: until 1.1.8 it was left out while his body was not in the world (rd(b + 8) is 0: he dies, he comes back, a truck has him), the body kept the number, and nobody could ram him for the rest of
 * the match; no later ride mended it, for it began with a number that was not a car's. Now the number goes back whether the body is in the world or not (it is asked for when the body comes in), and spe_solid_all looks at every picture. */
void spe_meets(Game& f, uint32_t b, uint32_t kind)      /* the engine sorts his pairs anew, as in pass_by */
{ const uint32_t w = rd(SPE_PHYSICS); wr(b + B_MEETS, (rd(b + B_MEETS) & ~31u) | kind); if (w && rd(b + 8)) { f.go(0x115A74u, { SPE_PHYSICS }); f.go(0xB434B8u, { w, b, 0, 1 }); f.go(0x115A60u, { SPE_PHYSICS }); } }
bool spe_unmet(Game& f, Spe& q, bool on)      /* has it changed? */
{
    const uint32_t b = q.v ? rigid(q.v) : 0, w = rd(SPE_PHYSICS); if (!b) return false; const uint32_t is = rd(b + B_MEETS) & 31u; if (!on) { if (is != SPE_MEETS) return false; spe_meets(f, b, ALL_CARS); return true; }
    if (!w || !rd(b + 8) || is != ALL_CARS) return false;
    const uint32_t t = rd(w + 0x7C); if (!t || rd(t) != SPE_FILTER) return false; const uint32_t row = rd(t + 0x34 + 4 * ALL_CARS) & ~(1u << ALL_CARS | 1u << SPE_MEETS); wr(t + 0x34 + 4 * SPE_MEETS, row); for (uint32_t i = 0; i < 32; i++) if (i != SPE_MEETS) { const uint32_t at = t + 0x34 + 4 * i, r = rd(at), want = (r & ~(1u << SPE_MEETS)) | (row >> i & 1u) << SPE_MEETS; if (r != want) wr(at, want); }
    spe_meets(f, b, SPE_MEETS); return true;
}
/* ---- he himself as the ghost ---- */
constexpr uint32_t SPE_TOP = 0x59F0 + 0xFF0;      /* his top speed, miles an hour (handling.md) */
void spe_faster(Spe& q, bool on) { const uint32_t v = q.v; if (!own(v) || !on_wheels(v)) return; const float is = rf(v + SPE_TOP); if (on) { if (q.top > 0 || !(is > 20 && is < 400)) return; q.top = is; wf(v + SPE_TOP, is * SPE_RIDE_QUICK); } else { if (q.top > 0 && std::fabs(is - q.top * SPE_RIDE_QUICK) < .5f) wf(v + SPE_TOP, q.top); q.top = 0; } }
void spe_solid(Game& f, Special& s, Spe& q)      /* the end of the ride, with a clap */
{
    if (q.v && rigid(q.v) && !rd(rigid(q.v) + 8)) tell("player %u: the ride ends while his body is not in the world (until 1.1.8 he stayed a ghost)", player(q.v)); spe_unmet(f, q, false); if (!q.rides) return; q.rides = false; q.want = 1; const uint32_t v = s.veh, o = body(v); spe_faster(q, false); if (!o) return; hush(f, o + 0x40); for (uint32_t i = 0; i < 4; i++) ended(f, s, i); if (alive(v)) vm_write8(o + SPE_O_IS, (uint8_t)(vm_read8(o + SPE_O_IS) | 0x40u)); else { q.there = 1; spe_see(q, 1); return; }
    const V3 at = place(v); q.clap = .001f; q.there = std::fmax(q.there, .5f); bang(f, v, storm_sound(BLOW), at, 1, .1f); bang(f, v, A_THUMP, at, .9f, .5f); spe_burst(f, v, at, up(v).z > .6f ? up(v) : V3{ 0, 0, 1 }, 15, player(v) * 31u + 7u); q.flash = .7f; q.flash_at = at + V3{ 0, 0, 6 }; shake(f, v, .3f);
}
bool spe_overlaps(uint32_t a, uint32_t b, float share, float step)      /* does the box of b stand in his? share: of the sizes; step: how far he has gone since the last picture */
{ const V3 r = place(b) - place(a), y = front(a), x = side(a), z = up(a); return std::fabs(dot(r, x)) < share * (SPE_HALF.x + half_of(b, x)) && std::fabs(dot(r, y)) < share * (SPE_HALF.y + half_of(b, y)) + .5f * step && std::fabs(dot(r, z)) < 5; }
void spe_through(Game& f, Special& s, Spe& q, uint32_t v)      /* 30 points, frozen for a moment, slower; ice bursts round him, and his ghost goes along */
{
    const uint32_t me = s.veh; q.had |= 1u << (player(v) & 31u); const V3 at = place(v); const bool shield = rf(v + V_SHIELD) > 0; const uint32_t seed = player(me) * 977u + player(v) * 131u + rd(FRAME) * 2u + 1u; const Hull h = hull(v);
    for (const float x : { -1.f, 1.f }) puff(f, SPE_SHARDS, at + side(v) * (x * h.half.x) + V3{ 0, 0, .5f }, .9f); puff(f, SPE_SHARDS, at + V3{ 0, 0, 2.5f }, 1.1f); puff(f, 0x0D, at + V3{ 0, 0, 2 }, 1.1f); puff(f, 0x12, at + V3{ 0, 0, 2 }, .5f); q.flash = 1.4f; q.flash_at = at + V3{ 0, 0, 7 };
    if (Ground g; ground(f, at, 12, g) && g.up > .5f) spe_star({ at.x, at.y, g.z + .1f }, up(v).z > .6f ? up(v) : V3{ 0, 0, 1 }, 25, seed);
    bang(f, me, storm_sound(STRIKES), at, 1.4f, .5f); bang(f, me, A_SCREAM_HIT, at, 1.5f, .5f); bang(f, me, A_THUMP, at, 1, .3f);
    if (!shield) { spe_chills(v, 1, .12f, SPE_FROZEN, SPE_DARK, !s_five_seen); spe_rips(me, v, seed); if (const uint32_t fx = noise(f, me, mn_sound(A_SCREAM), body(me) + 0x40, false)) louder(f, fx, 1.6f, .9f); }      /* the scream goes along with it */
    spe_hurt(f, me, v, 1, SPE_RIDE_DMG, place(me)); rumble(f, v); rumble(f, me); shake(f, v, .9f); shake(f, me, .35f); if (!shield && own(v) && !hangs(v)) move(f, v, speed(v) * .6f, turning(v) * .5f);
}
void spe_rides(Game& f, Special& s, Spe& q, float d)
{
    if (!q.rides) { done(f, s); return; }      /* forgotten in the middle of it (he got new weapons): it is over */
    const uint32_t v = s.veh, o = body(v); q.ride += d; const float t = q.ride; vm_write8(o + SPE_O_IS, (uint8_t)(vm_read8(o + SPE_O_IS) & ~0x40u));      /* the title's own shots ask this bit: they fly through him */
    spe_unmet(f, q, true); const bool late = t >= SPE_RIDE_FLICKERS; q.want = late && std::fmod((t - SPE_RIDE_FLICKERS) * 9, 1.f) < .45f ? .75f : 0;
    if (!own(v)) { if (t > SPE_RIDE_TIME + SPE_RIDE_MOST + 2) done(f, s); return; } const uint32_t pad = rd(v + V_PAD);
    if (pad) { vm_write8(pad + 0x23, 0); vm_write8(pad + 0x24, 0); wr(pad + 0x10, rd(pad + 0x10) & ~0x10u); }      /* he cannot fire */
    const float step = len(speed(v)) * d; bool inside = false; each_car([&](uint32_t c) {
        if (c == v || !body(c) || !alive(c)) return; inside |= spe_overlaps(v, c, 1, 0); const uint32_t bit = 1u << (player(c) & 31u); if (t >= SPE_RIDE_TIME || q.had & bit || !enemy(v, c) || !spe_overlaps(v, c, .85f, step)) return; q.had |= bit; if (q.nnext < 4) q.next[q.nnext++] = handle(f, c); });
    if (t < SPE_RIDE_TIME) hurt_things(f, v, place(v) + V3{ 0, 0, 1 }, 9, T_WIND, SPE_RIDE_DMG, SPE_RIDE_TIME + 1); q.hold -= d;
    if (q.nnext && q.hold <= 0) { const uint32_t e = q.next[0]; for (int i = 1; i < q.nnext; i++) q.next[i - 1] = q.next[i]; q.nnext--; q.hold = .12f; enter(f, s, SPE_THROUGH, e); return; }      /* one after the other: each word must have its time on the wire */
    if (s.t < .35f) s.again = std::fmin(s.again, .07f); if (t < SPE_RIDE_TIME || q.nnext) return;
    if (inside && t < SPE_RIDE_TIME + SPE_RIDE_MOST) { uint32_t in = 0; float l = 1e9f; each_car([&](uint32_t c) { if (c != v && alive(c) && spe_overlaps(v, c, 1, 0)) if (const float m = len(place(c) - place(v)); m < l) l = m, in = c; }); if (in && len(speed(v)) < 25) { V3 out = flat(place(v) - place(in)); out = len(out) > 1 ? unit(out) : unit(flat(front(v))); if (const float m = 14 - dot(speed(v), out); m > 0) move(f, v, speed(v) + out * m, turning(v)); } return; }      /* he drifts out of whom he stands in */
    done(f, s);
}

/* ---- the states ---- */
void spe_enter(Game& f, Special& s, int was)
{
    if (s.st < LINK_A) return; five_words(SPECTRE, SPE_MAIN, SPE_ALT); Spe& q = spe_of(s); SpeGhost& g = q.g; const uint32_t me = s.veh, v = object(f, s.target); spe_looks();
    if (s.st >= SPE_RIDE) {
        if (!q.rides) { q.rides = true; q.ride = 0; q.had = 0; q.nnext = 0; q.hold = 0; q.track.n = 0; spe_faster(q, true); const V3 at = place(me); const uint32_t m = body(me) + 0x10; bang(f, me, DISCHARGE, at, 1, -.2f); bang(f, me, storm_sound(DIES), at, .8f, -.5f); q.tone = loop_on(f, me, storm_sound(WIND), body(me) + 0x40, 1, -.2f);
            puff(f, 0x0D, out_there(me, { 0, 6, 0 }), .5f); for (const float y : { 5.f, -5.f }) puff(f, SPE_SHARDS, out_there(me, { 0, y, .5f }), .6f); spe_dressed(f, s, q, m); shake(f, me, .3f); }
        if (s.st == SPE_THROUGH && v) spe_through(f, s, q, v); q.said = 1; return; }
    q.said = 0;
    if (s.st == SPE_GHOST) { if (was == SPE_GHOST && (q.starts || g.is == SPE_HUNTS)) return; if (g.is) spe_ends(f, s, q); q.starts = true; q.wait = SPE_OUT; const V3 at = place(me); bang(f, me, storm_sound(DIES), at, 1, -.4f); bang(f, me, A_LIT, at, .5f, -1);
        puff(f, 0x0D, out_there(me, { SPE_LAMP.x, SPE_LAMP.y, SPE_LAMP.z }), .45f); puff(f, 0x0D, out_there(me, { -SPE_LAMP.x, SPE_LAMP.y, SPE_LAMP.z }), .45f); const uint32_t m = body(me) + 0x10; lasting(f, s, 0, SPE_FROST, m, { 0, 3, 1 }, 1.4f); for (uint32_t i = 0; i < 2; i++) lasting(f, s, 2 + i, SPE_GLINT, m, { i ? SPE_LAMP.x : -SPE_LAMP.x, SPE_LAMP.y + .3f, SPE_LAMP.z }, 1.2f); return; }
    if (!g.is || g.is == SPE_THROWN || g.is == SPE_FADES) { q.starts = false; spe_comes(f, s, q); if (v) g.at = place(v); }      /* the words before this one were lost */
    q.starts = false; g.host = s.target; if (s.st == SPE_INSIDE) { spe_phase(g, SPE_SITS); spe_strikes(f, s, q, v); return; }
    if (!g.struck && v) spe_strikes(f, s, q, v); spe_phase(g, SPE_FALLS); spe_pillar(s.target, v ? place(v) : g.at, g.seed); bang(f, me, A_SCREAM, g.at, 1.3f, .4f); if (v) { puff(f, SPE_SHARDS, place(v) + V3{ 0, 0, 3 }, .8f); shake(f, v, .4f); }
}
void spe_tick(Game& f, Special& s, float d)
{
    if (s.st < LINK_A || s.over) return; Spe& q = spe_of(s); SpeGhost& g = q.g; const uint32_t me = s.veh; if (s.st >= SPE_RIDE) { spe_rides(f, s, q, d); return; } const bool mine_ = own(me); if (mine_ && s.t < .35f) s.again = std::fmin(s.again, .07f);
    if (s.st == SPE_GHOST) {
        if (q.starts) { if ((q.wait -= d) > 0) return; q.starts = false; spe_comes(f, s, q); return; }
        if (!mine_) { if (g.is != SPE_HUNTS && s.t > 1) done(f, s); return; } if (g.is != SPE_HUNTS) { done(f, s); return; }
        uint32_t hit = 0; float first_ = 1e9f; const V3 y = flat(g.y), step = g.at - g.was; const float l = len(flat(step)); each_car([&](uint32_t v) {      /* whom it meets on this piece of its way, his prey or another one */
            if (!enemy(me, v) || hangs(v)) return; const V3 r = place(v) - g.was, dir = unit(y), across{ dir.y, -dir.x, 0 }; const float along = dot(r, dir), off_ = std::fabs(dot(r, across)); if (off_ > 2.6f + half_of(v, across) || along + half_of(v, dir) * .6f < 0 || along - half_of(v, dir) > l + SPE_HALF.y * .7f || std::fabs(place(v).z - g.at.z) > 7) return; if (along < first_) first_ = along, hit = v; });
        if (hit) { g.host = handle(f, hit); if (rf(hit + V_SHIELD) > 0) { tell("the ghost of player %u: player %u has his shield up", player(me), player(hit)); return; } tell("the ghost of player %u meets player %u after %.2f s, %.0f ft", player(me), player(hit), g.age, g.dist); enter(f, s, SPE_INSIDE, g.host); return; }
        if (boss_here() && hurt_things(f, me, g.at + V3{ 0, 0, 2 }, 9, T_WIND, SPE_IN + SPE_DOWN, 5) > 0) { enter(f, s, SPE_CRASH, 0); return; }      /* a part of a boss: nothing to sit in */
        const uint32_t e = object(f, s.target); if (g.age >= SPE_LIFE || (!e && g.dist >= SPE_STRAIGHT)) { tell("the ghost of player %u is gone after %.2f s, %.0f ft", player(me), g.age, g.dist); done(f, s); return; }
        if (s.target && s.t > .2f && (!e || !alive(e) || ghost(e))) { const uint32_t n = spe_nearest(me, g.at, SPE_REACH); enter(f, s, SPE_GHOST, handle(f, n)); }      /* another one had him */
        return; }
    if (!mine_) { if (s.t > 4) done(f, s); return; }
    if (s.st == SPE_INSIDE) { if (g.is != SPE_SITS) { done(f, s); return; } if (s.t >= SPE_HOLD) enter(f, s, SPE_CRASH, s.target); return; }
    if (g.is != SPE_FALLS || s.t >= SPE_LANDS + .5f) done(f, s);
}
void spe_input(Game& f, Special& s, bool, bool edge, bool alt, bool rear)
{
    if (s.st >= LINK_A || s.wait > 0 || !edge || rounds(f, s) < 1 || hangs(s.veh)) return;
    const uint32_t e = aim(f, s, alt, rear); take_round(f, s); rumble(f, s.veh); enter(f, s, alt ? SPE_RIDE : SPE_GHOST, handle(f, e));
}
void spe_off(Game& f, Special& s)      /* the use is over. What the ghost has begun it brings to its end */
{ Spe& q = spe_of(s); q.starts = false; if (q.g.is == SPE_HUNTS || q.g.is == SPE_SITS) { const V3 go = q.g.is == SPE_HUNTS ? q.g.y * (q.g.v * .5f) : V3{ 0, 0, 14 }; spe_phase(q.g, SPE_FADES); q.g.go = go; } spe_solid(f, s, q); }
/* The view of who drives him: back and up while the ghost leaves him, a little back while he is one himself, and round to the one it comes down on, from just before it leaves his roof until the frost lies on the road: 1.5 s in all, softly there
 * and back (as Minion's, mn_look). Fast, it turns less far, so that he still sees where he drives; who is right behind him then is not looked at at all. */
void spe_look(Special& s, float d)
{
    Spe& q = spe_of(s); const bool runs = !s.over && alive(s.veh); const float since = !runs ? -9 : s.st == SPE_INSIDE ? s.t - SPE_HOLD : s.st == SPE_CRASH ? s.t : -9; const uint32_t v = q.him; bool to_him = since > SPE_WATCH_FROM && since < SPE_WATCH_TO;
    if (v && body(v) && (to_him || q.watch > 0)) {
        const V3 r = place(v) - place(s.veh); float a = std::atan2(-dot(r, side(s.veh)), dot(r, front(s.veh))); if (q.watch > 0) a = q.swing + (a - q.swing) - 6.28319f * std::round((a - q.swing) / 6.28319f); const float most = 2.3f - 1.1f * smooth((len(speed(s.veh)) - 50) / 70) /* at the edge of the picture he is seen, too: 60 degrees to the side at a field of view of 120 */;
        const float far_ = std::fmin(most, q.room); if (q.watch <= 0) q.sees = std::fabs(a) < far_ + .85f && len(flat(r)) > 12; const float off_ = .16f + .26f * smooth((std::fabs(a) - .5f) / .9f) /* the further round he is, the less he is brought to the middle: so it turns less hard, and the road stays in the picture longer */; a = lim(a - std::copysign(std::fmin(std::fabs(a), off_), a), -far_, far_); q.swing = q.watch <= 0 ? a : q.swing + (a - q.swing) * (1 - std::exp(-9 * d)); }
    else if (q.watch <= 0) to_him = false; to_him &= q.sees; q.nigh = q.watch <= 0 ? q.close : q.nigh + (q.close - q.nigh) * (1 - std::exp(-9 * d));
    const auto goes = [&](float& x, bool on, float in, float out) { x = d > 5 ? 0 : lim(x + d / (on ? in : -out), 0, 1); }; const bool any = q.out > 0 || q.along > 0 || q.watch > 0; goes(q.out, runs && s.st == SPE_GHOST && (q.starts || (q.g.is == SPE_HUNTS && q.g.age < .7f)), .4f, .5f); goes(q.along, runs && q.rides, .5f, .7f); goes(q.watch, to_him, SPE_WATCH_IN, SPE_WATCH_OUT);
    if (!person(s.veh) || !(any || q.out > 0 || q.along > 0 || q.watch > 0)) return; const float o = smooth(q.out), r = smooth(q.along), w = smooth(q.watch), c = std::cos(q.swing * w), n = std::sin(q.swing * w); const auto turned = [&](V3 p) { return V3{ c * p.x - n * p.y, n * p.x + c * p.y, p.z }; };
    for (uint32_t i = 0; i < 4 && i < vm_read8(CAMERAS - 0x1E30u); i++) {
        uint32_t cam = 0; const uint32_t row = spe_camera(s.veh, i, &cam); if (!row) continue; V3 at = rv(row + 0xC) + V3{ 0, -9 * o - 5 * r, 5 * o } + SPE_WATCH * w; const float near_ = 1 - (1 - q.nigh) * w; at.x *= near_; at.y *= near_;
        wv(cam + 0x120, turned(rv(row) + V3{ 0, 12 * o + 4 * r + 20 * w, 2 * o + r + 3 * w })); wv(cam + 0x130, turned(at)); }
}
void spe_late(ppu_context*, Game&, Special&, float) {}
void spe_drawn(Game& f, Special& s)      /* he has been drawn: how much of him is there */
{
    Spe& q = spe_of(s); const float d = dt(); if (q.rides || q.there < 1) { const float low = s_five_seen && !q.bare ? 0.f : .38f /* nobody is ever quite gone when there is no ghost to see */, to = q.rides ? low + (1 - low) * q.want : 1.f; q.there += lim(to - q.there, -d / (q.ride > 1 ? .05f : .25f), d / (q.rides ? .05f : .12f)); spe_see(q, q.there); q.hid = true; if (!q.rides && q.there >= 1) q.hid = false; }
    if (q.g.is) { SpeGhost& g = q.g; const uint32_t v = g.host ? object(f, g.host) : 0; if (v && alive(v)) { if (g.is == SPE_SITS) spe_sits(g, v); else if (g.is == SPE_FALLS) spe_falls(g, v); } spe_body(f, q.body, body(s.veh), g, .5f * g.there, q.plain); } else if (q.body) spe_no_body(f, q.body);
}
bool spe_passes(const Special& s) { const Spe& q = spe_of(s); return q.rides && !s.over; }      /* no hit, no ram, no touch by a car */
/* Once a picture: nobody is a ghost whose ride does not run, whatever ended it. The line in the log says that the way back above has missed a case. */
void spe_solid_all(Game& f)
{
    if (s_log) for (auto& s : s_all) if (s.veh && s.car == SPECTRE && find(s.veh)) {      /* only in our tests: whatever changes in what others meet of him */
        static uint32_t was[SLOTS]; const uint32_t b = rigid(s.veh), o = body(s.veh), is = (b ? rd(b + B_MEETS) & 31u : 31u) | (b && rd(b + 8) ? 32u : 0) | (o && vm_read8(o + SPE_O_IS) & 0x40u ? 64u : 0) | (alive(s.veh) ? 128u : 0) | (spe_of(s).rides ? 256u : 0) | 512u; uint32_t& w = was[slot_of(s)];
        if (is != w) tell("Spectre of player %u: number %u, %s, shots %s him, %s%s, state %02X", player(s.veh), is & 31u, is & 32u ? "in the world" : "NOT in the world", is & 64u ? "meet" : "pass", is & 128u ? "alive" : "a wreck", is & 256u ? ", rides" : "", s.st); w = is; }
    for (auto& s : s_all) if (s.veh && s.car == SPECTRE) { Spe& q = spe_of(s); if (q.rides && (s.over || s.st < SPE_RIDE || s.st > SPE_THROUGH || !find(s.veh))) spe_solid(f, s, q); }
    each_car([&](uint32_t v) {
        const uint32_t b = rigid(v); if (!b || (rd(b + B_MEETS) & 31u) != SPE_MEETS) return; const Special* s = find(v); if (s && s->car == SPECTRE && spe_of(*s).rides) return;
        static int said; if (said++ < 20) fprintf(stderr, "[newcars] the car of player %u was still a ghost without a ride (state %02X, %s, %s): solid again\n", player(v), s ? s->st : 0, alive(v) ? "alive" : "a wreck", rd(b + 8) ? "in the world" : "not in the world"); spe_meets(f, b, ALL_CARS); });
}
void spe_on(Game& f, float d)
{
    spe_solid_all(f);
    for (auto& t : s_spe_star) if (t.size && (t.t += d) > 1.6f) t = SpeStar{};
    for (auto& c : s_spe_chill) if (c.v) {
        c.t += d; const uint32_t o = body(c.v); if (c.t >= c.last || !o || !alive(c.v)) { spe_thaws(c); continue; } if (c.lamps && c.t >= c.dark) spe_lamps(c, false);
        if (c.pale) { const bool more_ = c.t < .6f; wf(o + SPE_O_THERE, more_ ? spe_share(.35f + .65f * smooth(c.t / .6f)) : 1.f); if (!more_) c.pale = false; }      /* he is half a ghost himself */
        if (c.most > .9f && c.t < 1 && c.t >= c.next) { c.next = c.t + .06f; puff(f, SPE_FROST, place(c.v) + V3{ 0, 0, 1 }, 1.5f - c.t); puff(f, SPE_SNOW, place(c.v) + V3{ 0, 0, 2 }, 1.2f - c.t); } }
    for (auto& r : s_spe_rip) if (r.seed) {
        r.t += d; if (r.of && (!alive(r.of) || !body(r.of))) r.of = 0; if (r.t >= SPE_RIP) { r = SpeRip{}; continue; } if (r.of) { const V3 p = spe_ripped(r); r.end = p; r.away = speed(r.of); } else r.end = r.end + r.away * d; }      /* who drags it is dead: it flies on */
    for (auto& p : s_spe_pillar) if (p.seed) {
        p.t += d; if (p.hit >= 0) p.hit += d; if (p.hit >= SPE_PILLAR || (p.hit < 0 && p.t > SPE_LANDS + .3f)) { p = SpePillar{}; continue; } if (p.hit >= 0) continue; const uint32_t v = p.v ? object(f, p.v) : 0; if (v) p.at = place(v); }
    for (auto& s : s_all) if (s.veh && s.car == SPECTRE) {
        Spe& q = spe_of(s); spe_undressed(f, s, q); spe_haunts(f, s, q, d); const SpeGhost& g = q.g; const bool rides = q.rides && alive(s.veh); spe_tracks(f, q.track, rides ? place(s.veh) : g.at, rides ? side(s.veh) : g.x, rides || (g.is == SPE_HUNTS && !g.soft), d);
        if ((q.flash -= 2.6f * d) > 0) spe_lamp(f, q.light[1], q.flash_at, SPE_ICE * (6 * q.flash), 95); else { q.flash = 0; spe_dark(f, q.light[1]); }
        if (g.is) spe_lamp(f, q.light[0], g.is == SPE_HUNTS ? spe_at(g, { 0, 15, 2.5f }) : g.at + V3{ 0, 0, 5 }, SPE_ICE * (4 * (g.is == SPE_SITS ? 1 + .3f * std::sin(31 * g.t) : 1.f) * g.there), 60);
        else if (rides) spe_lamp(f, q.light[0], out_there(s.veh, { 0, 13, 3 }), SPE_ICE * (3.2f * (q.want > .5f ? 1.6f : 1.f) * (1 + 1.3f * q.flash)), 55 + 20 * q.flash);
        else if (q.starts && alive(s.veh)) spe_lamp(f, q.light[0], out_there(s.veh, { 0, 13, 2.5f }), V3{ 1.1f, 1.3f, 1.8f } * (3 * lim(1 - q.wait / SPE_OUT, 0, 1)), 55); else spe_dark(f, q.light[0]); }
}
rsx_ghost* spe_shape(rsx_five& o, V3 at, V3 x, V3 y, V3 z, float there, float torn, float age, uint32_t seed)
{ rsx_ghost* r = more(o.ghost, o.ghosts); if (!r) return nullptr; a3(r->at, at); a3(r->x, x); a3(r->y, y); a3(r->z, z); r->there = lim(there, 0, 1); r->torn = lim(torn, 0, 1); r->age = age; r->inside = 0; r->seed = seed; return r; }
void spe_draw(rsx_five& o)
{
    for (const bool here : { true, false }) for (auto& s : s_all) if (s.veh && s.car == SPECTRE && find(s.veh) && body(s.veh)) {      /* the renderer has room for some ghosts only: first those of the players at this PC, last what is torn out of others. Who gets none keeps half of his body (bare), or a second body stands for the ghost (plain) */
        Spe& q = spe_of(s); const SpeGhost& g = q.g; const uint32_t v = s.veh; if (person(v) != here) continue;
        if (q.rides) q.bare = !spe_shape(o, place(v), side(v), front(v), up(v), q.ride / .2f, q.want > .5f ? .35f : 0, q.ride, player(v) * 977u + 5u); else q.bare = false;
        if (g.is) { rsx_ghost* r = spe_shape(o, g.at, g.x, g.y, g.z, g.there, g.torn, g.age, g.seed); q.plain = !r; if (r) r->inside = g.is == SPE_SITS; } else q.plain = false;
        if (q.track.n > 1) for (int k = 0; k < 2; k++) if (rsx_cut* c = more(o.cut, o.cuts)) { c->n = q.track.n; for (int i = 0; i < q.track.n; i++) a3(c->path[i], q.track.p[i] + q.track.s[i] * (k ? SPE_WHEEL.x : -SPE_WHEEL.x)); c->width = 1.1f; c->age = q.track.age; c->kind = 1; c->seed = player(v) * 61u + (uint32_t)k; } }
    for (const auto& r : s_spe_rip) if (r.seed) { const float t = r.t, a = -r.side_ * 2.4f * t * std::sqrt(t), b = r.side_ * 2.1f * t; const V3 up_{ 0, 0, 1 }, y = spe_round(r.y, up_, a); const auto to = [&](V3 e) { return spe_round(spe_round(e, up_, a), y, b); }; spe_shape(o, spe_ripped(r), to(r.x), y, to(r.z), 1 - smooth((t - .5f) / .35f), .08f + .92f * smooth((t - .12f) / .62f), t, r.seed); }
    for (const auto& c : s_spe_chill) if (c.v && body(c.v) && alive(c.v)) if (rsx_coat* r = more(o.coat, o.coats)) { const Hull h = hull(c.v); a3(r->at, out_there(c.v, h.mid)); a3(r->x, side(c.v)); a3(r->y, front(c.v)); a3(r->half, h.half); r->much = lim(spe_white(c), 0, 1); r->age = c.t; r->seed = c.seed; r->kind = 0; }
    for (const auto& p : s_spe_pillar) if (p.seed) if (rsx_column* r = more(o.column, o.columns)) {
        const float h = p.hit, k = smooth(p.t / .3f), u = 1 - std::exp(-11 * std::fmax(h, 0.f)), end = smooth((h - .4f) / (SPE_PILLAR - .4f)); a3(r->at, p.at - V3{ 0, 0, 3.4f }); r->radius = h < 0 ? 2.f : 2 + 5.5f * u * (1 - .6f * end); r->high = h < 0 ? 12 + 34 * k : 46 + (SPE_TALL - 46) * u; r->strength = h < 0 ? .35f * k * (1 - smooth((p.t - SPE_LANDS) / .3f)) : 1 - end; r->age = p.t; a3(r->rgb, h < 0 ? V3{ .2f, .7f, 2 } : V3{ .3f, 1, 3 } /* so blue that it is cold before the orange sky of a day map, too */); r->seed = p.seed; r->kind = 0; }
    for (const auto& t : s_spe_star) if (t.size) if (rsx_ring* r = more(o.ring, o.rings)) { const float k = lim(t.t / 1.6f, 0, 1); a3(r->at, t.at); a3(r->up, t.up); r->radius = t.size * (1 - (1 - lim(t.t / .45f, 0, 1)) * (1 - lim(t.t / .45f, 0, 1))) + 1; r->width = 5; r->high = 1.6f * (1 - k); r->strength = (1 - k) * (1 - k); r->age = t.t; a3(r->rgb, { 1.1f, 1.9f, 3.2f }); r->seed = t.seed; r->kind = 2; }
}
void spe_gone(Game& f, uint32_t v)
{
    for (auto& s : s_all) { Spe& q = s_spe[slot_of(s)]; if (!q.v) continue; if (q.him == v) q.him = 0; if (q.g.host) if (const uint32_t h = object(f, q.g.host); !h || h == v) { q.g.host = 0; if (q.g.is == SPE_SITS || q.g.is == SPE_FALLS) { spe_phase(q.g, SPE_FADES); q.g.go = { 0, 0, 14 }; } }
        if (q.v != v) continue; spe_dark(f, q.light[0]); spe_dark(f, q.light[1]); spe_no_body(f, q.body); hush(f, PLACE + 0x40u * slot_of(s) + 0x30); spe_faster(q, false); spe_unmet(f, q, false); if (q.hid && body(v)) spe_see(q, 1); q = Spe{}; }
    for (auto& c : s_spe_chill) if (c.v == v) spe_thaws(c); for (auto& r : s_spe_rip) if (r.of == v) r.of = 0;
}
float spe_locked(const Special& s) { return s.over || s.st < SPE_GHOST || s.st > SPE_CRASH ? -1.f : s.st == SPE_GHOST ? lim(1 - spe_of(s).g.age / SPE_LIFE, 0, 1) : 1.f; }
float spe_gauge(const Special& s) { const Spe& q = spe_of(s); return q.rides ? lim(1 - q.ride / SPE_RIDE_TIME, 0, 1) : 0; }
/* The computer driver: is there use in it now? The ghost needs room to turn; the ride a straight road through him. */
bool spe_worth(Game& f, const Special& s, const Man&, const Sight& o, int next, float& hold)
{
    hold = 0; if (next == 0) return o.l > (o.c > .5f ? 30.f : 90.f) && flees(o) < (o.c > 0 ? 300.f : 220.f);
    return next == 1 && o.c > .92f && o.l > 18 && flees(o) < 130 && std::fabs(o.r.z) < 6 && o.pace > 15 && !ahead(f, s.veh, unit(flat(o.r)), o.l + 60);
}
constexpr Kind SPE_KIND = {
    .says = "Spectre", .ready = SPE_READY, .reach = SPE_REACH, .has = spe_has, .enter = spe_enter, .tick = spe_tick, .input = spe_input, .aim = spe_aim, .word = spe_word, .may = spe_may, .runs_on = spe_runs_on,
    .off = spe_off, .follows = 1, .look = spe_look, .late = spe_late, .gauge = spe_gauge, .locked = spe_locked, .free_shot = 3, .passes = spe_passes, .drawn = spe_drawn,
    .on = spe_on, .draw = spe_draw, .gone = spe_gone, .prepare = rsx_live_draw_five_prepare,
    .worth = spe_worth, .rear = false, .busy = [](int st) { return st == SPE_RIDE || st == SPE_THROUGH; } };      /* the times and distances of the computer drivers are Minion's (the defaults) */

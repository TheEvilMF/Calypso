// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * FAR DETAIL (PC SETTINGS, page EFFECTS): nothing is swapped for its rough far-away version any more. BCUS98106 1.06.
 *
 * Models: a "Lod" node of a scene (u8 1, u8 children, centre +8, from +0x18 on pointers to {near, far, 0, child}) draws its first child with far^2 > distance^2 * [LOD], beyond the last one nothing. In a
 * level four of five have one child only: a prop that vanishes, at 150 to 1250 feet. The rest are swapped for rougher ones. Four routines choose, called through a table: 3C0818 and 3BFEF0, which it
 * calls itself (the picture, with a fade; the next child is taken while textures of this one are missing), 3C0618 (small extra pictures), 3C0A2C (shadows). In front of them:
 *   several children: the first one that can be drawn, as far as the last one would have been seen. The large near models are only in memory up to a distance of their own (3B9AB0 fetches and drops them), and a
 *     mesh that is not there is left out without a word: masts, spires and a water tower were gone. So a model counts only while all of it is there; what is fetched, and when, stays the title's business
 *   one child: seen up to MOST times further
 * Cars: the makers draw the far models of an enemy larger than he is (1.1 to 1.6 times), so that he can be seen and hit; trucks are left as they are. The best model gets the same size: as much as the largest
 * mesh of the last level is larger than that of the level before, about the point both have in common (the ground below the wheels). Done as the format's own scale node does it (3C0B80): a matrix more on
 * the walk's stack, which gives it back by itself. The hull of a shield is a node of its own and takes the size of its car.
 * A picture has room for 4096 pieces, a frame for 16384; what comes later is left out without a word, and it would be houses. So a picture gets the better models up to s_room pieces only, then the title's
 * own choice (it needs up to 1800 itself, and twice as much for a moment while one model fades into another). s_room begins at nothing, because everything would change at once, grows by a few pieces a
 * picture and gives way fast when a picture gets full. The reach of the small things does the same, earlier.
 * The added cars' wheels, guns and people are nodes of their own beside the body, with one child that ends where the near body ends (200 ft; the body's far models have wheels in them). So while the near body is drawn farther away, they are, too:
 *     s_near keeps for each car whether it was the near body the last time.
 * Particles: a type's row has the distance beyond which 695140 leaves a running emitter out of a view and 690C70 and its sisters do not even start a short one; a running emitter keeps its own copy. There
 * are 128 emitters for everything: when they run short, far ones do not start any more.
 *   TM_DETAIL=1            on
 *   TM_DETAIL_LIVE=<file>  testing: "<0/1> <most times further> <least distance of the particles>", read again and again
 */
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "tm_guest.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t VIEW = 0x0010E840u /* the title's last word before a view is drawn */, LOD = 0x00F51BF8u, DRAWER = 0x00F6BBB4u /* +4: pieces so far */, MAIN = 0x01966DC4u, LIMIT = 0x01966DC0u, FRAME = 0x01966DBCu /* pieces of the pictures before */;
constexpr uint32_t EYE = 0x01768DC0u, MATRIX = 0x01768AE3u, MATRICES = 0x017680C0u, SIZES = 0x017688C0u /* how large each of the 32 matrices makes things */, WHO = 0x01768AE4u /* the drawn thing's own data */;
constexpr uint32_t ROOM = 2200u, FRAME_ROOM = 8000u, HIGH = 2000u, LOW = 1700u, FULLEST = 2700u;
constexpr uint32_t TYPES = 0x00F6C1F8u, TYPE = 0x50u, T_FAR = 0x34u, NTYPES = 0xB9u, FREE = 0x00F6BCD0u /* free share of the emitters */;
constexpr uint32_t EMITTERS = 0x0196C690u, EMITTER = 0x1670u, NEMITTERS = 128u, E_SCALE = 0x1628u, E_FAR = 0x1640u, E_TYPE = 0x165Cu, E_USED = 0x1667u;
float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void wf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }

std::atomic<int> s_want{ -1 };
bool s_on; float s_most = 4, s_least = 5000;      /* what "on" means */
float s_reach = 1, s_room; uint32_t s_seen;               /* how much further small things are seen now; pieces of the last picture */

float distance2(uint32_t n)      /* from the eye, as the title works it out */
{
    const uint32_t m = MATRICES + 0x40u * vm_read8(MATRIX); const float x = rf(n + 8), y = rf(n + 12), z = rf(n + 16); float s = 0;
    for (uint32_t i = 0; i < 12; i += 4) { const float d = x * rf(m + i) + y * rf(m + 16 + i) + z * rf(m + 32 + i) + rf(m + 48 + i) - rf(EYE + i); s += d * d; }
    return s;
}
uint32_t rel(uint32_t a) { const uint32_t v = vm_read32(a); return v ? a + v : 0; }
struct Ball { float y, z, r; };
void largest(uint32_t n, Ball& b, int& left)      /* the largest mesh below a node */
{
    if (!n || --left < 0) return; const uint32_t t = vm_read8(n), kids = t == 7 ? 1 : vm_read8(n + 1);
    if (t == 6) { if (rf(n + 0x1C) > b.r) b = { rf(n + 0x14), rf(n + 0x18), rf(n + 0x1C) }; }
    else if (t == 7 || t == 9) for (uint32_t i = 0; i < kids; i++) largest(rel(n + 8 + 4 * i), b, left);
    else if (t == 1) for (uint32_t i = 0; i < kids; i++) if (const uint32_t q = rel(n + 0x18 + 4 * i)) largest(rel(q + 12), b, left);
}
struct Growth { uint32_t who, node; float from[2], size[2], ground; } s_cars[32]; uint32_t s_next;
const Growth* growth(uint32_t n, uint32_t kids)      /* of the car this node belongs to; nothing: it is drawn as it is */
{
    const uint32_t who = vm_read32(WHO); const Growth* its = nullptr;
    for (const Growth& g : s_cars) if (g.who == who && who) { if (g.node == n) return &g; its = &g; }
    const uint32_t q = rel(n + 0x18 + 4 * (kids - 2)), last = rel(n + 0x18 + 4 * (kids - 1)); const float a = rf(rel(n + 0x18) + 4), b = rf(q + 4);
    if (kids == 3 ? a < 200 || a > 300 || b < 500 || b > 800 : a < 600 || a > 700) return its;
    Ball x{}, y{}; int left = 200; largest(rel(q + 12), x, left); left = 200; largest(rel(last + 12), y, left); if (x.r < 4 || x.r > 24) return its;
    const float more = y.r / x.r, ground = (y.z - more * x.z) / (1 - more); if (!(more > 1.1f && more < 1.6f && ground > -7 && ground < 1)) return its;
    Growth& g = s_cars[s_next++ % 32]; const float one = 1 + .6f * (more - 1); g = kids == 3 ? Growth{ who, n, { a, b }, { one, one * more }, ground } : Growth{ who, n, { a, 1e9f }, { more, more }, ground }; return &g;
}
void grow(const Growth& g, float d2)
{
    const uint32_t at = vm_read8(MATRIX); if (at > 24 || fabsf(rf(SIZES + 16 * at) - 1) > .03f) return;      /* inside a car that has grown already */
    const float d = sqrtf(d2); float s = 1; for (int i = 0; i < 2; i++) { const float t = (d - g.from[i] * .85f) / (g.from[i] * .15f), was = i ? g.size[0] : 1; if (t > 0) s = was + (g.size[i] - was) * (t < 1 ? t : 1); }
    if (s < 1.01f) return;
    const uint32_t m = MATRICES + 0x40 * at, to = m + 0x40;
    for (uint32_t i = 0; i < 16; i += 4) { for (uint32_t k = 0; k < 48; k += 16) wf(to + k + i, rf(m + k + i) * s); wf(to + 48 + i, rf(m + 48 + i) + (1 - s) * g.ground * rf(m + 32 + i)); wf(SIZES + 16 * at + 16 + i, rf(SIZES + 16 * at + i) * s); }
    vm_write8(MATRIX, (uint8_t)(at + 1));
}
template <int K> tm_ppu_fn s_old;
/* a mesh that comes and goes: +13 is 4, +42 is 1 while it is there, +28 is the distance at which it is dropped */
bool there(uint32_t mesh, float d) { return !mesh || vm_read8(mesh + 0x13) != 4 || (vm_read16(mesh + 0x42) == 1 && d < rf(mesh + 0x28)); }
bool below(uint32_t n, float d, int& left)      /* everything below a node; what a switch or damage chooses from is not asked */
{
    if (!n || --left < 0) return true; const uint32_t t = vm_read8(n); uint32_t at = 8, many = vm_read8(n + 1);
    switch (t) { case 6: return there(rel(n + 8), d); case 7: many = 1; break; case 9: break; case 2: at = 0x18; break; case 0x10: at = 0xC; many = 1; break; case 0x11: at = 0x28; break; case 0xE: at = 0x38; break; default: return true; }
    for (uint32_t i = 0; i < many; i++) if (!below(rel(n + at + 4 * i), d, left)) return false;
    return true;
}
bool can_be_drawn(uint32_t q, float d)      /* q: {near, far, how many such meshes, child, their nodes} */
{
    const uint32_t many = vm_read32(q + 8); int left = 64;
    for (uint32_t i = 0; i < many && i < 64; i++) if (const uint32_t node = rel(q + 0x10 + 4 * i)) if (!there(rel(node + 8), d)) return false;
    return below(rel(q + 12), d, left);
}
/* A car whose near body is drawn, and where that would have ended: for the picture, the extra pictures, the shadows. The body comes before the wheels in all of their files. */
struct Near { uint32_t who; float end; bool is; } s_near[3][32]; uint32_t s_near_next[3];
constexpr int near_of(int K) { return K == 3 ? 0 : K; }      /* 3 calls 0 */
void near_is(int g, uint32_t who, float end, bool is)
{
    if (!who) return; for (Near& n : s_near[g]) if (n.who == who) { n.end = end; n.is = is; return; }
    s_near[g][s_near_next[g]++ % 32] = { who, end, is };
}
const Near* with_body(int g, uint32_t who, float far) { if (who && far >= 200 && far <= 300) for (const Near& n : s_near[g]) if (n.who == who) return n.end == far ? &n : nullptr; return nullptr; }
uint32_t s_calls[4], s_changed[4], s_not_there;
template <int K> void choose(ppu_context* c)      /* K: 0 and 3 the picture, 1 extra pictures, 2 shadows */
{
    s_calls[K]++;
    const uint32_t n = (uint32_t)c->gpr[3], d = vm_read32(DRAWER), pieces = d ? vm_read32(d + 4) : 0, kids = vm_read8(n + 1);
    if (d == MAIN && pieces > s_seen) s_seen = pieces;
    const uint32_t who = vm_read32(WHO); const auto end_of = [&](uint32_t i) { return rf(rel(n + 0x18 + 4 * i) + 4); };
    const bool body = kids == 3 && end_of(0) >= 200 && end_of(0) <= 300 && end_of(1) >= 500 && end_of(1) <= 800 && end_of(2) == 10000.f;      /* of a car; some levels have props built like one, they end at 1200 to 2000 ft, and what else belongs to the level is no wheel of theirs */
    if (const Near* near_ = kids == 1 ? with_body(near_of(K), who, end_of(0)) : nullptr) {      /* his wheels: there with the near body, however full the picture is, and not beside a far one, which has its own */
        const float e = end_of(0), d2 = distance2(n); if (!near_->is || d2 <= .5f * e * e) { s_old<K>(c); return; }
        s_changed[K]++; const uint32_t was = vm_read32(LOD); wf(LOD, rf(LOD) * .25f * e * e / d2); s_old<K>(c); drain(c); vm_write32(LOD, was); return; }
    if (pieces >= (uint32_t)s_room || vm_read32(FRAME) + pieces > FRAME_ROOM || !kids) { if (body) near_is(near_of(K), who, end_of(0), false); s_old<K>(c); return; }
    const float d2 = distance2(n), far_off = sqrtf(d2), further = K == 2 ? 1.f : 1.f / (s_reach * s_reach); float k = 1; const Growth* car = nullptr;      /* what is new in the distance throws no shadow there */
    const uint32_t last = rel(n + 0x18 + 4 * (kids - 1)); const float far = rf(last + 4);
    if (kids == 1) { if (d2 >= far * far && d2 * further < far * far && can_be_drawn(last, far_off)) k = further; }
    else {
        uint32_t own = 0; for (; own < kids; own++) { const float f = rf(rel(n + 0x18 + 4 * own) + 4); if (d2 < f * f) break; }      /* the title's choice; kids: it would draw nothing */
        if (own < kids || d2 * further < far * far) for (uint32_t i = 0; i < own; i++) {
            if (!can_be_drawn(rel(n + 0x18 + 4 * i), far_off)) { s_not_there++; continue; }
            const float from = i ? rf(rel(n + 0x18 + 4 * (i - 1)) + 4) * 1.0005f : 0; k = from * from / (d2 > 1 ? d2 : 1); break; }
        if (body) near_is(near_of(K), who, end_of(0), !own || k == 0);
        if (far == 10000.f) car = growth(n, kids);
    }
    if (k != 1) s_changed[K]++; const uint32_t was = vm_read32(LOD); wf(LOD, rf(LOD) * k); s_old<K>(c); drain(c); vm_write32(LOD, was);
    if (car && (uint32_t)c->gpr[3] == rel(rel(n + 0x18) + 12)) grow(*car, d2);
}
/* The walk over a scene (tmrs/crates/tm_native) calls the routines it knows directly and any other address the usual way. So the title's record of the routine (its .opd entry, the first word) names an
 * address of ours while FULL is on, and holds what it always held while it is off. */
template <int K> void hook(uint32_t at, uint32_t record, bool on)
{
    static bool known; const uint32_t ours = at + 4;      /* in the middle of the routine: no function begins there */
    if (!known) {
        if (vm_read32(record) != at || ppu_lookup_function(ours) || !(s_old<K> = ppu_lookup_function(at))) { fprintf(stderr, "[detail] routine 0x%08X is not where it should be\n", at); return; }
        ppu_register_function(ours, choose<K>); known = true;
    }
    vm_write32(record, on ? ours : at);
}

void particles(float least, bool running)      /* 0: as on the disc */
{
    static float was[NTYPES], put[NTYPES]; static bool known;      /* put: what we wrote. Something else there: the new cars bring effects of their own with a match, that is the original then */
    for (uint32_t i = 0; i < NTYPES; i++) if (const float now = rf(TYPES + TYPE * i + T_FAR); !known || now != put[i]) was[i] = now;
    known = true;
    auto far_of = [&](uint32_t i) { return was[i] < least ? least + 1 : was[i]; };      /* + 1: theirs are 5000 too, ours must be told apart */
    for (uint32_t i = 0; i < NTYPES; i++) wf(TYPES + TYPE * i + T_FAR, put[i] = far_of(i));
    for (uint32_t i = 0; running && i < NEMITTERS; i++) { const uint32_t e = EMITTERS + EMITTER * i, t = vm_read32(e + E_TYPE); if (vm_read8(e + E_USED) && t < NTYPES) wf(e + E_FAR, far_of(t) * rf(e + E_SCALE)); }
}
bool s_short;      /* of emitters */
void turn(bool on)
{
    s_on = on; s_short = false; s_reach = 1; s_room = 0; s_seen = 0; memset(s_cars, 0, sizeof s_cars); memset(s_near, 0, sizeof s_near); hook<0>(0x003BFEF0u, 0x00F14BD0u, on); hook<1>(0x003C0618u, 0x00F14BD8u, on); hook<2>(0x003C0A2Cu, 0x00F14BE8u, on); hook<3>(0x003C0818u, 0x00F14BE0u, on); particles(on ? s_least : 0, true);
    fprintf(stderr, "[detail] far detail: %s\n", on ? "full" : "original"); fflush(stderr);
}
void live()      /* testing */
{
    static const char* const file = getenv("TM_DETAIL_LIVE"); static unsigned n; if (!file) return;
    static uint32_t most_now, full; const uint32_t p = vm_read32(MAIN + 4); if (p > most_now) most_now = p; if (p >= vm_read32(LIMIT)) { full++; fprintf(stderr, "[detail] PICTURE FULL: %s, %u pieces, room %.0f, reach %.2f\n", s_on ? "full" : "original", p, s_room, s_reach); }
    if (n++ % 600 == 599) { fprintf(stderr, "[detail] %s: up to %u pieces, pictures with something left out %u, reach %.2f, room %.0f, free emitters %.2f%s, chosen %u %u %u %u, changed %u %u %u %u, not in memory %u\n", s_on ? "full" : "original", most_now, full, s_reach, s_room, rf(FREE), s_short ? ", short" : "", s_calls[0], s_calls[3], s_calls[1], s_calls[2], s_changed[0], s_changed[3], s_changed[1], s_changed[2], s_not_there); s_not_there = 0; fflush(stderr); most_now = 0; memset(s_calls, 0, sizeof s_calls); memset(s_changed, 0, sizeof s_changed); }
    if (n % 32) return;
    int on = 0; float most = 4, least = 5000; FILE* f = fopen(file, "r"); if (!f) return; const int k = fscanf(f, "%d %f %f", &on, &most, &least); fclose(f); if (k < 1) return;
    if (most != s_most || least != s_least) { s_most = most; s_least = least; if (s_on && on) turn(true); }
    s_want = on != 0;
}
tm_ppu_fn s_view;
void on_view(ppu_context* c)
{
    s_view(c); drain(c); live();
    int w = s_want.load(std::memory_order_relaxed); if (w < 0) { const char* e = getenv("TM_DETAIL"); s_want = w = e && *e == '1'; }
    if ((w != 0) != s_on) turn(w != 0);
    if (!s_on) return;
    static double was; const uint64_t u = vm_read64(0x017DFD70u); double now; memcpy(&now, &u, 8); if (now < was) memset(s_cars, 0, sizeof s_cars), memset(s_near, 0, sizeof s_near); was = now;      /* the match's clock began again: other cars may lie where the old ones were */
    if (s_seen > HIGH) s_reach *= .92f; else if (s_seen < LOW) s_reach *= 1.01f;
    if (s_seen > FULLEST) s_room *= .85f; else if (s_room < ROOM && s_seen < FULLEST - 200) s_room += 12;
    s_reach = s_reach < 1 ? 1 : s_reach > s_most ? s_most : s_reach; s_seen = 0;
    if (const float left = rf(FREE); s_short ? left > .5f : left < .3f) { s_short = !s_short; particles(s_short ? 0 : s_least, false); }
}
}

void tm_detail_set(bool full) { s_want = full; }      /* the options page */
void tm_detail_install(void)      /* on the game's thread, once the loader has registered its functions */
{
    static bool done; if (done) return; done = true; s_view = ppu_lookup_function(VIEW);
    if (s_view) ppu_register_function(VIEW, on_view); else fprintf(stderr, "[detail] no function 0x%08X\n", VIEW);
}

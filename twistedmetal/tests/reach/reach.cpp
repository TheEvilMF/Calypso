// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Whom the specials of the added cars reach: reach.py */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
constexpr float MINION_BIG = 2, MINION_ROAD = -3.5f; constexpr float mn_height(float z) { return (z - MINION_ROAD) * MINION_BIG + MINION_ROAD; }
struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } float len(V3 a) { return std::sqrt(dot(a, a)); } V3 unit(V3 a) { return a * (1 / (len(a) + .001f)); } float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
V3 flat(V3 v) { v.z = 0; return v; } V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
/* ---- the made-up world: a level road at 0; car 1 is Thumper. A car's place is 3.5 ft over the road ---- */
enum { MINION = 5, IDLE = 0, THM_LEAP = 0x18, THM_LAND = 0x19, SLOTS = 1, IGNITE, JET }; constexpr uint32_t V_TYPE = 0x68, V_PAD = 0x4CDC, V_SHIELD = 0x4D4C;
struct Car { V3 at, x{ 1, 0, 0 }, y{ 0, 1, 0 }, z{ 0, 0, 1 }, v, w, half, mid; uint32_t type = 910, shape = 0xEF92E8u; bool minion = false; } s_car[4]; int s_cars = 3, s_landed; bool s_air;
struct Special { uint32_t veh, target; int st; }; struct Ground { float z, up; bool moves; }; struct Game { uint32_t virt(uint32_t, uint32_t) { return s_air; } }; struct Fall { int on, stood; float z; };
struct Entry { int special; }; struct TmNewCar { const Entry* entry; }; const TmNewCar* tm_newcar_body(uint32_t v) { static const Entry e{ MINION }; static const TmNewCar c{ &e }; return v < 4 && s_car[v].minion ? &c : nullptr; }
/* car v; its body 0x100 v; its shape 0x1000 v */
uint32_t rigid(uint32_t v) { return 0x100 * v; } uint32_t rd(uint32_t a) { if (a >= V_TYPE && a < V_TYPE + 4) return s_car[a - V_TYPE].type; if (a < 0x500 && (a & 0xFF) == 0x10) return (a >> 8) * 0x1000; if (a >= 0x1000 && a < 0x4000 && !(a & 0xFFF)) return s_car[a >> 12].shape; return 0; }
V3 rv(uint32_t a) { const Car& c = s_car[a >> 12]; return (a & 0xFFF) == 0x20 || (a & 0xFFF) == 0x30 && c.shape == 0xEF8DB0u ? c.half : c.mid; } float rf(uint32_t) { return 0; }
V3 place(uint32_t v) { return s_car[v].at; } V3 side(uint32_t v) { return s_car[v].x; } V3 front(uint32_t v) { return s_car[v].y; } V3 up(uint32_t v) { return s_car[v].z; } V3 speed(uint32_t v) { return s_car[v].v; } V3 turning(uint32_t v) { return s_car[v].w; } V3 out_there(uint32_t v, V3 p) { return place(v) + side(v) * p.x + front(v) * p.y + up(v) * p.z; }
bool alive(uint32_t) { return true; } bool enemy(uint32_t a, uint32_t b) { return a != b; } bool person(uint32_t) { return false; } uint32_t player(uint32_t v) { return v; } template <class T> void each_car(T fn) { for (int i = 1; i < s_cars; i++) fn((uint32_t)i); }
bool ground(Game&, V3 p, float down, Ground& g) { if (p.z + 9 < 0 || p.z - down > 0) return false; g = { 0, 1, false }; return true; } bool deadly(Game&, V3) { return false; } void tell(const char*, ...) {} void sound(Game&, Special&, uint32_t) {} uint32_t handle(Game&, uint32_t v) { return v; } void done(Game&, Special&, int) { s_landed = 99; }
void skull_place(Special&, V3) {} void speeds(Game&, uint32_t v, V3 a, V3 w) { s_car[v].v = a; s_car[v].w = w; } void enter(Game&, Special&, int, uint32_t on) { s_landed = (int)on; }
/* Do the hard boxes of Thumper and car c lie over each other, seen from above (corners and edges, by points: nothing of the program's own text)? grown: so much larger all round. */
bool lies_over(int c, float grown = 0) { const Car &m = s_car[1], &k = s_car[c]; if (len(flat(m.at - k.at)) > m.half.y + k.half.y + 6 + grown) return false; for (float a = -1; a <= 1.001f; a += .125f) for (float b = -1; b <= 1.001f; b += .0625f) { const V3 r = m.at + m.x * (m.mid.x + a * m.half.x) + m.y * (m.mid.y + b * m.half.y) - k.at; if (std::fabs(dot(r, k.x) - k.mid.x) < k.half.x + grown && std::fabs(dot(r, k.y) - k.mid.y) < k.half.y + grown) return true; } return false; }
#define SPIN template <class P> V3 spin_to(const P& a, const P& b) { return (cross(a.x, b.x) + cross(a.y, b.y) + cross(a.z, b.z)) * .5f; }
SPIN
#include "reach_now.h"
#ifdef OLD
#include "reach_old.h"
#endif
struct Kind { const char* name; V3 half, mid, seen; uint32_t type, shape; bool minion, high, very_long; };      /* the boxes out of the cars' .hkx (hkx_car.py), 12-30; seen: half of what one sees of him */
const Kind KINDS[] = { { "Reaper (smallest)", { 3.09f, 4.65f, 2.65f }, { 0, -.12f, .83f }, {}, 902, 0xEF92E8u, false, false, false }, { "Thumper", { 3.57f, 9.64f, 1.17f }, { 0, -.37f, -.38f }, {}, 910, 0xEF92E8u, false, false, false }, { "Roadkill", { 3.55f, 8.88f, 1.94f }, { 0, .25f, .87f }, {}, 914, 0xEF92E8u, false, false, false },
    { "Outlaw", { 3.84f, 9.68f, 3.01f }, { 0, .14f, .89f }, {}, 912, 0xEF92E8u, false, false, false }, { "road boat (longest)", { 3.94f, 12.37f, 2.45f }, { 0, 1.12f, .62f }, {}, 913, 0xEF92E8u, false, false, false }, { "tank (widest)", { 7.2f, 12.22f, 4.69f }, { 0, .41f, -.41f }, {}, 904, 0xEF92E8u, false, false, false }, { "White Widow", { 7.2f, 6.96f, 2.07f }, { 0, -1.74f, .91f }, {}, 910, 0xEF92E8u, false, false, false },
    { "Sweet Tooth", { 4.66f, 9.36f, 4.38f }, { 0, -.33f, 1.13f }, {}, 905, 0xEF8DB0u, false, false, false }, { "tow truck", { 4.73f, 11.41f, 3.79f }, { 0, -.56f, 2.34f }, {}, 908, 0xEF92E8u, false, true, false }, { "Mr. Slam", { 4.85f, 12.1f, 4.52f }, { 0, 2, 2.98f }, {}, 910, 0xEF92E8u, false, true, false },
    { "DARKSIDE", { 6.51f, 20.66f, 6.46f }, { 0, -.52f, 2.63f }, {}, 900, 0xEF8DB0u, false, true, true }, { "DARK TOOTH", { 6.6f, 19.6f, 7.4f }, { 0, 1.8f, 5.85f }, {}, 910, 0xEF92E8u, false, true, true }, { "MINION", { 6.5f, 22.2f, 4.8f }, { 0, 1.8f, 3.9f }, { 9.7f, 22.2f, 8.1f }, 910, 0xEF92E8u, true, true, true } };
Car car(const Kind& k, V3 at, float yaw = 0) { Car c; c.half = k.half; c.mid = k.mid; c.type = k.type; c.shape = k.shape; c.minion = k.minion; c.at = at; c.x = { std::cos(yaw), -std::sin(yaw), 0 }; c.y = { std::sin(yaw), std::cos(yaw), 0 }; return c; }
int bad; void point(bool ok, const char* what, const char* who, double a, double b) { if (!ok && bad++ < 20) printf("BAD  %s, %s: %.2f %.2f\n", who, what, a, b); }
int main()
{
    printf("1. Scorcher: he falls on a car and beside it. Of 100 falls that end on its roof, so many hit it (now%s)\n",
#ifdef OLD
           " | before"
#else
           ""
#endif
    );
    for (const Kind& k : KINDS) {
        int roofs = 0, hits = 0, was_hits = 0, beside = 0, wrong = 0, was_wrong = 0, differs = 0, third = 0, was_third = 0;
        for (const float fps : { 30.f, 60.f, 120.f, 165.f }) for (int dives = 0; dives < 2; dives++) for (int yaw = 0; yaw < 8; yaw++) for (float x = -26; x <= 26; x += 2.6f) for (float y = -38; y <= 38; y += 3.8f) {
            const float a = .7854f * (float)yaw; const V3 at{ x, y, 42 }; const auto set = [&] { s_car[2] = car(k, { 0, 0, 3.5f }); s_car[3] = car(KINDS[2], { k.half.x + 6.5f + (k.minion ? 3.2f : 0.f), 9, 3.5f }); s_cars = 4; };      /* a third car, Roadkill, stands right beside him */
            set(); const Fall n = now::fall(at, a, fps, dives); const bool roof = n.stood == 2 || lies_over(2, -1.5f), clear = !lies_over(2, k.minion ? 4.f : 1.f) && std::hypot(x, y) > 11;
            if (roof) roofs++, hits += n.on == 2, third += n.on == 3; else if (clear) beside++, wrong += n.on == 2;
#ifdef OLD
            set(); const Fall o = old::fall(at, a, fps, dives); if (roof) was_hits += o.on == 2, was_third += o.on == 3; else if (clear) was_wrong += o.on == 2; differs += o.on != n.on || o.z != n.z;
#endif
        }
        printf("  %-20s roof %3.0f of 100 | %3.0f, the car beside instead %2.0f | %2.0f;  beside him %5d falls, wrongly hit %d | %d%s\n", k.name, 100. * hits / roofs, 100. * was_hits / roofs, 100. * third / roofs, 100. * was_third / roofs, beside, wrong, was_wrong, k.high ? "" : differs ? "  DIFFERENT FROM BEFORE" : "");
        if (k.high) { point(hits == roofs, "he stands on the roof and nothing happens", k.name, hits, roofs); point(!wrong, "he lands beside him and hits him", k.name, wrong, beside); } else point(!differs, "not as before", k.name, differs, 0); }
    printf("\n2. Reaches to a car's middle: from the front and from the side, how far the middle of the fire (whirl, ring ..) may be from his bumper (or side); below 0: it must be so deep in him (now%s)\n",
#ifdef OLD
           " | before"
#else
           ""
#endif
    );
    using Ask = bool (*)(uint32_t, V3); struct { const char* name; Ask now, old; } asks[] = {
#ifdef OLD
#define A(n) { #n, now::n, old::n }
#else
#define A(n) { #n, now::n, nullptr }
#endif
        A(pool), A(spin), A(cyclone), A(devil), A(skull), A(slam), A(mark), A(fire) };
    for (const auto& q : asks) {
        printf("  %-8s", q.name); for (const Kind& k : KINDS) {
            s_car[2] = car(k, { 0, 0, 3.5f }, .3f); const V3 seen = k.minion ? k.seen : k.half; const auto far_ = [&](Ask is, V3 way) { float l = 0; for (float x = 0; x < 80; x += .05f) if (is(2, place(2) + (s_car[2].x * way.x + s_car[2].y * way.y) * x)) l = x; return l; };
            const float n = far_(q.now, { 0, 1, 0 }), m = far_(q.now, { 1, 0, 0 }); float o = n, p = m; if (q.old) o = far_(q.old, { 0, 1, 0 }), p = far_(q.old, { 1, 0, 0 }); const float nose = seen.y, flank = seen.x;
            if (k.very_long) { printf("  %s front %.1f | %.1f, side %.1f | %.1f", k.name, n - nose, o - nose, m - flank, p - flank); point(n >= o && m >= p && n - o < 10.5f, "a reach is out of measure", k.name, n, o); }
            else if (q.old) for (float x = -60; x <= 60; x += .37f) for (float y = -60; y <= 60; y += .37f) for (const float z : { 0.f, 3.5f, 6.f }) if (q.now(2, { x, y, z }) != q.old(2, { x, y, z })) { point(false, "not as before", k.name, x, y); x = y = 99; break; } }
        /* the longest of the others: as deep in Minion's, Darkside's, Dark Tooth's nose as in his, half a foot more or less */
        s_car[2] = car(KINDS[4], { 0, 0, 3.5f }); float boat = 0; for (float y = 0; y < 80; y += .05f) if (q.now(2, { 0, y, 3.5f })) boat = y; boat -= KINDS[4].half.y; printf("  (road boat front %.1f)\n", boat);
        for (const Kind& k : KINDS) if (k.very_long) { s_car[2] = car(k, { 0, 0, 3.5f }); float l = 0; for (float y = 0; y < 80; y += .05f) if (q.now(2, { 0, y, 3.5f })) l = y; point(std::fabs(l - (k.minion ? k.seen.y : k.half.y) - boat) < .5f, "not as deep as in the longest of the others", k.name, l, boat); } }
    printf("\n%d wrong\n", bad); return bad != 0;
}

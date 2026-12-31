// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ELECTRIC CAGE online, package D: everybody starts and comes back inside the area that stands (plan: our notes 3.3). BCUS98106 1.06.
 *
 * The title knows some 45 places on a whole map where a car may start, one or none of them in most areas. So 18 more an area are put into its table of driving points, on roads that are there (tm_cage_points.h, made by tools/cage_points.py):
 *   LOADED  the table was read from the disc and the title is about to make its lists of it (0053F1D0): ours are hung on behind the others, each in the middle of a road that goes both ways, so the computer drivers' ways stay as they are.
 *           The first way of a point is where the car looks (00066E68): along the road. Height: that routine asks for the ground within 20 ft above and below the point and adds the car's own height.
 *   LISTS   the numbers 0 to 17 of the three lists (people, computer drivers, the truck) are the 18 places of the area that stands; they are exchanged when the ring moves. So the title's words about a number (message 18h) stay as they are.
 *   CHOICE  005460B0: tm_cage_pick.h, never the title's own (it would let all come out at one place, and its marks would stay behind in areas the ring has left).
 *   PUT     00066E68, the title sets a car down: if somebody has come to that very place since it was chosen, or the ring has moved, another place is taken at the last moment.
 *
 * Test switches of our own builds (tm_test_env.h): TM_CAGE_PLACES=1 (or TM_CAGE_LOG=1) a line for every car that is set down, and one a second and a half later: where it stands, what is near it. TM_CAGE_DIE=<s>: every so many seconds the next driver of this PC dies.
 */
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <algorithm>
#include "tm_cage.h"
#include "tm_cage_pick.h"
#include "tm_cage_places.h"
#include "tm_cage_points.h"
#include "tm_guest.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "tm_watch_in.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

using namespace tm_watch_in;
namespace {
constexpr uint32_t POINTS = 0x017E73A0u, T_TABLE = 4u, T_ROOM = 1536u, T_COUNT = 0xD0u, SIZE = 0x40u, MARKS = 0x14u, NUMBER_OF = 0x6Cu /* of a driver: the number of his place */, STAMP_OF = 0x74u, NET_CLOCK = TM_AT_NET_CLOCK, V_ASKS = 0x4D90u /* the title would look for a place itself (005423E0) */, V_KIND = 0x94u, N_AT = 0x40u, N_NOSE = 0x20u /* where the car looks */;
constexpr uint32_t LIST[3] = { 0x1928u, 0x1A28u, 0x1AA8u }, COUNT[3] = { 0x24CB4u, 0x24CB8u, 0x24CBCu }, HOLDS[3] = { 64, 32, 32 };      /* people, computer drivers, the truck */
constexpr uint32_t NUMBER = 0x0156CF30u /* this PC's */, LOADED = 0x0053F1D0u, SET_CAR = 0x00066E68u, SET_FLYER = 0x0011E2D8u;
tm_ppu_fn s_loaded, s_set_car, s_set_flyer; const TmCageMap* s_map; int s_area, s_before /* the area whose places the lists had until the ring moved */; bool s_late; uint32_t s_title[3][65];      /* the title's own lists, and how long they are */

void wf(uint32_t a, float f) { union { float f; uint32_t u; } x; x.f = f; vm_write32(a, x.u); }
uint32_t at(uint32_t point) { return vm_read32(POINTS + T_TABLE) + SIZE * point; }
bool s_bots;      /* this PC drives the computer drivers: the session's master, not always the host of the room */
bool logs() { static const bool on = tm_test_env("TM_CAGE_PLACES") || tm_test_env("TM_CAGE_LOG"); return on; }

/* ---- the table ---- */
bool links(const TmCageMap& m, bool write)      /* node leads to `now` instead of `old`, and is reached from it */
{
    for (uint32_t i = 0; i < m.links; i++) { const TmCageLink& l = m.link[i]; const uint32_t p = at(l.node); int ways = 0;
        for (uint32_t list : { 0x20u, 0x30u }) for (uint32_t k = 0; k < 5; k++) if (k < vm_read8(p + (list == 0x20u ? 0x1Fu : 0x1Eu)) && vm_read16(p + list + 2 * k) == l.old) { ways++; if (write) vm_write16(p + list + 2 * k, l.now); }
        if (ways < 2 && !write) { fprintf(stderr, "[cage] point %u does not lead to %u and back\n", l.node, l.old); return false; } }
    return true;
}
void append(const TmCageMap& m)
{
    for (uint32_t k = 0; k < SIZE; k += 4) vm_write32(at(m.own + m.points) + k, vm_read32(at(m.own) + k));      /* the end mark of the file stands behind ours again */
    for (uint32_t i = 0; i < m.points; i++) { const TmCagePoint& c = m.point[i]; const uint32_t p = at(m.own + i); uint32_t like = c.ahead; for (int k = 0; like >= m.own && k < 64; k++) like = m.point[like - m.own].ahead; if (like >= m.own) like = 0;
        for (uint32_t k = 0; k < SIZE; k += 4) vm_write32(p + k, vm_read32(at(like) + k));      /* the part of the map and the width of the road are those of the next point of the title */
        wf(p, c.x); wf(p + 4, c.y); wf(p + 8, c.z); vm_write32(p + 12, 0); vm_write16(p + 0x10, (uint16_t)(m.own + i)); vm_write8(p + 0x12, 0); vm_write8(p + 0x13, 0); vm_write16(p + MARKS, 0); vm_write8(p + 0x1A, 0); vm_write8(p + 0x1C, 0); vm_write8(p + 0x1E, 2); vm_write8(p + 0x1F, 2);
        for (uint32_t list : { 0x20u, 0x30u }) { vm_write16(p + list, c.ahead); vm_write16(p + list + 2, c.behind); for (uint32_t k = 2; k < 5; k++) vm_write16(p + list + 2 * k, list == 0x20u ? 0xFFFF : 0); } vm_write16(p + 0x2A, 0); vm_write16(p + 0x2C, 0); vm_write16(p + 0x2E, 0); vm_write16(p + 0x3A, 0xFFFF); vm_write16(p + 0x3C, 0xFFFF); vm_write16(p + 0x3E, 0); }
    links(m, true); vm_write32(POINTS + T_COUNT, m.own + m.points);
}
void lists(int area)
{
    for (int l = 0; l < 3; l++) { for (uint32_t k = 0; k < HOLDS[l]; k++) { const uint32_t p = s_map->place[area][k % 18]; vm_write32(POINTS + LIST[l] + 4 * k, p); if (!l) vm_write16(at(p) + MARKS, vm_read16(at(p) + MARKS) & ~2u); } vm_write32(POINTS + COUNT[l], 18); }
    s_before = s_area; s_area = area;
}
bool ours() { return s_map && vm_read32(POINTS + T_COUNT) == s_map->own + s_map->points; }
/* The lists are those of the area that stands. Asked before each use: a car may be set down before this picture's tick. */
bool sync()
{
    if (!s_map) return false; if (!ours()) { s_map = nullptr; return false; }      /* another level came without our knowing */
    if (!tm_cage_on()) { for (int l = 0; l < 3; l++) { for (uint32_t k = 0; k < HOLDS[l]; k++) vm_write32(POINTS + LIST[l] + 4 * k, s_title[l][k]); vm_write32(POINTS + COUNT[l], s_title[l][64]); } s_map = nullptr; fprintf(stderr, "[cage] no cage after all: the title's own places again\n"); return false; }
    const int a = tm_cage_zone(nullptr, nullptr); if (a < 0) s_late = true; else if (a != s_area && a < (int)s_map->areas) lists(a);
    return true;
}
void loaded(ppu_context* ctx)      /* the points of a level have been read */
{
    if ((uint32_t)ctx->gpr[3] != POINTS) { s_loaded(ctx); return; }      /* another set of points */
    s_map = nullptr; const uint32_t n = vm_read32(POINTS + T_COUNT); const TmCageMap* m = nullptr;
    if (tm_cage_on() && (int32_t)vm_read32(CLIENT) > 0) { for (const TmCageMap& c : TM_CAGE_MAP) if (c.own == n && c.own + c.points < T_ROOM && links(c, false)) m = &c; if (m) append(*m); else fprintf(stderr, "[cage] %u driving points: not a map with places for a cage, the title's own stay\n", n); }
    s_loaded(ctx); drain(ctx); if (!m) return;
    for (int l = 0; l < 3; l++) { for (uint32_t k = 0; k < HOLDS[l]; k++) s_title[l][k] = vm_read32(POINTS + LIST[l] + 4 * k); s_title[l][64] = vm_read32(POINTS + COUNT[l]); }
    s_map = m; const int a = tm_cage_zone(nullptr, nullptr); s_late = a < 0; s_area = 0; lists(a < 0 || a >= (int)m->areas ? 0 : a);
    fprintf(stderr, "[cage] places: %u of the title (%u people, %u bots, %u truck), %u more, area %d%s\n", n, s_title[0][64], s_title[1][64], s_title[2][64], m->points, s_area, s_late ? " until the ring is known" : ""); fflush(stderr);
}

/* ---- the choice ---- */
struct All { tm_cage_pick::Spot spot[18]; tm_cage_pick::Car car[PLACES]; };
void see(All& s)
{
    for (int k = 0; k < 18; k++) { const uint32_t p = at(s_map->place[s_area][k]); s.spot[k] = { vm_f32(p), vm_f32(p + 4), vm_f32(p + 8) }; }
    for (uint32_t i = 0; i < PLACES; i++) { tm_cage_pick::Car& c = s.car[i]; const uint32_t who = vm_read32(driver_of(i) + C_WHO), v = vehicle(i), n = v ? vm_read32(v + V_NODE) : 0; if (!(who & 3u) || (who & 4u) || tm_watches(i) || n < 0x10000u) continue;
        c.drives = on_map(i) && !(vm_read32(v + V_ON_MAP) >> 31); c.waits = !c.drives || !(vm_f32(v + V_HEALTH) > 0); c.x = vm_f32(n + N_AT); c.y = vm_f32(n + N_AT + 4); c.z = vm_f32(n + N_AT + 8); c.number = (int32_t)(vm_read32(player(i) + NUMBER_OF) % 18u); c.stamp = vm_read32(player(i) + STAMP_OF); }
}
int choose(uint32_t place, int old) { All s; see(s); return tm_cage_pick::pick(s.spot, s.car, (int)PLACES, (int)place, vm_read32(NET_CLOCK), old); }
int hidden(uint32_t place)      /* a free place no person looks at, the farthest from everybody; -1: none */
{
    All s; see(s); int k = -1; float best = tm_cage_pick::NEAR; const uint32_t now = vm_read32(NET_CLOCK); for (int i = 0; i < 18; i++) { bool taken = false; for (uint32_t j = 0; j < PLACES; j++) taken |= j != place && s.car[j].number == i && tm_cage_pick::fresh(s.car[j], now); if (taken || tm_cage_seen(s.spot[i].x, s.spot[i].y, s.spot[i].z)) continue; const float d = tm_cage_pick::room(s.spot[i], s.car, (int)PLACES, (int)place); if (d >= best) { best = d; k = i; } }
    return k;
}
int place_of(uint32_t v) { for (uint32_t i = 0; i < PLACES; i++) if (vehicle(i) == v) return (int)i; return -1; }
bool mine(uint32_t place) { const int8_t o = (int8_t)vm_read8(OWNER + place); return o >= 0 ? (uint32_t)o == vm_read32(NUMBER) : s_bots; }

/* ---- a car is set down ---- */
struct Down { double at = 0; float x = 0, y = 0, z = 0; } s_down[PLACES]; double s_time = 1;
void say(uint32_t place, const char* what, float x, float y, float z)
{
    All s; see(s); float box[4]; const int a = tm_cage_zone(box, nullptr); const float near = tm_cage_pick::room({ x, y, z }, s.car, (int)PLACES, (int)place), edge = a < 0 ? 0 : std::min(std::min(x - box[0], box[1] - x), std::min(y - box[2], box[3] - y));
    fprintf(stderr, "[places] %.1f place %u%s%s %s number %d area %d at %.0f %.0f %.1f: %s by %.0f ft, next car %.0f ft\n", s_time, place, vm_read32(driver_of(place) + C_WHO) & 2u ? "b" : "", mine(place) ? "" : " (another PC's)", what, (int)vm_read32(player(place) + NUMBER_OF), s_area, x, y, z, edge > 0 ? "inside" : "OUTSIDE", std::fabs(edge), near); fflush(stderr);
}
void ask(ppu_context* ctx) { Frame f(ctx); s_bots = f.call(0x0025773Cu) & 0xFFu; }
void set(ppu_context* ctx, tm_ppu_fn title)
{
    const uint32_t v = (uint32_t)ctx->gpr[3], p = (uint32_t)ctx->gpr[4]; if (s_map) ask(ctx); const int place = s_map && sync() ? place_of(v) : -1; if (place < 0 || p < at(s_map->own) || p >= at(s_map->own + s_map->points)) { title(ctx); return; }
    const uint32_t point = (p - at(0)) / SIZE; int k = -1; for (int i = 0; i < 18; i++) if (s_map->place[s_area][i] == point) k = i;
    if (k < 0 && point != s_map->place[s_before][vm_read32(player((uint32_t)place) + NUMBER_OF) % 18u]) { title(ctx); return; }      /* he fell out of the world and comes back at the nearest point, which happens to be one of ours: as ever */
    All s; see(s); const bool taken = k >= 0 && tm_cage_pick::room(s.spot[k], s.car, (int)PLACES, place) < tm_cage_pick::TOUCHES;
    if (k < 0 || taken) { const int n = tm_cage_pick::pick(s.spot, s.car, (int)PLACES, place, vm_read32(NET_CLOCK), k); if (logs()) fprintf(stderr, "[places] place %d: number %d %s, number %d instead\n", place, (int)vm_read32(player((uint32_t)place) + NUMBER_OF), taken ? "has a car on it" : "is of an area the ring has left", n);
        k = n; if (mine((uint32_t)place)) { vm_write32(player((uint32_t)place) + NUMBER_OF, (uint32_t)k); vm_write32(player((uint32_t)place) + STAMP_OF, vm_read32(NET_CLOCK)); } ctx->gpr[4] = at(s_map->place[s_area][k]); }
    const tm_cage_pick::Spot q = s.spot[k]; if (logs()) { say((uint32_t)place, "is set down,", q.x, q.y, q.z); s_down[place] = { s_time, q.x, q.y, q.z }; }
    title(ctx);
}
void set_car(ppu_context* ctx) { set(ctx, s_set_car); }
void set_flyer(ppu_context* ctx) { set(ctx, s_set_flyer); }
void hook(uint32_t a, tm_ppu_fn& old, void (*ours)(ppu_context*)) { old = ppu_lookup_function(a); if (old) ppu_register_function(a, ours); else fprintf(stderr, "[cage] no function 0x%08X\n", a); }

void look_again()      /* test: where is he a second and a half later */
{
    s_time += vm_f32(0x017DFD88u) * vm_f32(0x017DFD94u);
    for (uint32_t i = 0; i < PLACES; i++) { Down& d = s_down[i]; if (!d.at || s_time - d.at < 1.5) continue; const uint32_t v = vehicle(i), n = v ? vm_read32(v + V_NODE) : 0; if (n >= 0x10000u) { char t[96]; const float x = vm_f32(n + N_AT), y = vm_f32(n + N_AT + 4), z = vm_f32(n + N_AT + 8); snprintf(t, sizeof t, "1.5 s later%s, %.0f ft on, %+.1f ft in height, health %.0f:", on_map(i) ? "" : " NOT ON THE MAP", std::hypot(x - d.x, y - d.y), z - d.z, vm_f32(v + V_HEALTH)); say(i, t, x, y, z); } d.at = 0; }
}
void dies(ppu_context* ctx)      /* test: by his own hand, as outside of the cage */
{
    static const double each = tm_test_env("TM_CAGE_DIE") ? atof(tm_test_env("TM_CAGE_DIE")) : 0; static double next = 20; static uint32_t turn; if (each <= 0) return; if (s_time < next) { if (next - s_time > each + 20) next = s_time + 20; return; } next = s_time + each;
    for (uint32_t k = 0; k < PLACES; k++) { const uint32_t i = turn++ % PLACES, v = vehicle(i); if (!v || !on_map(i) || tm_watches(i) || !mine(i) || !(vm_f32(v + V_HEALTH) > 0)) continue;
        Frame g(ctx); ppu_context* const c = g.c; c->fpr[1] = 5000; c->gpr[9] = 0; c->gpr[10] = 0; c->gpr[3] = v; c->gpr[4] = 0; c->gpr[5] = (uint64_t)(int64_t)-2; c->gpr[6] = v; c->gpr[7] = i; c->gpr[8] = i; g.run(0x001BADD8u); fprintf(stderr, "[places] %.1f place %u dies (test), health %.0f\n", s_time, i, vm_f32(v + V_HEALTH)); fflush(stderr); return; }
}
}   // namespace

/* (table, driver, his last place) -> number: at the end of the countdown and, for the computer drivers of the host, at a death */
void func_005460B0(ppu_context* ctx)
{
    if (!sync()) { func_005460B0_lifted(ctx); return; }
    const uint32_t place = (uint32_t)ctx->gpr[4] & 0xFFu; const int old = (int32_t)ctx->gpr[5], n = choose(place < PLACES ? place : 0, old); if (logs()) { fprintf(stderr, "[places] %.1f place %u gets number %d (was %d)\n", s_time, place, n, old); fflush(stderr); } ctx->gpr[3] = (uint64_t)n;
}
/* (table, driver) -> number at the start of a match: (driver + the room's number) % 18, by the title's own, out of our lists */
void func_005462B0(ppu_context* ctx) { sync(); func_005462B0_lifted(ctx); }

void tm_cage_places_hook() { hook(LOADED, s_loaded, loaded); hook(SET_CAR, s_set_car, set_car); hook(SET_FLYER, s_set_flyer, set_flyer); }
bool tm_cage_seen(float x, float y, float z)
{
    for (uint32_t i = 0; i < PLACES; i++) { const uint32_t v = vehicle(i), n = v ? vm_read32(v + V_NODE) : 0; if (n < 0x10000u || !(vm_read32(driver_of(i) + C_WHO) & 1u) || tm_watches(i) || !on_map(i)) continue;
        const float a = x - vm_f32(n + N_AT), b = y - vm_f32(n + N_AT + 4), c = z - vm_f32(n + N_AT + 8), d = std::sqrt(a * a + b * b + c * c); if (d < 200 || (d < 1000 && a * vm_f32(n + N_NOSE) + b * vm_f32(n + N_NOSE + 4) + c * vm_f32(n + N_NOSE + 8) > 0.6f * d)) return true; }
    return false;
}
uint32_t tm_cage_places_point(uint32_t k) { return k < 18u && sync() && tm_cage_zone(nullptr, nullptr) >= 0 ? at(s_map->place[s_area][k]) : 0; }
bool tm_cage_places_put(ppu_context* ctx, uint32_t place)
{
    if (!sync() || tm_cage_zone(nullptr, nullptr) < 0 || place >= PLACES) return false; const uint32_t v = vehicle(place); if (!v || !on_map(place) || vm_read8(v + V_KIND) != 1) return false;      /* a helicopter's routines are not a car's */
    const int out_of_sight = vm_read32(driver_of(place) + C_WHO) & 2u ? hidden(place) : -1, k = out_of_sight >= 0 ? out_of_sight : choose(place, (int32_t)vm_read32(player(place) + NUMBER_OF)); vm_write32(player(place) + NUMBER_OF, (uint32_t)k); vm_write32(player(place) + STAMP_OF, vm_read32(NET_CLOCK));
    const uint32_t point = at(s_map->place[s_area][k]), table = vm_read32(v); Frame f(ctx); f.call(vm_read32(vm_read32(table + 0x164u)), v, 1, 1); if (vm_read32(driver_of(place) + C_WHO) & 2u) f.call(0x000678F0u, v, point); else f.call(vm_read32(vm_read32(table + 0x1A4u)), v, point);
    return true;
}
void tm_cage_places_tick(ppu_context* ctx)
{
    if (!sync()) return; ask(ctx); for (uint32_t i = 0; i < PLACES; i++) if (const uint32_t v = vehicle(i); v && vm_read8(v + V_ASKS)) vm_write8(v + V_ASKS, 0);
    float box[4]; const int a = tm_cage_zone(box, nullptr);
    if (s_late && a >= 0) { s_late = false;      /* he came while the match ran and has only now heard where the ring stands */
        for (uint32_t i = 0; i < PLACES; i++) { if (!on_map(i) || (vm_read32(driver_of(i) + C_WHO) & 7u) != 1u || !mine(i) || tm_watches(i)) continue; const uint32_t n = vm_read32(vehicle(i) + V_NODE); if (n < 0x10000u) continue; const float x = vm_f32(n + N_AT), y = vm_f32(n + N_AT + 4);
            if (x < box[0] || x > box[1] || y < box[2] || y > box[3]) { const bool ok = tm_cage_places_put(ctx, i); fprintf(stderr, "[cage] place %u had started outside before the ring was known: %s\n", i, ok ? "put inside" : "left there"); fflush(stderr); } } }
    if (logs()) look_again(); dies(ctx);
}

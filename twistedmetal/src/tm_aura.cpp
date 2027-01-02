// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// tm_aura.cpp: the aura of a tournament's winner, the game's side (see tm_aura.h; who wears one: tm_honors.h; what goes to the renderer: rsx_aura.h).
// Once a frame for each car whose driver has one: where it is, its box, its speed, the way the smoke takes behind it, and the heads, which live here: born out of the mist over roof and rear, they ride along his way, tear their mouths open, grow and fray.
// Nothing here touches the match: it is only looked at. Two PCs need not agree about it.
//   TM_AURA_TEST=all | 0,3      for tests (shut in a player's program): these places of the match have one, without anybody having given it; "show": the car of the vehicle page too
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "tm_aura.h"
#include "tm_aura_life.h"
#include "tm_carsize_core.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_honors.h"
#include "tm_newcars.h"
#include "tm_newcars_show.h"
#include "tm_test_env.h"
#include "rsx_live_draw.h"

namespace {
using namespace aura_life;
constexpr uint32_t PLAYERS = 0x01695380u, PLAYER = 0x200u, P_CAR = 0x124u, BY_PLAYER = 0x012BB0F0u, NOW = 0x017DFD70u, CAMERAS = 0x00FBCE40u, CAMERA = 0x24A0u, FRAME = 0x0194B524u, MENU_OBJECT = 0x017B9AECu, MENU_OBJECT_SPLIT = 0x017B9B50u;
constexpr int PLACES = TM_DRIVERS, SHOWN = PLACES /* the vehicle page's own place in s_him */;
uint32_t rd(uint32_t a) { return vm_read32(a); } float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; } V3 rv(uint32_t a) { return { rf(a), rf(a + 4), rf(a + 8) }; }
double now() { const uint64_t v = vm_read64(NOW); double d; memcpy(&d, &v, 8); return d; }
Him s_him[PLACES + 1]; double s_was = 0; int s_after = 0; bool s_ready = false; uint32_t s_seed = 0x51ED27u;

int test_of(uint32_t place)
{
    static const char* const e = tm_test_env("TM_AURA_TEST"); if (!e || !*e) return 0; if (place == (uint32_t)SHOWN) return strstr(e, "show") != nullptr; if (strstr(e, "all")) return 1;
    for (const char* p = e; *p;) { char* q; const unsigned long n = strtoul(p, &q, 10); if (q == p) { p++; continue; } if (n == place) return 1; p = q; } return 0;
}
bool drawn(uint32_t v) { const uint32_t b = rd(v + 8); return b && vm_read8(b + 0xFu) & 0x80u && rd(v + 0x4CE0u) >> 30 == 1u && rd(v + 0x8Cu) == 4u; }      // as alive() of the specials
bool axes(uint32_t o, V3& at, V3& x, V3& y, V3& z) { x = rv(o + 0x10); y = rv(o + 0x20); z = rv(o + 0x30); at = rv(o + 0x40); return sane(at) && std::fabs(len(x) - 1) < .3f && std::fabs(len(y) - 1) < .3f && std::fabs(len(z) - 1) < .3f; }
/* The table knows Darkside, Minion and Mr. Slam as large as they were in 1.1.12 */
Box sized(uint32_t car)
{
    Box b = box_of(car); const float k = car == 900 || car == 928 ? TM_CAR_SMALLER : car == 906 ? TM_CAR_LARGER : 1;
    b.half = b.half * k; b.mid = { b.mid.x * k, b.mid.y * k, (b.mid.z - b.road) * k + b.road }; return b;
}
/* The car's hard shape says how large it is (hard() of tm_newcars_slam.inc); how high the road lies is in the table */
void measured(uint32_t v, uint32_t car, uint32_t body, Box& b)
{
    if (car == 928 || car == 929 || car == 921 || !body) return; const uint32_t s = rd(body + 0x10u), c = s ? rd(s) : 0, at = c == 0xEF92E8u ? s + 0x20u : c == 0xEF8DB0u && (car == 900 || car == 909) ? s + 0x30u : 0; if (!at) return;
    const V3 h = rv(at), m = rv(at + 0x10u); if (h.x > 1 && h.x < 9 && h.y > 2 && h.y < 24 && h.z > .5f && h.z < 9 && len(m) < 8) { b.half = { h.x + .15f, h.y + .3f, h.z + .2f }; b.mid = m; const float top = b.mid.z + b.half.z, more = top < 5.8f ? (5.8f - top) * .5f : 0; b.half.z += more; b.mid.z += more; }      /* the hard shape ends below the roof and the driver's head */
}
/* for tests: at which height a car is most of the time; on a level map the differences say how high the road lies in each car's measure */
void tell_heights(uint32_t place, const Him& h)
{
    static std::map<int, int> n[TM_DRIVERS]; static uint32_t of[TM_DRIVERS]; static int told[TM_DRIVERS]; if (of[place] != h.car) { of[place] = h.car; n[place].clear(); told[place] = 0; } if (h.z.z < .9985f || std::fabs(h.v.z) > .6f) return;
    const int b = (int)std::lround(h.at.z * 10); n[place][b]++; int best = 0, where = 0, all = 0; for (const auto& q : n[place]) { all += q.second; if (q.second > best) { best = q.second; where = q.first; } } if (all < 600 * (told[place] + 1) || told[place] > 5) return; told[place]++;
    fprintf(stderr, "[aura] height of car %u: %.1f (%d of %d), half %.1f %.1f %.1f, middle %.1f %.1f %.1f\n", h.car, where * .1f, best, all, h.box.half.x, h.box.half.y, h.box.half.z, h.box.mid.x, h.box.mid.y, h.box.mid.z);
}
}      // namespace

void tm_aura_frame()
{
    const double t = now(); float dt = (float)(t - s_was); s_was = t; if (!(dt > 0)) dt = 0; if (dt > .1f) dt = .1f;
    bool met[PLACES + 1] = {}; int any = 0;
    /* a match: every car that is there and whose driver has one */
    for (uint32_t i = 0; i < 64; i++) {
        const uint32_t v = rd(TM_AT_ACTIVE + 4 * i); if (!v) break; if (vm_read8(v) != 1 && !rd(v + 8)) continue; if (!rd(v + 0x41F0u) || !drawn(v)) continue; const uint32_t place = rd(rd(v + 0x41F0u) + 0x951Cu); if (place >= (uint32_t)PLACES || met[place]) continue;
        const uint32_t car = rd(PLAYERS + PLAYER * place + P_CAR); int kind = tm_honors_aura(place, car); if (!kind) kind = test_of(place); Him& h = s_him[place]; if (!kind && !(h.on && h.there > 0)) continue;
        V3 at, x, y, z; if (!axes(rd(v + 8), at, x, y, z)) continue;
        if (!h.on || h.veh != v || h.gone > 0) { clear(h); h.on = true; h.veh = v; h.seed += 977u * place; } met[place] = true; any++; if (kind) h.kind = kind; h.car = car; h.box = sized(car); h.want = !kind ? 0 : tm_newcar_ghost(v) ? .35f : 1;
        const uint32_t body = rd(v + (vm_read8(v + 0x94u) == 1 ? 0x5A48u : 0x59F4u)); V3 s = body ? rv(body + 0x1B0u) : V3{}; if (!sane(s) || len(s) > 900) s = {}; h.own = 0; measured(v, car, body, h.box);
        for (uint32_t c = 0; c < 4 && c < vm_read8(CAMERAS - 0x1E30u); c++) { const uint32_t cam = CAMERAS + CAMERA * c, whom = vm_read8(cam + 0x21u); if (whom < TM_DRIVERS && rd(cam - 0x1E30u + CAMERA) == 1 && rd(BY_PLAYER + 4 * whom) == v) h.own = 1 + (int)c; }
        move(h, at, x, y, z, s, dt); live(h, dt); if (test_of(place)) tell_heights(place, h);
    }
    /* the turning car of the vehicle page */
    TmAuraShown w = tm_aura_shown; if (test_of(SHOWN) && !any && rd(FRAME) - w.frame >= 4u) for (uint32_t r = 0; r < 25u; r++) if (const uint32_t o = rd(MENU_OBJECT + 4 * r); o && vm_read8(o + 0xFu) & 0x80u) { w.car = 900u + r; w.frame = rd(FRAME); break; }
    if (rd(FRAME) - w.frame < 4u && w.car >= 900u) {
        int kind = w.kind; if (!kind) kind = test_of(SHOWN); Him& h = s_him[SHOWN]; const uint32_t k = tm_newcar_k(w.car), row = k < TM_NEWCARS_MOST ? tm_show_row(k) : w.car - 900u; uint32_t o = row < 25u ? rd(MENU_OBJECT + 4 * row) : 0; if (!o) o = rd(MENU_OBJECT_SPLIT); V3 at, x, y, z;
        if ((kind || (h.on && h.there > 0)) && o && axes(o, at, x, y, z)) { if (!h.on || h.car != w.car) { const float had = h.on && h.car != w.car ? h.there * .35f : 0; clear(h); h.on = true; h.there = had; } h.menu = true; h.car = w.car; if (kind) h.kind = kind; h.want = kind ? 1.f : 0.f; h.box = sized(w.car); met[SHOWN] = true; any++; move(h, at, x, y, z, {}, dt); live(h, dt); }
    }
    /* who is not there any more: in a match he was destroyed, and the heads tear loose; on the page the car is another one */
    for (int i = 0; i <= PLACES; i++) { Him& h = s_him[i]; if (!h.on || met[i]) continue; if (i == SHOWN || !rd(TM_AT_ACTIVE)) { h.on = false; continue; } h.own = 0; h.gone += std::fmax(dt, 1e-5f); h.v = {}; if (h.gone > TEARS) { h.on = false; continue; } move(h, h.at, h.x, h.y, h.z, {}, dt); live(h, dt); any++; }
    bool near_ = any > 0; if (!near_ && !s_ready) { for (uint32_t p = 0; p < (uint32_t)PLACES && !near_; p++) near_ = tm_honors_aura(p, rd(PLAYERS + PLAYER * p + P_CAR)) != 0 || test_of(p); near_ = near_ || test_of(SHOWN); }
    if (near_ && !s_ready) { s_ready = true; rsx_live_draw_aura_prepare(); }
    if (any) s_after = 14; if (s_after <= 0) return; s_after--;
    static rsx_aura out[PLACES + 1]; int n = 0; for (const Him& h : s_him) if (h.on && h.there > 0 && n < RSX_AURAS) hand_over(h, out[n++]); rsx_live_draw_aura(rd(FRAME), out, n);
    static const bool tell = tm_test_env("TM_AURA_TEST") != nullptr; static uint32_t said; if (tell && n && rd(FRAME) - said > 300u) { said = rd(FRAME); const Him* h = nullptr; for (const Him& q : s_him) if (q.on) { h = &q; break; } if (h) { int m = 0; for (const Head& g : h->head) m += g.on; fprintf(stderr, "[aura] %d now; car %u at %.0f %.0f %.0f, %.0f ft/s, there %.2f, gone %.2f, own %d, smoke %d, heads %d\n", n, h->car, h->at.x, h->at.y, h->at.z, len(h->v), h->there, h->gone, h->own, h->n, m); } }
}

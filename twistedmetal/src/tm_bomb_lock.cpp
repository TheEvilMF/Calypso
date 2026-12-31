// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * REMOTE BOMB (the "Sticky Bomb", weapon 0E): the lock on the car ahead holds. BCUS98106 1.06.
 *
 * The title looks anew in every picture (342BF8 -> 331058): the enemy's middle has to be within 2.5 degrees to the side (weapon record 4B, REMOTE_BOMB: 2.5 to the side, 15 up; the homing missile has 40.5 and 40.5) of
 * where the car points, with a free line. 2.5 degrees are 4 feet at 100 feet; the same numbers stand in every version of the program from 1.00 on. One picture outside, and the target is gone. Nothing in it counts pictures: it is the same at 30, 60 and 165.
 * So: a target is still GOT as the title does it, by the title's own routine, and another enemy straight ahead still takes the lock over. But where the title would be left with nobody, the last target stays while
 *   it is within the cone of the homing missile (record 09, read from the table) and in reach of the weapon, and
 *   nothing has stood between for more than BLIND seconds (a lamp post, a bump in the road);
 *   the "next target" button lets go of it.
 * Only for players at this PC, only for the throw ahead. The computer drivers aim as they always did.
 *   TM_BOMB_HOLD=0         the title's own way
 *   TM_BOMB_HOLD=<file>    testing: 0 or 1, read again and again
 */
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "tm_guest.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t UPDATE = 0x00342BF8u /* the launcher's step, every picture */, RECORD = 0x00F12F38u /* its .opd entry; only the launcher's table (D01130 + 24) names it */;
constexpr uint32_t BOMB_SIDE = 0x014DA970u, BOMB_UP = 0x014DA974u /* degrees, record 4B */, ROWS = 0x014D0D90u, ROW = 0x210u, R_SIDE = 0x130u, R_UP = 0x134u, HOMING = 9u, CLOCK = 0x017DFD70u /* seconds of the match, f64 */, MODE = 0x016519D5u, SIDES = 0x016953D0u;
constexpr uint32_t L_RANGE2 = 0x24u, L_PLAYER = 0xD4u, L_CAR = 0xD8u, L_THING = 0xE0u /* a shot it aims at */, L_SET = 0xE4u /* first word: the target's handle */, L_MARK = 0xE8u, L_REAR = 0x134u, L_STATE = 0x1A0u;
constexpr uint32_t V_AIM = 0x3940u /* side, front, up, place */;
constexpr double BLIND = 0.5;
tm_ppu_fn s_title;

float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
double rd64(uint32_t a) { const uint64_t v = vm_read64(a); double d; memcpy(&d, &v, 8); return d; }
void wf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }

bool wanted()
{
    static const char* const e = getenv("TM_BOMB_HOLD"); if (!e || !strcmp(e, "1")) return true; if (!strcmp(e, "0")) return false;
    static bool on = true; static unsigned n; if (n++ % 32) return on;
    if (FILE* f = fopen(e, "r")) { int v; if (fscanf(f, "%d", &v) == 1) on = v != 0; fclose(f); } return on;
}
uint32_t flags(uint32_t v) { return vm_read32(vm_read32(v + 0x41F0u) + 0x8E94u); }
uint32_t side_of(uint32_t v) { return vm_read32(SIDES + 0x200u * (vm_read32(vm_read32(v + 0x41F0u) + 0x951Cu) & 0xFFu)); }
/* as 32CF68 asks before it takes a car into its list */
bool still_an_enemy(uint32_t me, uint32_t v)
{
    if (!v || v == me || !vm_read32(v + 8) || !(vm_read8(vm_read32(v + 8) + 0xFu) & 0x80u) || vm_read32(v + 0x8Cu) != 4u) return false;
    const uint32_t life = vm_read32(v + 0x4CE0u), type = vm_read32(v + 0x68u); if (life >> 30 != 1u || type == 0x38Bu || type == 0x38Fu) return false;
    if ((int32_t)vm_read32(0x0156CF24u) <= 0 && life >> 29 & 1u) return false;
    const uint8_t m = vm_read8(MODE); return m < 3 || m > 8 || side_of(v) != side_of(me);
}
bool in_the_cone(uint32_t l, uint32_t me, uint32_t v)
{
    float d[3], q[3] = {}, r2 = 0; const uint32_t m = me + V_AIM, o = vm_read32(v + 8) + 0x40u;
    for (uint32_t i = 0; i < 3; i++) { d[i] = rf(o + 4 * i) - rf(m + 0x30u + 4 * i); r2 += d[i] * d[i]; for (uint32_t k = 0; k < 3; k++) q[k] += d[i] * rf(m + 16 * k + 4 * i); }
    const float r = sqrtf(r2); if (!(r > 0) || r2 >= rf(l + L_RANGE2) || q[1] <= 0) return false;
    constexpr float DEG = 0.017453292f; const uint32_t row = ROWS + ROW * HOMING; return fabsf(q[0]) < r * sinf(rf(row + R_SIDE) * DEG) && fabsf(q[2]) <= r * sinf(rf(row + R_UP) * DEG);
}
bool free_line(Frame& f, uint32_t me, uint32_t v)
{
    const uint32_t p = f.local(0), from = me + V_AIM + 0x30u, to = vm_read32(v + 8) + 0x40u;
    for (uint32_t i = 0; i < 12; i += 4) { vm_write32(p + i, vm_read32(from + i)); vm_write32(p + 16 + i, vm_read32(to + i)); } wf(p + 12, 1); wf(p + 28, 1);
    return f.call(0x00330338u, p, p + 16, p + 32, 1, v, 0) != 0;
}

struct Held { uint32_t l, target; double seen; } s_held[4];      /* up to four players at one PC */
void step(ppu_context* c)
{
    const uint32_t l = (uint32_t)c->gpr[3], me = vm_read32(l + L_CAR), set = vm_read32(l + L_SET);
    if (!wanted() || !me || !set || (flags(me) & 0x13u) != 0x11u || vm_read32(me + 0x68u) == 0x386u) { s_title(c); return; }
    const double now = rd64(CLOCK); Held* h = nullptr; for (Held& q : s_held) if (q.l == l) h = &q;
    if (!h) { h = s_held; for (Held& q : s_held) if (q.seen < h->seen || q.seen > now) h = &q; *h = { l, 0, now }; }
    const uint32_t was = vm_read32(set), mark = vm_read32(l + L_MARK), state = vm_read32(l + L_STATE); uint32_t v = 0;
    /* the target is this weapon's own, from the picture before, and not what another one left there */
    if (was && was == h->target && now - h->seen < 1.5 && now >= h->seen && !(vm_read8(l + L_REAR) & 0x80u)) { Frame f(c); v = f.call(0x0013E468u, was); if (v && (vm_read16(v + 4) != 2 || !still_an_enemy(me, v) || !in_the_cone(l, me, v))) v = 0; }
    bool line = false; if (v) { Frame f(c); line = free_line(f, me, v); if (line) h->seen = now; else if (now - h->seen > BLIND) v = 0; }
    uint32_t drawn[10] = {}; if (v && mark) for (uint32_t i = 0; i < 10; i++) drawn[i] = vm_read32(mark + 0x60u + 4 * i);      /* where the ring is, or it would twitch */
    if (v && line && state >= 2 && state <= 5) {      /* on its way out of the car: the throw takes the target in this very step, so the title keeps it itself */
        const uint32_t a = vm_read32(BOMB_SIDE), b = vm_read32(BOMB_UP), row = ROWS + ROW * HOMING; vm_write32(BOMB_SIDE, vm_read32(row + R_SIDE)); vm_write32(BOMB_UP, vm_read32(row + R_UP));
        s_title(c); drain(c); vm_write32(BOMB_SIDE, a); vm_write32(BOMB_UP, b);
    } else { s_title(c); drain(c); }
    if (vm_read8(l + L_REAR) & 0x80u) { h->target = 0; return; }
    uint32_t is = vm_read32(set);
    if (is && is != was) h->seen = now;
    if (!is && v && !vm_read32(l + L_THING) && !vm_read8(vm_read32(me + 0x4CDCu) + 0x22u)) {
        Frame f(c); f.call(vm_read32(vm_read32(vm_read32(l) + 0x74u)), l, v, 1); is = vm_read32(set);
        if (mark && mark == vm_read32(l + L_MARK)) { for (uint32_t i = 0; i < 10; i++) vm_write32(mark + 0x60u + 4 * i, drawn[i]); f.call(0x003294A8u, l, 1); }
    }
    h->target = is;
}
}

void tm_bomb_lock_install(void)      /* on the game's thread, once the loader has registered its functions */
{
    static bool done; if (done) return; done = true; const uint32_t ours = UPDATE + 4;      /* in the middle of the routine: no function begins there */
    if (vm_read32(RECORD) != UPDATE || ppu_lookup_function(ours) || !(s_title = ppu_lookup_function(UPDATE))) { fprintf(stderr, "[bomb] routine 0x%08X is not where it should be\n", UPDATE); return; }
    ppu_register_function(ours, step); vm_write32(RECORD, ours);
}

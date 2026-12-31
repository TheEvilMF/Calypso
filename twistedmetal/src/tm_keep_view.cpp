// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The view a player has chosen (near, middle, far) stays his.
 *
 * The title starts every car with the middle one: after a wreck, with another vehicle, in the next match. Here the last press of the view button counts, for each player at this PC (by his controller's
 * place), and it is kept in Calypso.json ("cameraView", four digits: 0 = never chosen, 1 near, 2 middle, 3 far) for the next start. Who has never pressed it sees what the title does.
 *
 * Only +174 (the view now) and +17C (the one the title goes back to after a special's camera, a turret, the wreck) are set, and only while the title has one of the three itself: looking back, the camera of a
 * wreck, films and the specials' cameras are left alone, and so is the nearer view the title takes for as long as something stands behind the car (+F5, +FC).
 * Called by tm_look.cpp around the function that makes the cameras, so that no picture is made with the wrong view. Addresses: 1.06.
 * TM_KEEP_VIEW=0: as on the console. TM_KEEP_VIEW=2: a line for every step. */
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include "tm_eighteen.h"
#include "tm_guest.h"

std::string tm_setting(const char* key); bool tm_setting_set(const char* key, const std::string& val);      /* tm_pc_options_ui.cpp */

namespace {
constexpr uint32_t VIEWS = 0x00FBB010u, VIEW_SIZE = 0x24A0u, VIEW_KIND = 0x24A0u /* 1: behind a car */, VIEW_CAR_CAMERA = 0x1E30u, VEHICLES = 0x012BB0F0u;
constexpr uint32_t C_CAR = 0x20, C_ASKED = 0xDD, C_BACK = 0xDE, C_NEARER = 0xF5, C_NEARER_FOR = 0xFC, C_LOOK_OFF = 0x120, C_EYE_OFF = 0x130, C_EYE_NOW = 0x140, C_STATE = 0x174, C_BEFORE = 0x178, C_HOME = 0x17C;
constexpr uint32_t V_SHAPE = 0x6C, V_KIND = 0x94, V_PLAYER = 0x41F0, V_PRESSED = 0xA9DC /* and the byte after it */, P_PAD = 0x9524;
constexpr uint32_t OFFSETS = 0x00F382B8u;      /* a vehicle's shape 0xC0, a view 0x18: the point it looks at and its place, from the car */

float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void wf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }
bool ok(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
bool chosen(uint32_t v) { return v >= 1 && v <= 3; }
int mode() { static const int v = [] { const char* e = getenv("TM_KEEP_VIEW"); return e ? atoi(e) : 1; }(); return v; }

std::atomic<uint8_t> s_want[4];
void load()
{
    static bool done; if (done) return; done = true; std::string s = tm_setting("cameraView"); s.erase(std::remove(s.begin(), s.end(), '"'), s.end());
    for (size_t i = 0; i < 4 && i < s.size(); i++) if (s[i] >= '1' && s[i] <= '3') s_want[i] = (uint8_t)(s[i] - '0');
}
void save()      /* beside the game: a file, and nothing waits for it */
{
    std::thread([] { static std::mutex mx; std::lock_guard<std::mutex> lk(mx); std::string s = "\""; for (const auto& w : s_want) s += (char)('0' + w); s += '"'; if (tm_setting("cameraView") != s) tm_setting_set("cameraView", s /* a text: 0300 is no number in JSON, and the launcher would refuse the file */); }).detach();
}

struct At { uint32_t c, car; int pad; };
bool find(uint32_t i, At& a)      /* the view of a player here with a car */
{
    const uint32_t base = VIEWS + VIEW_SIZE * i; if (vm_read32(base + VIEW_KIND) != 1) return false;
    a.c = base + VIEW_CAR_CAMERA; const uint32_t own = vm_read8(a.c + C_CAR); if (own >= TM_DRIVERS) return false;
    a.car = vm_read32(VEHICLES + 4 * own); if (!ok(a.car) || vm_read8(a.car + V_KIND) != 1) return false;
    const uint32_t p = vm_read32(a.car + V_PLAYER); if (!ok(p)) return false;
    const uint32_t pad = vm_read32(p + P_PAD); if (pad > 3) return false; a.pad = (int)pad; return true;
}
/* A place the vehicle's table does not have (all of it 0): the nearest one it has. */
uint32_t nearest(uint32_t car, uint32_t want)
{
    auto has = [&](uint32_t v) { const uint32_t t = OFFSETS + vm_read32(car + V_SHAPE) * 0xC0u + v * 0x18u; return vm_read32(t + 0x10u) || vm_read32(t + 0x14u); };
    for (const uint32_t v : { want, want == 2 ? 3u : 2u, want == 1 ? 3u : 1u }) if (has(v)) return v;
    return want;
}
void take(const At& a, uint32_t view)      /* what the title's own button does (078078) */
{
    const uint32_t t = OFFSETS + vm_read32(a.car + V_SHAPE) * 0xC0u + view * 0x18u; const float side = vm_read8(a.c + C_BACK) ? -1.f : 1.f; bool there = true;
    for (uint32_t k = 0; k < 3; k++) there &= std::fabs(rf(a.c + C_EYE_NOW + 4 * k) - rf(a.c + C_EYE_OFF + 4 * k)) < 0.01f;      /* the camera stands: a car that has just begun. No ride from the middle to his place, it begins there */
    vm_write32(a.c + C_STATE, view);
    for (uint32_t k = 0; k < 3; k++) { const float s = k < 2 ? side : 1.f; wf(a.c + C_LOOK_OFF + 4 * k, rf(t + 4 * k) * s); wf(a.c + C_EYE_OFF + 4 * k, rf(t + 0xCu + 4 * k) * s); if (there) wf(a.c + C_EYE_NOW + 4 * k, rf(t + 0xCu + 4 * k) * s); }
}
struct Seen { uint32_t car, state, home; bool pressed, on; ULONGLONG press; } s_seen[4];
}   // namespace

void tm_keep_view(bool before)
{
    if (!mode()) return; load();
    for (uint32_t i = 0, n = std::min<uint32_t>(vm_read8(VIEWS), 4); i < n; i++) {
        Seen& s = s_seen[i]; At a; if (!find(i, a)) { s.on = false; continue; }
        uint32_t state = vm_read32(a.c + C_STATE), home = vm_read32(a.c + C_HOME); const uint32_t want = s_want[a.pad];
        if (!before) {
            if (s.on && s.pressed && s.car == a.car && chosen(s.state) && chosen(state) && state != s.state) {
                if (want != state) { s_want[a.pad] = (uint8_t)state; save(); }
                fprintf(stderr, "[view] player %d has chosen %u\n", a.pad + 1, state); fflush(stderr); }
            continue; }
        if (mode() > 1 && (!s.on || s.state != state || s.home != home || s.car != a.car)) { fprintf(stderr, "[view] view %u, player %d, car %08X: %u, home %u (nearer %u, %.2f), wanted %u\n", i, a.pad + 1, a.car, state, home, vm_read8(a.c + C_NEARER), rf(a.c + C_NEARER_FOR), want); fflush(stderr); }
        s.pressed = vm_read8(a.car + V_PRESSED) || vm_read8(a.car + V_PRESSED + 1u) || vm_read8(a.c + C_ASKED); if (s.pressed) s.press = GetTickCount64(); s.on = true; s.car = a.car;
        if (want && chosen(home)) {
            const uint32_t v = nearest(a.car, want); const bool nearer = vm_read8(a.c + C_NEARER) || rf(a.c + C_NEARER_FOR) > 0;
            const bool fresh = home != v;      /* the title has begun anew */
            if (fresh && !s.pressed) { vm_write32(a.c + C_HOME, v); if (chosen(vm_read32(a.c + C_BEFORE))) vm_write32(a.c + C_BEFORE, v); }
            if (chosen(state) && state != v && !nearer && !s.pressed && (fresh || GetTickCount64() - s.press > 500)) {      /* the second: the title went to another one by itself, no press shortly before (a respawn; the end of a special's camera) */
                take(a, v); fprintf(stderr, "[view] player %d: %u again, the title had %u\n", a.pad + 1, v, state); fflush(stderr); }
            state = vm_read32(a.c + C_STATE); home = vm_read32(a.c + C_HOME); }
        s.state = state; s.home = home; }
}

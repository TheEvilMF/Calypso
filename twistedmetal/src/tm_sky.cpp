// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * TIME OF DAY and WEATHER: the choice, the room, the clock (tm_sky.h).
 *
 * WHO CHOOSES. At one PC the page GAME SETUP (tm_sky_row), in a room its host (tm_sky_host). His byte goes out with the rules of the match, record 0x0B (tm_eighteen_net.cpp: the byte +3 behind the old message), to
 * everybody who comes in and after each change, before a match can start; as with BALANCE (tm_balance.cpp) a 1 in 0x01653B7C lets the title say the rules again. A new choice is taken over in the room only: a match that
 * runs, and who joins it, keeps the one it began with. The byte is FIXED for a match when its level begins to load.
 * WHERE NOT: story (mode 7), the training, the bosses' levels 10 and 13. There it is 0, whatever is chosen.
 * Our own tests: TM_SKY=night,rain (also day, clear, fog, snow) counts for every match in place of all choices; TM_SKY_LIVE=<file>: tm_sky_light.cpp. Neither is there in a player's program (tm_test_env.h).
 */
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include "tm_guest.h"
#include "tm_sky.h"
#include "tm_test_env.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
bool tm_net_own();                /* tm_online.cpp: this player is the host of his room */

namespace {
constexpr uint32_t CLIENT = 0x0156CF24u /* s32: 3 and more: in a room (tm_online.cpp) */, NET_TYPE = 0x0156CF08u, NET_STATE = 0x015F8208u, STATE = 0x016084C0u /* 2: the room */, AGAIN = 0x01653B7Cu /* 1: the host sends the rules again */;
constexpr uint32_t LEVEL = 0x00F3EB44u /* the level's object; 0: none */, IS = 0x1D0Cu /* its parts that are ready: 1FF = all, it plays */, NUMBER = 0x0121B620u, NEXT = 0x016519D7u /* the same in the settings: there before the loading */, MODE = 0x016519D5u /* 7 story */, MENUS = 0x00F52408u;
constexpr uint32_t CLOCK = 0x017DFD80u /* ms, of a match at one PC */, NET_CLOCK = 0x01571264u /* ms, the same in the whole room; it stands at 0 as long as nobody else has come (SEEN 12-30: a room with bots only) */, PLAYED = 0x016519E8u /* f32, s: how long this match has lasted, what the clock in the picture counts down */, SPEED = 0x00F3EB48u /* f32 */, HALT_A = 0x017DFD98u, HALT_B = 0x017DFD9Au;
constexpr uint32_t START = 0x00210980u /* the level's start (object); reached through table 0x00CFEFC0 only */;

std::mutex s_mx; uint8_t s_row, s_room, s_said; int s_wish = -1; rsx_weather s_now{ 0, 0, -1 };
bool s_there;                     /* a level is there or loads: s_now holds for it */
tm_ppu_fn s_start;

int test_byte()                   /* -1: no test */
{
    static const int v = [] { const char* e = tm_test_env("TM_SKY"); if (!e || !*e) return -1; const auto has = [e](const char* w) { return strstr(e, w) != nullptr; };
        return (int)tm_sky_byte(has("day") ? WX_DAY : has("night") ? WX_NIGHT : 0, has("clear") ? WX_CLEAR : has("rain") ? WX_RAIN : has("fog") ? WX_FOG : has("snow") ? WX_SNOW : 0); }();
    return v;
}
uint32_t net_type() { return vm_read32(NET_STATE) ? vm_read32(NET_TYPE) : 0u; }
bool in_a_room() { return net_type() == 1u && (int32_t)vm_read32(CLIENT) > 0; }
float real(uint32_t at) { const uint32_t v = vm_read32(at); float f; memcpy(&f, &v, 4); return f; }

/* what a level would be with what is chosen now; under s_mx */
rsx_weather weather_of(uint32_t level, bool room, bool may, int t)
{
    const uint8_t want = t >= 0 ? (uint8_t)t : room ? s_room : s_row, b = may && tm_sky_known(want) ? want : 0; rsx_weather w{}; w.level = (int)level; w.hour = tm_sky_hour(b); w.kind = tm_sky_kind(b); w.speed = 1.0f;
    w.night = w.hour ? w.hour == WX_NIGHT : level == 4 || level == 5 || level == 8 || level == 16 || level == 18 || level == 19;
    w.no_snow = (level == 4 || level == 19) && w.kind && w.kind != WX_SNOW; return w;
}
/* The level begins to load: from here on nothing changes until it is gone. */
void fix(uint32_t level, const char* why)
{
    const bool room = in_a_room(), may = tm_sky_level(level) && vm_read8(MODE) != 7u; const int t = test_byte();
    std::lock_guard<std::mutex> g(s_mx); rsx_weather w = weather_of(level, room, may, t); w.seconds = s_now.seconds; s_now = w; s_there = true;
    fprintf(stderr, "[sky] level %u, time %s, weather %s, %s%s (%s)\n", level, tm_sky_hour_word(w.hour), tm_sky_kind_word(w.kind), t >= 0 ? "from TM_SKY" : room ? tm_net_own() ? "the host's choice, mine" : "the host's choice" : "this PC's choice", may ? "" : ": as made here, always", why); fflush(stderr);
}
void gone(ppu_context* ctx)
{
    { std::lock_guard<std::mutex> g(s_mx); if (!s_there) return; s_there = false; const double at = s_now.seconds; s_now = rsx_weather{ 0, 0, -1 }; s_now.seconds = at; }
    tm_sky_light_end(ctx); tm_sky_snow_end(ctx);
}
void start(ppu_context* ctx)
{
    const uint32_t object = (uint32_t)ctx->gpr[3]; if (!s_there || tm_sky_now().level != (int)vm_read32(NUMBER)) { gone(ctx); fix(vm_read32(NUMBER), "at its start"); }
    const rsx_weather w = tm_sky_now(); tm_sky_light_before(ctx, object, w); tm_sky_snow_before(ctx, object, w);
    s_start(ctx); drain(ctx);
    tm_sky_light_behind(ctx, object, w); tm_sky_snow_behind(ctx, object, w); tm_sky_flakes_behind(ctx, object, w);
}

/* The title's clock goes in steps of its frames and a room's is put right now and then: ours goes evenly and follows it. */
void clock(rsx_weather& w)
{
    using C = std::chrono::steady_clock; static C::time_point last; static uint32_t raw; static bool room; static double stood;
    const auto now = C::now(); double step = std::chrono::duration<double>(now - last).count(); last = now; if (step > 0.25 || step < 0) step = 0.25;
    const bool r = in_a_room(); uint32_t ms = vm_read32(r ? NET_CLOCK : CLOCK); if (r && !ms) ms = (uint32_t)(real(PLAYED) * 1000.0f); const double want = ms * 1e-3; stood = ms == raw ? stood + step : 0; raw = ms;
    w.hold = !r && (vm_read8(HALT_A) || vm_read8(HALT_B) || stood > 0.1); const float v = real(SPEED); w.speed = w.hold ? 0.0f : !r && v > 0.01f && v < 4.0f ? v : 1.0f;
    w.seconds += step * w.speed; const double off = want - w.seconds; if (r && r == room && stood > 0.25) ; /* a room's clock that stands: ours goes on alone */ else if (r != room || std::fabs(off) > 0.5) w.seconds = want; else if (!w.hold) w.seconds += off * 0.04; room = r;
}
}   // namespace

const char* tm_sky_hour_word(int h) { static const char* const w[] = { "AS MADE", "DAY", "NIGHT" }; return h >= 0 && h <= WX_NIGHT ? w[h] : w[0]; }
const char* tm_sky_kind_word(int k) { static const char* const w[WX_KINDS] = { "AS MADE", "CLEAR", "RAIN", "FOG", "SNOW" }; return k >= 0 && k < WX_KINDS ? w[k] : w[0]; }
const char* tm_sky_words(uint8_t b, char* out, size_t cap)
{
    const int h = tm_sky_hour(b), k = tm_sky_kind(b); if (!tm_sky_known(b)) b = 0;
    snprintf(out, cap, "%s%s%s", b && h ? tm_sky_hour_word(h) : "", b && h && k ? ", " : "", b && k ? tm_sky_kind_word(k) : ""); return out;
}
bool tm_sky_level(uint32_t n) { return n >= 1u && n <= 20u && n != 10u && n != 13u; }
uint8_t tm_sky_row() { std::lock_guard<std::mutex> g(s_mx); return s_row; }
void tm_sky_row(uint8_t b) { std::lock_guard<std::mutex> g(s_mx); b = tm_sky_heard(b); s_row = tm_sky_known(b) ? b : 0; }
uint8_t tm_sky_room() { std::lock_guard<std::mutex> g(s_mx); return s_wish >= 0 ? (uint8_t)s_wish : s_room; }
void tm_sky_host(uint8_t b) { std::lock_guard<std::mutex> g(s_mx); b = tm_sky_heard(b); s_wish = tm_sky_known(b) ? b : 0; }
rsx_weather tm_sky_next()
{
    const uint32_t level = vm_read8(NEXT); const bool room = in_a_room(), may = tm_sky_level(level) && vm_read8(MODE) != 7u; const int t = test_byte(); std::lock_guard<std::mutex> g(s_mx); return weather_of(level, room, may, t);
}
rsx_weather tm_sky_now() { std::lock_guard<std::mutex> g(s_mx); return s_now; }
uint8_t tm_sky_record() { std::lock_guard<std::mutex> g(s_mx); return s_room; }
void tm_sky_record(uint8_t b)      /* a guest hears the host's rules */
{
    if (tm_net_own()) return;
    b = tm_sky_heard(b); const bool known = tm_sky_known(b); char t[32]; std::lock_guard<std::mutex> g(s_mx); if (!known) b = 0;
    if (b != s_room || !known) { fprintf(stderr, "[sky] the host says: %s%s\n", b ? tm_sky_words(b, t, sizeof t) : "AS MADE", known ? "" : " (a number this version does not know)"); fflush(stderr); }
    s_room = b;
}

void tm_sky_frame(ppu_context* ctx)
{
    const bool room = in_a_room(); const uint32_t object = vm_read32(LEVEL);
    {   std::lock_guard<std::mutex> g(s_mx);
        if (!room) s_room = 0, s_said = 0, s_wish = -1;      /* what the last room said is not the next one's */
        else if (tm_net_own() && (int32_t)vm_read32(CLIENT) >= 3) {
            if (s_wish >= 0 && vm_read32(STATE) == 2u) { s_room = (uint8_t)s_wish; s_wish = -1; }
            if (s_room != s_said) { char t[32]; s_said = s_room; vm_write8(AGAIN, 1); fprintf(stderr, "[sky] I say for the room: %s\n", s_room ? tm_sky_words(s_room, t, sizeof t) : "AS MADE"); fflush(stderr); } }
        else { s_wish = -1; s_said = s_room; } }
    static uint32_t was; if (object != was) { was = object; gone(ctx); if (object) fix(vm_read8(NEXT), "its loading begins"); }
    if (s_there) {
        rsx_weather w = tm_sky_now(); w.play = object && vm_read32(object + IS) == 0x1FFu && !vm_read32(MENUS); clock(w); tm_sky_light_live(w); { std::lock_guard<std::mutex> g(s_mx); s_now = w; }
        if (object) { tm_sky_light_frame(ctx, w); tm_sky_snow_frame(ctx, w); } }
    const rsx_weather w = tm_sky_now(); rsx_live_draw_weather(&w);
}

void tm_sky_install()
{
    tm_sky_light_install(); s_start = ppu_lookup_function(START); if (s_start) ppu_register_function(START, start); else fprintf(stderr, "[sky] the start of a level is not where it was: every match is as made\n");
}

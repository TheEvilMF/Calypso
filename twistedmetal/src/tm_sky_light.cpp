// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Light, sky, haze, fog, lamps and the cars' mirror picture by day, by night and in each weather (tm_sky.h).
 *
 * The title sets all of it in one place, the start of a level 0x00210980: the sky's picture by the table 0x00CEEA84 (level -> picture), then the numbers of levels/<map>.ltn. We put our picture's number into the table
 * before it and our numbers behind it. Read from its setters (0x003C1C10 and what it calls):
 *   sun's colour 0x0196C010, times 0x00F6BC98 = 0x0196BFC0; light from above 0x0196BFF0, times 0x00F6BC94 = 0x0196BF60, from below 0x0196C000 -> 0x0196BF70. The two factors stay as they are: the lights-out of Black Rock works
 *   with them. Shadow colour 0x0196BFE0. The way of the light 0x0196BF80; its height 0x0068BAB0(degrees).
 *   the sky's colour is (mix(haze, picture x tint, mask))^2: tint 0x00F5A33C, turn 0x006631D0, stretch 0x00663218. The picture's sun or moon has to stand where the light comes from: turn = its angle in the picture - the way of the light.
 *   haze: colour 0x00F5A4E0, how much comes in 0x00662FB0, how much is eaten 0x00663100, heights 0x0066316C.
 *   exposure: 0x00F5B7C4 on, C8 aim, D0 least, D4 most. Colour grading 0x00F5B780. Shadows of clouds 0x006517B8.
 * The menus set their own numbers after each match; what is not in a .ltn file (the table, the lamps) is put back here.
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include "tm_guest.h"
#include "tm_sky.h"
#include "tm_test_env.h"
#include "tm_eighteen.h"

namespace {
constexpr uint32_t SKIES = 0x00CEEA84u, SUN = 0x0196C010u, SUN_NOW = 0x0196BFC0u, UP = 0x0196BFF0u, UP_NOW = 0x0196BF60u, DOWN = 0x0196C000u, DOWN_NOW = 0x0196BF70u, SHADE = 0x0196BFE0u, WAY = 0x0196BF80u, BY_AMBIENT = 0x00F6BC94u, BY_SUN = 0x00F6BC98u,
    HEIGHT = 0x0196C054u, TINT = 0x00F5A33Cu, TURN = 0x0194C8A0u, STRETCH = 0x00F5A50Cu, HAZE = 0x00F5A4E0u, HAZE_NEW = 0x0194A218u, DENSE = 0x00F5A4FCu, EATS = 0x00F5A508u, EATS_BY = 0x0194C894u, LOW = 0x0194C890u, HIGH = 0x00F5A500u,
    CLOUD_FOG = 0x00F5A338u, GAMMA = 0x00F5A5B8u, SILVER = 0x00F5A368u, LEAD = 0x00F5A374u, LIT = 0x00F5A4D0u, AIM = 0x00F5B7C8u, LEAST = 0x00F5B7D0u, MOST = 0x00F5B7D4u, GRADING = 0x00F5B780u, GRADE = 0x00F5B7A0u /* r g b and how vivid, in the middle; 0x10 before it near, behind it far */, GLOW = 0x00F5B7D8u;
constexpr uint32_t CAR_IS = 0x94u /* u8 1 */, CAR_STATE = 0x8Cu /* 4: it is there */, CAR_LAMPS = 0xAABCu, LAMPS_ON = 0x4000000u, LIGHTS_OUT = 0x011E74C1u /* Black Rock: 0 = out */;

float real(uint32_t at) { const uint32_t v = vm_read32(at); float f; memcpy(&f, &v, 4); return f; }
void real(uint32_t at, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(at, v); }

/* everything a look has, in the title's units */
struct Look {
    float sun[3], height, up[3], down[3], shade[3];
    float sky, tint[3], turn, stretch, gamma, cloud_fog, silver[3], lead, lit;      /* sky: the picture's number, -1 .. 13 */
    float haze[3], dense, eats, eats_by[3], low, high;
    float aim, least, most, grading, grade[3], vivid, glow, clouds;
};
struct Name { const char* name; int at, n; };
#define AT(f, n) { #f, (int)offsetof(Look, f), n }
constexpr Name NAMES[] = { AT(sun, 3), AT(height, 1), AT(up, 3), AT(down, 3), AT(shade, 3), AT(sky, 1), AT(tint, 3), AT(turn, 1), AT(stretch, 1), AT(gamma, 1), AT(cloud_fog, 1), AT(silver, 3), AT(lead, 1), AT(lit, 1), AT(haze, 3), AT(dense, 1), AT(eats, 1),
    AT(eats_by, 3), AT(low, 1), AT(high, 1), AT(aim, 1), AT(least, 1), AT(most, 1), AT(grading, 1), AT(grade, 3), AT(vivid, 1), AT(glow, 1), AT(clouds, 1) };
#undef AT
struct Rgb { float v[3]; };
void set(float* to, float r, float g, float b) { to[0] = r; to[1] = g; to[2] = b; }
void mul(float* to, float k) { to[0] *= k; to[1] *= k; to[2] *= k; }
void mul(float* to, float r, float g, float b) { to[0] *= r; to[1] *= g; to[2] *= b; }

Look s_made; bool s_have, s_ours; int s_level = -1; int32_t s_sky_was; uint32_t s_object;

Look read_look()
{
    Look l{}; const auto three = [](uint32_t at, float* v) { for (int i = 0; i < 3; i++) v[i] = real(at + 4 * i); };
    three(SUN, l.sun); l.height = real(HEIGHT); three(UP, l.up); three(DOWN, l.down); three(SHADE, l.shade); l.sky = (float)(int32_t)vm_read32(0x00F5A510u); three(TINT, l.tint); l.turn = real(TURN); l.stretch = real(STRETCH); l.gamma = (float)vm_read8(GAMMA);
    l.cloud_fog = real(CLOUD_FOG); three(SILVER, l.silver); l.lead = real(LEAD); l.lit = real(LIT); three(HAZE, l.haze); l.dense = real(DENSE) * -1000.0f; l.eats = real(EATS); three(EATS_BY, l.eats_by); l.low = real(LOW); l.high = real(HIGH);
    l.aim = real(AIM); l.least = real(LEAST); l.most = real(MOST); l.grading = (float)vm_read8(GRADING); three(GRADE, l.grade); l.vivid = real(GRADE + 12); l.glow = real(GLOW); l.clouds = 1; return l;
}
void put_look(ppu_context* ctx, const Look& l, const Look& made)
{
    const auto three = [](uint32_t at, const float* v, float k) { for (int i = 0; i < 3; i++) real(at + 4 * i, v[i] * k); };
    three(SUN, l.sun, 1); three(SUN_NOW, l.sun, real(BY_SUN)); three(UP, l.up, 1); three(UP_NOW, l.up, real(BY_AMBIENT)); three(DOWN, l.down, 1); three(DOWN_NOW, l.down, real(BY_AMBIENT)); three(SHADE, l.shade, 1);
    three(TINT, l.tint, 1); real(CLOUD_FOG, l.cloud_fog); three(SILVER, l.silver, 1); real(LEAD, l.lead); vm_write8(GAMMA, l.gamma != 0);
    three(HAZE, l.haze, 1); vm_write8(HAZE_NEW, 1); real(AIM, l.aim); real(LEAST, l.least); real(MOST, l.most); vm_write8(GRADING, l.grading != 0); if (l.grading != 0 && (memcmp(l.grade, made.grade, 12) || l.vivid != made.vivid)) for (int k = -1; k < 2; k++) { three(GRADE + 16 * k, l.grade, 1); real(GRADE + 16 * k + 12, l.vivid); } real(GLOW, l.glow);
    Frame f(ctx); const auto call = [&](uint32_t fn, float a, float b = 0, float c = 0) { ctx->fpr[1] = a; ctx->fpr[2] = b; ctx->fpr[3] = c; f.run(fn); };
    if (l.height != made.height || real(HEIGHT) != l.height) call(0x0068BAB0u, l.height);
    call(0x00663218u, l.stretch); call(0x006631D0u, l.turn); call(0x00662FB0u, l.dense); call(0x00663070u, l.eats_by[0], l.eats_by[1], l.eats_by[2]); call(0x00663100u, l.eats); call(0x0066316Cu, l.low, l.high); call(0x00662F34u, l.lit);
    if (l.clouds <= 0.0f && made.clouds > 0.0f) { ctx->gpr[3] = 0; call(0x006517B8u, 5120.0f, 0.0f); }      /* no shadows of clouds under a closed sky */
}

/* ---- the looks ---- */
/* where the light comes from, in degrees, and the angle at which a picture's sun or moon stands in it */
float light_from() { return std::atan2(-real(WAY + 4), -real(WAY)) * 57.29578f; }

int picture(int level, int hour, int kind, bool night)      /* -99: the title's own */
{
    const bool own_night = night && hour != WX_DAY && (level == 8 || level == 16);      /* LA Skyline by night: its picture is the city around it */
    if (own_night) return -99;
    if (kind == WX_RAIN || kind == WX_FOG || kind == WX_SNOW) return 1;
    if (hour == WX_DAY) return 5;
    if (hour == WX_NIGHT && !(level == 4 || level == 5 || level == 18 || level == 19)) return 5;
    return -99;
}
void grade(Look& l, float r, float g, float b, float vivid) { l.grading = 1; set(l.grade, r, g, b); l.vivid = vivid; }
constexpr bool made_night(int level) { return level == 4 || level == 5 || level == 8 || level == 16 || level == 18 || level == 19; }
/* the arena's picture: its sun or moon stands 0.316 x stretch high (tangent) */
float stretch_to(float height) { const float s = std::tan(height * 0.0174533f) / 0.316f; return s < 1.2f ? 1.2f : s > 2.6f ? 2.6f : s; }

/* DAY: noon light, blue sky, short warm-white sun, blue shadows. NIGHT: moon, blue-black sky, dark enough that lamps, fire and neon are what one sees, and light enough that a car stands out of the road. */
void hour_look(Look& l, int level, int hour)
{
    if (hour == WX_DAY) {
        l.height = l.height < 35 ? 35.0f : l.height > 50 ? 50.0f : l.height; set(l.sun, 4.4f, 4.0f, 3.3f); set(l.up, .50f, .58f, .72f); set(l.down, .36f, .34f, .30f); set(l.shade, .12f, .16f, .2f); set(l.tint, 3.0f, 2.9f, 2.3f); l.stretch = stretch_to(l.height); l.gamma = 1;
        set(l.haze, .24f, .31f, .42f); l.dense = .15f; l.eats = .43f; l.aim = 3.4f; l.least = .25f; l.most = 4; grade(l, 1.02f, 1.0f, .97f, 1.12f); set(l.silver, 0, 0, 0); l.lead = l.lit = 0; }
    else if (hour == WX_NIGHT && !made_night(level)) {
        set(l.sun, .50f, .60f, .80f); set(l.up, .15f, .18f, .23f); set(l.down, .13f, .14f, .16f); set(l.tint, .56f, .55f, .56f); l.stretch = stretch_to(l.height); l.gamma = 1; set(l.haze, .04f, .05f, .08f); l.dense = .3f; l.eats = 1.0f;
        l.aim = .8f; l.least = .5f; l.most = 2.5f; grade(l, 1, 1, 1, 1.05f); set(l.silver, 0, 0, 0); l.lead = l.lit = 0; }
}
/* One rule for each weather, over every hour and level. night: the hour's, or the level's own. own_sky: LA Skyline by night keeps its picture, it is the city around it. */
void weather_look(Look& l, int kind, bool night, bool own_sky)
{
    if (kind == WX_CLEAR) { l.dense *= .5f; l.eats *= .6f; return; }
    if (kind != WX_RAIN && kind != WX_FOG && kind != WX_SNOW) return;
    l.clouds = 0; set(l.silver, 0, 0, 0); l.lead = l.lit = 0; if (!own_sky) { l.stretch = 1; l.turn = 1; l.gamma = 1; }
    if (kind == WX_RAIN) l.height = 80;      /* what light a closed sky lets through comes from above: a low sun drew a glittering path on the wet ground */
    if (!night) {      /* a closed grey sky: no sun, light from everywhere */
        set(l.sun, .70f, .72f, .78f); set(l.up, .62f, .67f, .76f); set(l.down, .36f, .37f, .38f); set(l.tint, 1.15f, 1.18f, 1.24f); set(l.haze, .13f, .14f, .155f); l.dense = .4f; l.eats = 1.6f; l.aim = 2.7f; l.least = .3f; l.most = 3.5f; grade(l, .97f, 1, 1.04f, .85f);
        if (kind == WX_SNOW) { set(l.sun, .90f, .93f, 1.0f); set(l.up, .85f, .92f, 1.04f); set(l.down, .62f, .65f, .70f); set(l.tint, 1.75f, 1.80f, 1.88f); set(l.haze, .36f, .39f, .43f); l.aim = 3.4f; grade(l, .98f, 1, 1.03f, .85f); }
        if (kind == WX_FOG) { set(l.sun, 1.3f, 1.25f, 1.15f); set(l.up, .66f, .72f, .82f); set(l.tint, 1.4f, 1.42f, 1.45f); set(l.haze, .46f, .52f, .60f); l.dense = .3f; l.eats = 1.2f; l.aim = 2.8f; grade(l, .98f, 1, 1.02f, .9f); } }
    else {
        set(l.sun, .20f, .24f, .32f); set(l.up, .20f, .23f, .29f); set(l.down, .15f, .16f, .18f); if (!own_sky) set(l.tint, .34f, .37f, .42f); else mul(l.tint, .6f); set(l.haze, .035f, .042f, .055f); l.dense = .4f; l.eats = 1.5f; l.aim = .8f; l.least = .5f; l.most = 2.5f; grade(l, .98f, 1, 1.03f, .95f);
        if (kind == WX_RAIN) { set(l.sun, .24f, .29f, .39f); set(l.up, .25f, .30f, .40f); set(l.down, .22f, .235f, .26f); set(l.haze, .024f, .029f, .040f); l.aim = 1.15f; }      /* wet ground swallows light: brighter than the others, or nobody sees a car on the grass. The clouds are night all the same (rsx_rain.h) */
        if (kind == WX_SNOW) { mul(l.down, 1.5f); mul(l.up, 1.15f); if (!own_sky) set(l.tint, .46f, .50f, .58f); set(l.haze, .05f, .062f, .085f); l.aim = .95f; }
        if (kind == WX_FOG) { if (!own_sky) set(l.tint, .57f, .60f, .66f); set(l.haze, .063f, .077f, .099f); l.dense = .3f; l.eats = 1.2f; l.aim = .95f; } }
}

/* ---- our own tests: TM_SKY_LIVE=<file>, read again whenever it changes. Lines: a name of NAMES and its numbers; "hour 2", "kind 2" (rsx_weather.h) change the look in the running match; "#..." nothing ---- */
struct Live { bool on; long long stamp; int hour = -1, kind = -1; char text[4096]; int32_t sky_is = -99; } s_live;
bool live_read()
{
    static const char* const path = tm_test_env("TM_SKY_LIVE"); if (!path || !*path) return false; struct stat st; if (stat(path, &st)) return false;
    const long long stamp = (long long)st.st_mtime * 100000 + st.st_size; char now[4096]; FILE* f = fopen(path, "rb"); if (!f) return false; const size_t n = fread(now, 1, sizeof now - 1, f); fclose(f); now[n] = 0;
    if (s_live.on && !strcmp(now, s_live.text)) return false; memcpy(s_live.text, now, n + 1); s_live.on = true; s_live.stamp = stamp; s_live.hour = s_live.kind = -1;
    for (const char* p = now; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : nullptr) { sscanf(p, " hour %d", &s_live.hour); sscanf(p, " kind %d", &s_live.kind); }
    return true;
}
void live_change(Look& l, const Look& made)
{
    if (!s_live.on) return;
    for (const char* p = s_live.text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : nullptr) {
        char name[32]; float v[3]; const int n = sscanf(p, " %31[a-z_] %f %f %f", name, &v[0], &v[1], &v[2]) - 1; if (n < 1) continue;
        for (const Name& k : NAMES) if (!strcmp(k.name, name)) for (int i = 0; i < k.n; i++) memcpy((char*)&l + k.at + 4 * i, &v[i < n ? i : n - 1], 4); }
    (void)made;
}

float disc_of(int sky) { return sky == 5 ? -89.0f : NAN; }
Look look_of(const rsx_weather& w)
{
    Look l = s_made; const int hour = s_live.on && s_live.hour >= 0 ? s_live.hour : w.hour, kind = s_live.on && s_live.kind >= 0 ? s_live.kind : w.kind; const bool night = hour ? hour == WX_NIGHT : w.night;
    const int own = picture(s_level, hour, kind, night); if (own != -99) l.sky = (float)own;
    hour_look(l, s_level, hour); weather_look(l, kind, night, own == -99); live_change(l, s_made);
    const float disc = disc_of((int)l.sky); if (!std::isnan(disc) && l.sky != s_made.sky) l.turn = disc - light_from();
    return l;
}
void lamps(ppu_context* ctx, uint32_t car, bool on) { if ((vm_read32(car + CAR_LAMPS) & LAMPS_ON ? true : false) != on) Frame(ctx).call(0x00067870u, car, on); }
int lamps_wish() { const rsx_weather w = tm_sky_now(); return w.hour == WX_NIGHT ? 1 : w.hour == WX_DAY ? 0 : -1; }      /* -1: as the title does */
void all_lamps(ppu_context* ctx, bool on)
{
    for (uint32_t i = 0; i < 64; i++) { const uint32_t v = vm_read32(TM_AT_ACTIVE + 4 * i); if (!v) break; if (vm_read8(v + CAR_IS) == 1 && vm_read32(v + CAR_STATE) == 4u) lamps(ctx, v, on); }
}
void (*s_new_car)(void*); void (*s_new_car2)(void*);
void new_car(ppu_context* ctx, tm_ppu_fn was)
{
    const uint32_t car = (uint32_t)ctx->gpr[3]; was(ctx); drain(ctx); const int on = lamps_wish(); if (on >= 0 && car) lamps(ctx, car, on != 0);
}
}   // namespace

/* What the cars mirror is one picture for each level (reflectionmaps/<level>_r.rtt, all of one size). Another hour takes the one the title's own artists made of another level at that hour: the desert by day, the arena's town by night, the
 * clouds over the city under a closed sky. Only the file that is opened changes. */
extern "C" { extern void (*ppu_fs_path_hook)(const char* guest, char* host, size_t cap); }
static void (*s_next_path)(const char*, char*, size_t);
static void on_path(const char* guest, char* host, size_t cap)
{
    const char* f = guest ? strstr(guest, "/reflectionmaps/") : nullptr; char other[512];
    if (f) {
        const rsx_weather w = tm_sky_next(); const bool closed = w.kind == WX_RAIN || w.kind == WX_FOG || w.kind == WX_SNOW, own_city = w.level == 8 || w.level == 16; const char* want = nullptr;
        if (w.night) { if (w.hour == WX_NIGHT && !made_night(w.level)) want = closed ? "times_r.rtt" : "arena_r.rtt"; else if (closed && !own_city) want = "times_r.rtt"; }
        else want = closed ? "city_r.rtt" : w.hour == WX_DAY ? "chase_r.rtt" : nullptr;
        char* own = strrchr(host, '/'); char* back = strrchr(host, '\\'); if (!own || (back && back > own)) own = back;
        if (want && own && strcmp(own + 1, want) && (size_t)snprintf(other, sizeof other, "%.*s%s", (int)(own + 1 - host), host, want) < sizeof other && strlen(other) < cap) {
            struct stat a, b; if (!stat(other, &b) && !stat(host, &a) && a.st_size == b.st_size) { fprintf(stderr, "[sky] the cars mirror %s instead of %s\n", want, own + 1); fflush(stderr); snprintf(host, cap, "%s", other); } } }
    if (s_next_path) s_next_path(guest, host, cap);
}
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void tm_sky_light_install()
{
    s_next_path = ppu_fs_path_hook; ppu_fs_path_hook = on_path;
    s_new_car = ppu_lookup_function(0x00064B38u); s_new_car2 = ppu_lookup_function(0x0018DBB0u);
    if (s_new_car) ppu_register_function(0x00064B38u, [](ppu_context* c) { new_car(c, s_new_car); }); if (s_new_car2) ppu_register_function(0x0018DBB0u, [](ppu_context* c) { new_car(c, s_new_car2); });
}

void tm_sky_light_before(ppu_context*, uint32_t object, const rsx_weather& w)
{
    s_have = false; s_object = object; s_level = w.level; live_read(); const int hour = s_live.on && s_live.hour >= 0 ? s_live.hour : w.hour, kind = s_live.on && s_live.kind >= 0 ? s_live.kind : w.kind;
    s_ours = hour || kind; if (!s_ours || w.level < 0 || w.level > 20) return;
    int own = picture(w.level, hour, kind, hour ? hour == WX_NIGHT : w.night); Look l{}; l.sky = (float)own; live_change(l, l); own = (int)l.sky; if (own == -99) return;
    s_sky_was = (int32_t)vm_read32(SKIES + 4u * (uint32_t)w.level); vm_write32(SKIES + 4u * (uint32_t)w.level, (uint32_t)own); s_live.sky_is = own; s_have = true;
}
void tm_sky_light_behind(ppu_context* ctx, uint32_t, const rsx_weather& w)
{
    if (s_have) { vm_write32(SKIES + 4u * (uint32_t)w.level, (uint32_t)s_sky_was); s_have = false; }
    static const bool testing = tm_test_env("TM_SKY_LIVE") != nullptr; if (!s_ours && !testing) return;
    s_made = read_look(); s_live.sky_is = (int32_t)vm_read32(0x00F5A510u); s_made.sky = (float)(int32_t)vm_read32(SKIES + 4u * (uint32_t)w.level); s_ours = true;
    if (w.hour || w.kind || s_live.on) put_look(ctx, look_of(w), s_made);
}
/* The sun's lens flare (LensFlare.cpp: record 0x018C9F40, for each view at +8 + 12 v the two places of its count): as strong as the largest part of the sun's colour x the share of its disc that is seen, at once. With our DAY it was up to
 * twice as strong as the title's own and went on and off within two or three pictures behind every post: a white and pink patch flickering over houses and road (the owner, 2026-12-30). So with a look of ours it follows in a quarter of a
 * second and is never stronger than the title's own sun of that level makes it (a level made at night: than Sunsprings'). As made: the title's. */
extern "C" void cellGcmSoftReport(uint32_t n, uint32_t a, uint32_t b, float seconds, float most);
static void sun_flare(const rsx_weather& w)
{
    constexpr uint32_t FLARE = 0x018C9F40u; const bool ours = s_ours && s_level == w.level && (w.hour || w.kind || (s_live.on && (s_live.hour > 0 || s_live.kind > 0))); static bool was; if (!ours && !was) return; was = ours;
    static const bool hard = tm_test_env("TM_FLARE_HARD") != nullptr; const float now = std::fmax(real(SUN_NOW), std::fmax(real(SUN_NOW + 4), real(SUN_NOW + 8)));
    const float own = made_night(s_level) ? 2.4f : std::fmax(s_made.sun[0], std::fmax(s_made.sun[1], s_made.sun[2]));
    for (uint32_t v = 0; v < 4; v++) { const uint32_t a = vm_read16(FLARE + 8 + 12 * v), b = vm_read16(FLARE + 10 + 12 * v); cellGcmSoftReport(v, a, b, ours && !hard && a != b ? .25f : 0.0f, now > own ? own / now : 1.0f); }
}
void tm_sky_light_frame(ppu_context* ctx, const rsx_weather& w)
{
    sun_flare(w);
    if (!s_ours || s_level != w.level) return;
    static int out; const int now = vm_read8(LIGHTS_OUT); if (now && !out && w.hour == WX_NIGHT && w.play) all_lamps(ctx, true); out = now;      /* Black Rock's lights are on again: the title has put the cars' lamps out */
    static bool played; if (w.play && !played && (w.hour == WX_NIGHT || w.hour == WX_DAY)) all_lamps(ctx, w.hour == WX_NIGHT); played = w.play != 0;
    static int turn; if (++turn % 15 || !tm_test_env("TM_SKY_LIVE") || !live_read()) return;
    const Look l = look_of(w); const int32_t sky = (int32_t)l.sky; const uint32_t at = SKIES + 4u * (uint32_t)w.level;
    if (sky != s_live.sky_is) { const uint32_t was = vm_read32(at); vm_write32(at, (uint32_t)sky); { Frame f(ctx); f.call(0x00663748u, (uint32_t)w.level, vm_read32(vm_read32(vm_read32(0x00F3EB44u) + 4u) + 0x154u)); } vm_write32(at, was); s_live.sky_is = sky; }
    put_look(ctx, l, s_made); if (const int h = s_live.hour >= 0 ? s_live.hour : w.hour; h) all_lamps(ctx, h == WX_NIGHT); fprintf(stderr, "[sky] TM_SKY_LIVE: picture %d, sun %.2f %.2f %.2f, haze %.3f dense %.2f eats %.2f\n", sky, l.sun[0], l.sun[1], l.sun[2], l.haze[0], l.dense, l.eats); fflush(stderr);
}
void tm_sky_light_live(rsx_weather& w)
{
    if (!s_live.on || !s_ours) return; if (s_live.hour >= 0 && s_live.hour != w.hour) { w.hour = s_live.hour; w.night = w.hour ? w.hour == WX_NIGHT : made_night(w.level); } if (s_live.kind >= 0) w.kind = s_live.kind;
}
void tm_sky_light_end(ppu_context*)
{
    if (s_have && s_level >= 0 && s_level <= 20) vm_write32(SKIES + 4u * (uint32_t)s_level, (uint32_t)s_sky_was);
    s_have = s_ours = false; s_level = -1; sun_flare({});
}

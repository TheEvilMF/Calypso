/*
 * Crazy 8, Yellow Jacket, Twister and the Dragula: who they are, and their files (the idea stands in tm_newcars.h). BCUS98106 1.06.
 *
 * Files: <Calypso>\newcars\<car>\<path under USRDIR>, made by the setup from our part and the player's own disc. newcars.stamp, written last, holds the number of the set and every file with its
 * length. Only a whole set of this program's own number is used: a file that is missing or cut short means loading for ever, one that is too large overwrites the next car, one of another set has
 * other hit boxes than on the other players' PCs. A car without files is in no menu here; driven by somebody else he wears his lender's body.
 * Tests: TM_NEWCAR_BOTS=<letters> the computer drivers' cars by place: 0 1 2 3 ours, a..y the game's 900..924, - as drawn. TM_NEWCAR=<letter> the player at this PC, whatever was chosen. Both: @<file> = the
 * letters stand in there and are read each time somebody gets a car.
 * With one of them files without a stamp are taken, too. TM_NEWCARS_DIR: another folder than newcars\ beside or above the program.
 */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "tm_newcars.h"
#include "tm_fullcars.h"
#include "tm_newcars_rows.inc"
#if __has_include("tm_newcars_set.h")
#include "tm_newcars_set.h"      /* TM_NEWCARS_SET: the set of files this program was made with */
#endif
#ifndef TM_NEWCARS_SET
#define TM_NEWCARS_SET 0u
#endif

namespace fs = std::filesystem;
extern "C" { extern void (*ppu_fs_path_hook)(const char* guest, char* host, size_t cap); }
float (*tm_newcar_balance)(const char* name, float own, bool whole);

#define LIFTED(X) void func_##X##_lifted(ppu_context*)
#define ORIGINAL(X) do { func_##X##_lifted(ctx); drain(ctx); } while (0)

namespace {
constexpr uint32_t CARS = 0x012BB0F0u /* the vehicle of each of the 16 places */, PLAYERS = 0x01695380u, HERE = 0x01695300u /* the players at this PC, 4 pointers */, HERE_N = 0x01220A94u, MODE = 0x016519D5u;
constexpr uint32_t V_NUMBER = 0x68u, V_ROW = 0x6Cu, V_STATE = 0x8Cu /* 4: its files are in */, P_WANT = 0x124u /* the car he chose */, P_HAS = 0x138u /* the one that was made */;
#define CAR(k, lender, file, pre, name) { tm_newcar_type(k), k, lender, file, pre, 2, k_newcar_rows[k].size, k_newcar_rows[k].health, k_newcar_rows[k].recharge, name, false, 0, 0 }
TmNewCar s_cars[TM_NEWCARS] = { CAR(0, 914, "crazy8", "c8", u"Crazy 8"), CAR(1, 910, "yjacket", "yj", u"Yellow Jacket"), CAR(2, 901, "twister", "twi", u"Twister"), CAR(3, 910, "dragula", "dra", u"Dragula") };
#undef CAR

/* A mod's balance.csv changes ours by names like the game's own: CRAZY8_INITIAL_HEALTH, crazy8 - SpecialRegenTime, .. - HackTime, .. - RamSize. Online the program's numbers count, for everybody. */
void balance()
{
    static constexpr const char* NAME[TM_NEWCARS][2] = { { "CRAZY8", "crazy8" }, { "YELLOWJACKET", "yellowjacket" }, { "TWISTER", "twister" }, { "DRAGULA", "dragula" } };
    if (tm_newcar_balance) for (TmNewCar& c : s_cars) {
        const TmNewCarRows& own = k_newcar_rows[c.k]; TmNewCarRows& now = s_newcar_rows[c.k];
        const auto of = [&](int how, const char* what, float v, bool whole) { return tm_newcar_balance((std::string(NAME[c.k][how]) + what).c_str(), v, whole); };
        c.health = now.health = std::max(1.f, of(0, "_INITIAL_HEALTH", own.health, true)); c.recharge = now.recharge = of(1, " - SpecialRegenTime", own.recharge, false);
        now.hack_time = of(1, " - HackTime", own.hack_time, false); now.ram_size = std::clamp((int)of(1, " - RamSize", (float)own.ram_size, true), 0, 5); }
}

uint32_t player_at(uint32_t n) { return PLAYERS + 0x200u * n; }
uint32_t vehicle_at(uint32_t place) { return place < 16u ? vm_read32(CARS + 4u * place) : 0; }
uint32_t r(const ppu_context* ctx, int i) { return (uint32_t)ctx->gpr[i]; }
struct Lent {      /* bytes of the game's that say something else for the time of one call */
    uint32_t a, n; uint8_t was[8];
    Lent(uint32_t at, uint32_t count, uint8_t v) : a(at), n(count) { for (uint32_t i = 0; i < n; i++) was[i] = vm_read8(a + i), vm_write8(a + i, v); }
    ~Lent() { for (uint32_t i = 0; i < n; i++) vm_write8(a + i, was[i]); }
};
struct OwnNumber {      /* a vehicle of ours says its own number for the time of one call: where the program compares it with the car that was chosen */
    uint32_t v; const TmNewCar* c;
    explicit OwnNumber(uint32_t vehicle) : v(vehicle), c(tm_newcar_of(vehicle)) { if (c && vm_read32(v + V_NUMBER) == c->lender) vm_write32(v + V_NUMBER, c->type); else c = nullptr; }
    ~OwnNumber() { if (c && vm_read32(v + V_NUMBER) == c->type) vm_write32(v + V_NUMBER, c->lender); }
    OwnNumber(const OwnNumber&) = delete;
};

/* ---- the files ---- */
std::unordered_map<std::string, std::string> s_files;      /* path under USRDIR, small letters -> ours */
std::vector<std::string> s_large;                           /* folders with a car's own pictures in twice the size (<car>\hd) */
void (*s_next)(const char*, char*, size_t);

std::string key_of(const char* p) { std::string k; for (; *p; p++) { const char c = *p == '\\' ? '/' : *p >= 'A' && *p <= 'Z' ? (char)(*p + 32) : *p; if (c != '/' || (!k.empty() && k.back() != '/')) k += c; } return k; }
void on_path(const char* guest, char* host, size_t cap)      /* asked for one of ours and nobody has it (a mod can): here it is */
{
    if (!strncmp(guest, "/dev_bdvd/", 10) || !strncmp(guest, "/dev_hdd0/game/", 15) || !strncmp(guest, "/app_home/", 10))
        if (const char* u = strstr(guest, "/USRDIR/"))
            if (std::string key = key_of(u + 8), ours; tm_newcars_announcer_file(key, ours)) { if (const auto it = s_files.find(ours); it != s_files.end()) snprintf(host, cap, "%s", it->second.c_str()); }
            else if (const auto it = s_files.find(key); it != s_files.end()) {
                std::error_code ec; bool there = false; try { there = fs::exists(fs::path(host), ec); } catch (...) {}
                if (!there) snprintf(host, cap, "%s", it->second.c_str());
                static int said; if (said++ < 40) { fprintf(stderr, "[newcars] %s from %s\n", u + 8, host); fflush(stderr); } }
    if (s_next) s_next(guest, host, cap);
}
std::string text_of(const fs::path& p) { try { return p.generic_string(); } catch (...) { return {}; } }      /* letters this Windows has no 8-bit form for */
fs::path folder(bool test)
{
    fs::path at; std::error_code ec;
#ifdef _WIN32
    if (const wchar_t* e = _wgetenv(L"TM_NEWCARS_DIR"); e && *e) return fs::path(e);
    wchar_t exe[2048]; const DWORD n = GetModuleFileNameW(nullptr, exe, 2048); if (n && n < 2048) at = fs::path(exe).parent_path();
#else
    if (const char* e = getenv("TM_NEWCARS_DIR"); e && *e) return fs::path(e);
    at = fs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
    for (int i = 0; i < 5 && !at.empty(); i++, at = at.parent_path()) {
        const fs::path d = at / "newcars"; if (fs::is_regular_file(d / "newcars.stamp", ec) || (test && fs::is_directory(d, ec))) return d;
        if (at == at.root_path()) break; }
    return {};
}
/* An archive's sizes without the names in it: the largest is the .vram, the others go to main memory. */
bool archive_use(const fs::path& p, uint64_t& rest, uint64_t& large)
{
    std::ifstream f(p, std::ios::binary); unsigned char h[32]; rest = large = 0; if (!f.read((char*)h, 32) || memcmp(h, "PSAR", 4)) return false;
    const auto be = [](const unsigned char* q, int n) { uint64_t v = 0; while (n--) v = v << 8 | *q++; return v; };
    const uint64_t size = be(h + 16, 4), count = be(h + 20, 4); if (size != 30 || count > 64) return false;
    for (uint64_t i = 0; i < count; i++) { unsigned char e[30]; if (!f.read((char*)e, 30)) return false; const uint64_t n = be(e + 20, 5); if (n > large) rest += large, large = n; else rest += n; }
    return true;
}
void find_files(bool test)
{
    const fs::path dir = folder(test); if (dir.empty()) return;      /* a Calypso without them */
    struct Got { std::vector<std::pair<std::string, std::string>> files; std::string why; bool near_ = false, far_ = false; uint64_t ui[2] = {}; } got[TM_NEWCARS];
    const auto take = [&](uint32_t k, const char* path, uint64_t rest, uint64_t large) {      /* the places of the game's own cars in its memory */
        Got& g = got[k]; const std::string p = key_of(path), name = std::string(s_cars[k].file) + ".psarc"; const auto fits = [&](uint64_t a, uint64_t b) { if (rest > a || large > b) g.why = p + " is too large"; };
        if (p == "cars/" + name) g.near_ = true, fits(3300000, 7339000); else if (p == "rcars/" + name) g.far_ = true, fits(1110000, 2620000); else if (p == "ui/" + name) g.ui[0] = rest, g.ui[1] = large;
        const std::string host = text_of(dir / s_cars[k].file / path); if (host.empty()) g.why = "the folder's name has letters the game cannot open"; g.files.emplace_back(p, host); };
    std::error_code ec; std::string stamp; { std::ifstream f(dir / "newcars.stamp", std::ios::binary); if (f) { stamp.resize(65536); f.read(&stamp[0], (std::streamsize)stamp.size()); stamp.resize((size_t)f.gcount()); } }
    if (stamp.empty() && test) {
        fprintf(stderr, "[newcars] %s: no stamp, taken for a test\n", text_of(dir).c_str());
        for (uint32_t k = 0; k < TM_NEWCARS; k++)
            for (fs::recursive_directory_iterator it(dir / s_cars[k].file, ec), end; !ec && it != end; it.increment(ec)) if (it->is_regular_file(ec)) {
                uint64_t a = 0, b = 0; if (it->path().extension() == ".psarc" && !archive_use(it->path(), a, b)) got[k].why = "an archive is not whole";
                take(k, text_of(it->path().lexically_relative(dir / s_cars[k].file)).c_str(), a, b); }
    } else {
        int form = 0, lines = 0, end = -1; unsigned set = 0; const char* p = stamp.c_str(); bool good = sscanf(p, "CALYPSO NEW CARS %d %X", &form, &set) == 2 && form == 1;
        while (good && end < 0 && (p = strchr(p, '\n')) != nullptr && *++p) {
            char car[16], path[96]; unsigned len, rest, large; if (sscanf(p, "END %d", &end) == 1) break;
            if (sscanf(p, "%15s %u %u %u %95s", car, &len, &rest, &large, path) != 5 || strstr(path, "..") || strchr(path, ':')) { good = false; break; }
            lines++; for (uint32_t k = 0; k < TM_NEWCARS; k++) if (!strcmp(car, s_cars[k].file)) {
                const uintmax_t n = fs::file_size(dir / car / path, ec); if (ec) got[k].why = std::string(path) + " is missing"; else if (n != len) got[k].why = std::string(path) + " has " + std::to_string(n) + " bytes, not " + std::to_string(len);
                take(k, path, rest, large); } }
        if (!good || end != lines || set != TM_NEWCARS_SET) { fprintf(stderr, "[newcars] left out: %s (set %08X, this program's %08X)\n", good && end == lines ? "the files belong to another version" : "the list of the files is not whole", set, (unsigned)TM_NEWCARS_SET); return; } }
    uint64_t ui[2] = {};
    for (uint32_t k = 0; k < TM_NEWCARS; k++) {
        Got& g = got[k]; if (g.files.empty()) continue;
        if (g.why.empty() && !(g.near_ && g.far_)) g.why = "a model is missing";
        if (g.why.empty() && (ui[0] + g.ui[0] > 12000000u || ui[1] + g.ui[1] > 50000000u)) g.why = "no room for his model in the menus";
        if (!g.why.empty()) { fprintf(stderr, "[newcars] %s left out: %s\n", s_cars[k].file, g.why.c_str()); continue; }
        ui[0] += g.ui[0]; ui[1] += g.ui[1]; s_cars[k].files = true; s_cars[k].ui_main = (uint32_t)g.ui[0]; s_cars[k].ui_video = (uint32_t)g.ui[1]; bool large = false; for (auto& f : g.files) if (!f.first.compare(0, 3, "hd/")) large = true; else s_files.emplace(std::move(f.first), std::move(f.second));
        if (large) s_large.push_back(text_of(dir / s_cars[k].file / "hd"));
        fprintf(stderr, "[newcars] %s: %zu files\n", s_cars[k].file, g.files.size()); }
}

}   // namespace
bool tm_newcar_file(const std::string& key) { return s_files.count(key) != 0; }      /* the list is made once at the start */
namespace {
/* ---- tests: other cars than the chosen ones ---- */
const char *s_me, *s_bots; struct { uint32_t was, now; } s_put[16];
/* the letter for place i of a line of letters; @<file>: of what stands in the file at this moment (only letters count, so any editor will do) */
char test_letter(const char* s, uint32_t i)
{
    char t[64], *e = t;
    if (*s == '@') {
        if (FILE* f = fopen(s + 1, "rb")) { for (int c; e < t + sizeof t - 1 && (c = fgetc(f)) != EOF; ) if (c == '-' || (c >= '0' && c < '0' + (int)TM_NEWCARS) || (c >= 'a' && c <= 'y')) *e++ = (char)c; fclose(f); }
        *e = 0; s = t;
    }
    return *s ? s[i % strlen(s)] : '-';
}
uint32_t test_choice(uint32_t n, uint32_t want)
{
    if (!s_me && !s_bots) return want;
    bool here = false; for (uint32_t i = 0; i < 4; i++) here |= vm_read32(HERE + 4u * i) == player_at(n);
    const char c = here ? s_me ? test_letter(s_me, 0) : '-' : s_bots ? test_letter(s_bots, n) : '-';
    const uint32_t t = c >= '0' && c < '0' + (int)TM_NEWCARS ? tm_newcar_type((uint32_t)(c - '0')) : c >= 'a' && c <= 'y' ? 900u + (uint32_t)(c - 'a') : want;
    if (t != want) s_put[n] = { want, t };
    return t;
}
void test_note()      /* the caller of 1DAD9C has written the number it asked for: put right before anybody looks */
{
    for (uint32_t n = 0; n < 16; n++) if (const uint32_t p = player_at(n); s_put[n].now && vm_read32(p + P_WANT) == s_put[n].was && vm_read32(p + P_HAS) == s_put[n].was) { vm_write32(p + P_WANT, s_put[n].now); vm_write32(p + P_HAS, s_put[n].now); s_put[n].now = 0; }
}

bool taken(uint32_t type) { for (uint32_t p = PLAYERS; p < player_at(16); p += 0x200u) if (vm_read32(p + 0x170u) && vm_read32(p + P_WANT) == type) return true; return false; }      /* somebody in the match has this car */
/* One of ours for a computer driver, as often as each of the game's own; 0: the game's draw stays. */
uint32_t draw(uint32_t games)
{
    static uint32_t x = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() | 1u; uint32_t mine[TM_NEWCARS], n = 0;
    for (const TmNewCar& c : s_cars) if (c.files && !taken(c.type)) mine[n++] = c.type;
    if (!n) return 0;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5; const uint32_t i = x % (games + n); return i < n ? mine[i] : 0;
}

int s_making = -1;      /* the one of ours that 1DAD9C makes right now */
void name_of(ppu_context* ctx, uint32_t vehicle) { if (const TmNewCar* c = tm_newcar_of(vehicle)) ctx->gpr[4] = c->type + 100u; }      /* text "notrans" 1025.., 1016 */
}   // namespace

const TmNewCar* tm_newcar(uint32_t type) { const uint32_t k = tm_newcar_k(type); return k < TM_NEWCARS ? &s_cars[k] : nullptr; }
const TmNewCar* tm_newcar_of(uint32_t v) { const uint32_t k = v ? vm_read32(v + V_ROW) - TM_NEWCAR_FAR : ~0u; return k < TM_NEWCARS ? &s_cars[k] : nullptr; }
bool tm_newcar_there(uint32_t type) { const TmNewCar* c = tm_newcar(type); return c && c->files; }
void tm_newcar_out(uint32_t k, const char* why) { if (k < TM_NEWCARS && s_cars[k].files) { s_cars[k].files = false; fprintf(stderr, "[newcars] %s taken out: %s\n", s_cars[k].file, why); fflush(stderr); } }

void tm_newcars_install(void)
{
    const char *me = getenv("TM_NEWCAR"), *bots = getenv("TM_NEWCAR_BOTS"); if (me && *me) s_me = me; if (bots && *bots) s_bots = bots;
    find_files(s_me || s_bots);
    if (!s_files.empty()) { s_next = ppu_fs_path_hook; ppu_fs_path_hook = on_path; }
    tm_newcars_menu_start(); tm_newcars_paint_start(); tm_newcars_crew_start(); tm_newcars_sound_start(); tm_newcar_special_start();
    fflush(stderr);
}
/* The renderer knows such a picture by the bytes of the small one in the game's memory: another paint has other bytes and stays as it is. */
void tm_newcars_pictures(unsigned (*add)(const char* dir)) { for (const std::string& d : s_large) fprintf(stderr, "[newcars] %u large pictures in %s\n", add(d.c_str()), d.c_str()); }
void tm_newcars_frame(void)
{
    static bool once; if (!once) { once = true; balance(); tm_newcars_sound_hook();
        for (const TmNewCar& c : s_cars) for (uint32_t i = 0; i < 32; i++) { const size_t f = strlen(c.file); if (i < 16) vm_write8(TM_NC_FILES + 0x10u * c.k + i, i < f ? (uint8_t)c.file[i] : 0);
            size_t l = 0; while (c.name[l]) l++; vm_write8(TM_NC_NAMES + 0x20u * c.k + i, i < l ? (uint8_t)c.name[i] : 0); } }
    /* Car 916 has a real row in the program, 16: "not in the menu of the quick return" (46B460; 18EAF4 sets it at the start) and how many of a room may have him (16 = as many as like). */
    if (tm_newcar_there(916u)) for (const auto& w : { std::pair(0x01220AF0u, 0u), std::pair(0x01609152u, 16u) }) if (vm_read8(w.first) != w.second) vm_write8(w.first, (uint8_t)w.second);
    if (s_me || s_bots) test_note();
    tm_newcar_special_frame();
}

/* ---- a car is made ---- */

/* (manager, number, place) -> 1 when there is a new one. The only place that makes cars. Ours are made as their lender with another file and another row of the tables. */
LIFTED(001DAD9C);
void func_001DAD9C(ppu_context* ctx)
{
    const uint32_t mgr = r(ctx, 3), n = r(ctx, 5) & 0xFFu;
    if (n > 15u) { static int said; if (said++ < 8) { fprintf(stderr, "[newcars] a car for place %u of 0..15: refused\n", n); fflush(stderr); } ctx->gpr[3] = 0; return; }      /* it would be built over other memory */
    tm_fullcars_room();
    const uint32_t want = test_choice(n, r(ctx, 4)), v = vehicle_at(vm_read8(player_at(n) + 0x168u)); const TmNewCar *is = tm_newcar(want), *has = tm_newcar_of(v);
    if (has && vm_read32(v + V_NUMBER) == has->type) vm_write32(v + V_NUMBER, has->lender);      /* 4E9098, 59178 below */
    const uint32_t type = is ? is->lender : want;
    if (v && is != has && type == vm_read32(v + V_NUMBER)) {      /* another car although the number is the same: the old one goes first, as the program does it with two numbers */
        if (vm_read32(v + V_STATE) != 4u) { ctx->gpr[3] = 0; return; }
        Frame f(ctx); f.call(0x001DAC50u, mgr, v); }
    if (is) { balance(); newcar_rows(is->k, is->files); s_making = (int)is->k; }
    ctx->gpr[4] = type; ORIGINAL(001DAD9C); s_making = -1;
    if (is && r(ctx, 3) == 1u) { static int said; if (said++ < 64) { fprintf(stderr, "[newcars] place %u: %s%s\n", n, is->file, is->files ? "" : " in his lender's body"); fflush(stderr); } }
}
void tm_newcars_file(ppu_context* ctx)      /* in there: the name of the archive (r4) and the row (r26 -> vehicle+0x6C) */
{
    if (s_making < 0) return;
    const TmNewCar& c = s_cars[s_making]; ctx->gpr[26] = TM_NEWCAR_FAR + c.k; if (c.files) ctx->gpr[4] = TM_NC_FILES + 0x10u * c.k;
}
/* (base, place, how, flags, number): a computer driver or a person of the story gets a car. The original knows 900..924 only. */
LIFTED(000D91FC);
void func_000D91FC(ppu_context* ctx)
{
    const uint32_t type = r(ctx, 7); if (!tm_newcar(type)) { ORIGINAL(000D91FC); return; }
    const uint32_t n = r(ctx, 4), how = r(ctx, 5), flags = r(ctx, 6), car = r(ctx, 3) + n * 0x9550u, p = player_at(n & 0xFFu);
    { Frame f(ctx); vm_write32(car + 0x951Cu, n); f.call(0x000D445Cu, car, how); f.call(0x000D3774u, car, 0); vm_write32(car + 0x9520u, flags ? flags : 0x47Fu); f.call(0x001DAD9Cu, CARS, type, n); f.call(0x002B82D8u, p, type); }
    ctx->gpr[3] = p;
}
/* The garage of the story (in the match) and the car of a training: both compare the choice with the number in the vehicle. */
LIFTED(004E9098); LIFTED(00059178);
#define COMPARES(X) void func_##X(ppu_context* ctx) { uint32_t v[4] = {}; for (uint32_t i = 0; i < 4; i++) if (const uint32_t p = vm_read32(HERE + 4u * i)) v[i] = vehicle_at(vm_read8(p + 0x169u)); \
    const OwnNumber a(v[0]), b(v[1]), c(v[2]), d(v[3]); ORIGINAL(X); }
COMPARES(004E9098) COMPARES(00059178)

/* ---- in the match ---- */

LIFTED(001CC9A8);
void func_001CC9A8(ppu_context* ctx)      /* the health of a vehicle that starts */
{
    const uint32_t v = r(ctx, 3); ORIGINAL(001CC9A8); const TmNewCar* c = tm_newcar_of(v); if (!c) return;
    const uint32_t row = 4u * (c->lender - 900u) + (c->lender > 909u ? 4u : 0);      /* behind car 909 stands his trailer */
    const float his = (float)vm_read32(((int32_t)vm_read32(0x0156CF24u) > 0 ? 0x00F469B4u : 0x00F46944u) + row);
    for (const uint32_t at : { 0x10u, 0x14u, 0x28u }) if (tm_float(v + at) == his) tm_float(v + at, c->health);      /* a leader has 200, whoever he is */
}
LIFTED(001CA538);
void func_001CA538(ppu_context* ctx)      /* a car is lost: the program counts them by number, for the limits of a room; ours would count for the lender */
{
    const uint32_t v = r(ctx, 3); const TmNewCar* c = tm_newcar_of(v); if (!c) { ORIGINAL(001CA538); return; }
    const uint32_t i = c->lender - 900u, place = vm_read8(v + 0x4F54u) & 15u, mode = vm_read8(MODE), team = mode >= 3u && mode <= 8u ? vm_read32(player_at(place) + 0x50u) & 1u : 0;
    const uint32_t a = 0x0160915Bu + 16u * i + place, b = 0x016092EBu + 2u * i + team; const uint8_t was_a = vm_read8(a), was_b = vm_read8(b);
    ORIGINAL(001CA538); vm_write8(a, was_a); vm_write8(b, was_b);
}
LIFTED(00295EB0);
void func_00295EB0(ppu_context* ctx)      /* (player, name): a computer driver is called like his car */
{
    if (const TmNewCar* c = tm_newcar(vm_read32(r(ctx, 3) + P_WANT))) {
        const uint32_t name = r(ctx, 4); bool car = name - 0x00F38074u < 28u * 16u /* a guest is told the car as a row of this table (0x04), so ours lie in it (916) or behind its 25 */; for (uint32_t i = 0; i < 25 && !car; i++) car = name == vm_read32(0x00F48194u + 4u * i);
        if (car) ctx->gpr[4] = TM_NC_NAMES + 0x20u * c->k; }
    ORIGINAL(00295EB0);
}
LIFTED(000C71B0);
void func_000C71B0(ppu_context* ctx) { const uint32_t at = r(ctx, 3); const OwnNumber n(tm_float(at + 0x5Cu) > 0 ? vm_read32(at + 0x58u) : 0); ORIGINAL(000C71B0); }      /* the picture beside "killed by": our own row of the table (tm_newcars_menu.cpp) */
LIFTED(001E5680);
void func_001E5680(ppu_context* ctx)      /* "killed by": a computer driver's name comes from a table of 25 */
{
    const TmNewCar* c = tm_newcar_of(vm_read32(r(ctx, 3) + 0x3CCu)); if (!c) { ORIGINAL(001E5680); return; }
    const uint32_t at = 0x00F48194u + 4u * (c->lender - 900u), was = vm_read32(at); vm_write32(at, TM_NC_NAMES + 0x20u * c->k); ORIGINAL(001E5680); vm_write32(at, was);
}
LIFTED(001AD978);
void func_001AD978(ppu_context* ctx)      /* (statistics, hit, who): the trophy for kills of every car. The lender's count stands at its end for this one */
{
    const uint32_t v = vm_read32(r(ctx, 4) + 8u); const TmNewCar* c = v && vm_read16(v + 4u) == 2u ? tm_newcar_of(v) : nullptr; if (!c) { ORIGINAL(001AD978); return; }
    const Lent full(r(ctx, 3) + 0x23u + c->lender - 900u, 1, 0x32); ORIGINAL(001AD978);
}
void tm_newcars_seconds(ppu_context* ctx) { if (tm_newcar_of(r(ctx, 31))) ctx->gpr[4] = 0x10; }      /* seconds driven by car: place 16 is nobody */
/* His name at the HUD. Each place holds the vehicle somewhere else. */
void tm_newcars_name_149FB4(ppu_context* ctx) { name_of(ctx, vm_read32(r(ctx, 31) + 0x4C0u)); }
void tm_newcars_name_14A078(ppu_context* ctx) { name_of(ctx, vm_read32(r(ctx, 31) + 0x4C0u)); }
void tm_newcars_name_15323C(ppu_context* ctx) { name_of(ctx, r(ctx, 26)); }
void tm_newcars_name_153BC0(ppu_context* ctx) { name_of(ctx, vehicle_at(vm_read8(r(ctx, 29) + 0x169u))); }
void tm_newcars_name_172AC4(ppu_context* ctx) { name_of(ctx, r(ctx, 30)); }
void tm_newcars_name_476D18(ppu_context* ctx) { name_of(ctx, r(ctx, 27)); }

/* ---- computer drivers of an offline match ---- */

LIFTED(00154F98);
void func_00154F98(ppu_context* ctx)      /* the next opponent, a number out of 15. 1550B4 takes the answer as a start to count from: it has its own place */
{
    const bool next = (uint32_t)ctx->lr - 0x001560F4u < 0x3A8u; ORIGINAL(00154F98); if (next) if (const uint32_t t = draw(15)) ctx->gpr[3] = t;
}
/* 1550B4 counts on from the first opponent's number, so nobody comes twice. After one of ours it would start again with 901: the number that gave way to him is taken up again, and a car that is taken is passed over. */
void tm_newcars_opponent(ppu_context* ctx)
{
    static constexpr uint32_t THEIRS[] = { 901, 902, 904, 905, 908, 910, 912, 913, 914, 915, 917, 918, 919, 921 }; constexpr uint32_t N = sizeof THEIRS / sizeof *THEIRS;
    static uint32_t waits; const uint32_t game = r(ctx, 26) == 901u && waits ? waits : r(ctx, 26); uint32_t t = draw(N), i = 0; waits = t ? game : 0;
    if (!t) { t = game; while (i < N && THEIRS[i] != t) i++; if (i < N) for (uint32_t n = 0; n < N && taken(t); n++) t = THEIRS[++i % N]; }
    ctx->gpr[7] = ctx->gpr[26] = t;
}

/* ---- may this car be chosen? ---- */

LIFTED(002B30FC); LIFTED(002AA680); LIFTED(00182A08);
void func_002B30FC(ppu_context* ctx) { if (tm_newcar(r(ctx, 4))) ctx->gpr[3] = 0; else ORIGINAL(002B30FC); }                             /* (., number): is he limited in this room? no */
void func_002AA680(ppu_context* ctx) { if (tm_newcar(900u + r(ctx, 5))) ctx->gpr[3] = 1; else ORIGINAL(002AA680); }                     /* (., place, number - 900, side): are there any left? always */
bool tm_newcars_not_here = false;
void func_00182A08(ppu_context* ctx) { if (const TmNewCar* c = tm_newcar(r(ctx, 3))) ctx->gpr[3] = c->files && !tm_newcars_not_here ? 0 : 1; else ORIGINAL(00182A08); }      /* (number, .): is he locked? without his files he is, and in no menu */
void tm_newcars_team(ppu_context* ctx) { if (const TmNewCar* c = tm_newcar(vm_read32(r(ctx, 30) + P_WANT))) ctx->gpr[4] = c->type - 900u; }      /* sides are changed: ours stays; the original takes Death Warrant for a car it does not find */

/* "May this car stay?" of the game room (page, forced, row, pad) and of the page after a death (page, forced, row). For rows 25..27 they read the limits of other cars; row 16 has its own (tm_newcars_frame). A car they shall set themselves (forced)
 * goes by those limits, too: we set it, and they only look. Row 16 is one the game offers nobody: the count at their start (2B211C) notes "none left" for it each time, and the page they were asked by reads that next
 * (4534CC, 4BEE88) and then takes no choice: it is there again when they are through. */
LIFTED(004448C8); LIFTED(004BDBE4);
static void row_16_left(void) { if (tm_newcar_there(916u)) for (const uint32_t side : { 0x01609130u, 0x01609131u }) vm_write8(side, 1); }
void func_004448C8(ppu_context* ctx)
{
    const uint32_t page = r(ctx, 3), i = r(ctx, 5); const Lent left(0x0160915Bu, 3, 0x10), used(0x0160934Fu, 6, 0);
    if ((r(ctx, 4) & 0xFFu) && i < 28u && tm_newcar_there(900u + i) && vm_read32(HERE_N) <= 1u) {
        { Frame f(ctx); f.call(0x005F1DB8u, vm_read32(page + 0x810u), i); vm_write32(page + 0x1EE8u, i); f.call(0x004444ACu, page, i, ~0u); }
        if (const uint32_t p = vm_read32(HERE); p && vm_read32(p + P_WANT) == 900u + i) ctx->gpr[4] = 0; }
    ORIGINAL(004448C8); row_16_left();
}
void func_004BDBE4(ppu_context* ctx)
{
    const uint32_t page = r(ctx, 3), i = r(ctx, 5); const Lent left(0x0160915Bu, 3, 0x10), used(0x0160934Fu, 6, 0);
    if ((r(ctx, 4) & 0xFFu) && i < 28u && tm_newcar_there(900u + i)) {
        uint32_t here; { Frame f(ctx); here = f.call(vm_read32(vm_read32(vm_read32(page) + 0x60u)), page); f.call(0x005F1DB8u, vm_read32(page + 0x100u), i); f.call(0x004BD8B8u, page, i); }
        if (const uint32_t p = here < 4u ? vm_read32(HERE + 4u * here) : 0; p && vm_read32(p + P_WANT) == 900u + i) ctx->gpr[4] = 0; }
    ORIGINAL(004BDBE4); row_16_left();
}

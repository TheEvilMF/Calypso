// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The added cars (tm_newcars_list.h): who they are, and their files (the idea stands in tm_newcars.h). BCUS98106 1.06.
 *
 * Files: <Calypso>\newcars\<car>\<path under USRDIR>, made by the setup from our part and the player's own disc. newcars.stamp, written last, holds the number of the set and every file with its
 * length. Only a whole set of this program's own number is used: a file that is missing or cut short means loading for ever, one that is too large overwrites the next car, one of another set has
 * other hit boxes than on the other players' PCs. A car without files is in no menu here; driven by somebody else he wears his lender's body.
 * Tests: TM_NEWCAR_BOTS=<letters> the computer drivers' cars by place: 0 .. 9 ours by their place in the list, A..Z the next ones (stand-ins, too), a..y the game's 900..924, - as drawn. TM_NEWCAR=<letter> the player at
 * this PC, whatever was chosen; + car 960, a number we do not know. Both: @<file> = the letters stand in there and are read each time somebody gets a car.
 * TM_CAR_STANDINS=<row>,<row>.. (28,32,50,100,127): under these rows stand copies of our cars, in turn, called TEST <row>, with the lender's model in the menus: high rows tried without files. <row>:<n> = a copy of the
 * n-th of the list. A row that one of ours has gets the copy in his place. Never shipped on.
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
#include "tm_eighteen.h"
#include "tm_newcars.h"
#include "tm_carsize.h"
#include "tm_aura.h"
#include "tm_fullcars.h"
#include "tm_test_env.h"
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
constexpr uint32_t CARS = 0x012BB0F0u /* the vehicle of each place */, PLAYERS = 0x01695380u, HERE = 0x01695300u /* the players at this PC, 4 pointers */, HERE_N = 0x01220A94u, MODE = 0x016519D5u;
constexpr uint32_t V_NUMBER = 0x68u, V_ROW = 0x6Cu, V_STATE = 0x8Cu /* 4: its files are in */, P_WANT = 0x124u /* the car he chose */, P_HAS = 0x138u /* the one that was made */;

/* ---- the list ---- */
constexpr TmNewCarRows NO_ROWS = [] { constexpr float O = __builtin_nanf(""); TmNewCarRows r = { O, O, O, -1, O, O, {}, {}, {}, {}, {} }; for (float& f : r.explosion) f = O; for (float& f : r.handling) f = O; for (float& f : r.wheels) f = O; for (float& f : r.feelers) f = O; for (float& f : r.camera) f = O; return r; }();      /* everything is the lender's */
constexpr uint32_t OWN_ROWS = sizeof newcar_numbers::ROWS / sizeof *newcar_numbers::ROWS; static_assert(OWN_ROWS <= TM_NEWCARS, "more rows than cars");
constexpr const TmNewCarRows& rows_of(uint32_t like) { return like < OWN_ROWS ? newcar_numbers::ROWS[like] : NO_ROWS; }
TmNewCarRows s_rows[TM_NEWCARS];      /* the same, changed by a mod: balance() */
constexpr TmNewCarEntry UNKNOWN = { .number = 0, .show = 0, .lender = 910, .file = "", .pre = "", .name = u"New Car", .balance = "", .balance_small = "" };      /* a number that is not in the list: the lender must be the same on every PC */
TmNewCar s_cars[TM_NEWCARS_MOST]; uint8_t s_k_of[TM_ROWS]; char16_t s_test_names[TM_ROWS][10];
void put_car(uint32_t k, uint32_t number, const TmNewCarEntry& e, uint32_t like)
{
    const TmNewCarRows& r = rows_of(like); s_cars[k] = { number, k, e.lender, &e, like, e.file, e.pre, 2, tm_is_number(r.size) ? r.size : 1.f, r.health, r.recharge, e.name, false, 0, 0, false }; s_k_of[number - 900u] = (uint8_t)k;
}
bool s_all;      /* TM_NEWCARS_ALL=1, only in our own builds: cars that are not finished are in the list, too */
uint32_t make_list()
{
    if (const char* a = tm_test_env("TM_NEWCARS_ALL"); a && *a && *a != '0') s_all = true, fprintf(stderr, "[newcars] a test: cars that are not finished are in the list\n");
    memset(s_k_of, 0xFF, sizeof s_k_of); uint32_t n = 0; for (uint32_t i = 0; i < TM_NEWCARS; i++) { s_rows[i] = rows_of(i); if (k_newcar_list[i].out && !s_all) continue; put_car(n++, k_newcar_list[i].number, k_newcar_list[i], i); }
    if (const char* s = getenv("TM_CAR_STANDINS")) for (uint32_t turn = 0; *s;) {
        char* e; const unsigned long row = strtoul(s, &e, 10); if (e == s) break; unsigned long like = turn++ % (TM_NEWCARS < 5u ? TM_NEWCARS : 5u); if (*e == ':') like = strtoul(e + 1, &e, 10); s = *e == ',' ? e + 1 : e;
        if (row < 25u || row >= TM_ROWS || like >= TM_NEWCARS) { fprintf(stderr, "[newcars] no stand-in under row %lu: rows 25..127, cars 0..%u\n", row, TM_NEWCARS - 1u); continue; }
        const uint32_t k = s_k_of[row] != 0xFFu ? s_k_of[row] : n++; put_car(k, 900u + (uint32_t)row, k_newcar_list[like], (uint32_t)like); s_cars[k].test = true;
        char t[10]; snprintf(t, sizeof t, "Test %lu", row); for (uint32_t i = 0; i < sizeof t; i++) s_test_names[row][i] = (char16_t)t[i]; s_cars[k].name = s_test_names[row];
        fprintf(stderr, "[newcars] a stand-in for tests: car %lu is a copy of %s\n", 900u + row, k_newcar_list[like].file); }
    uint32_t more = n; for (uint32_t row = 25; row < TM_ROWS; row++) if (s_k_of[row] == 0xFFu && more < TM_NEWCARS_MOST) put_car(more++, 900u + row, UNKNOWN, ~0u);
    return n;
}
}   // namespace
uint32_t tm_newcars_n = make_list();
uint32_t tm_newcar_k(uint32_t type) { const uint32_t k = type - 900u < TM_ROWS ? s_k_of[type - 900u] : 0xFFu; return k == 0xFFu ? ~0u : k; }
uint32_t tm_newcar_type(uint32_t k) { return k < TM_NEWCARS_MOST && s_cars[k].entry ? s_cars[k].type : 0; }
uint32_t tm_newcar_rows_end(void) { static const uint32_t end = [] { uint32_t e = 28u; for (uint32_t k = 0; k < tm_newcars_n; k++) e = std::max(e, s_cars[k].type - 900u + 1u); return e; }(); return end; }
const TmNewCarRows& tm_newcar_rows(uint32_t k) { return k < TM_NEWCARS_MOST && s_cars[k].like < OWN_ROWS ? s_rows[s_cars[k].like] : NO_ROWS; }

/* All 17 tables of the program that are read by vehicle+0x6C: the lender's row, then the own numbers. Called each time a car is made (1DAD9C, right after +0x6C is set), not at the start of the
 * program: a server's or a mod's numbers go into the game's own rows and are ours from then on, too. Each word is stored once and only when it is a new one, so a car of the same kind that is
 * driving at that moment never sees half a row.
 * files = false: a PC without this car's files. He drives, rams and explodes like himself there, too; only what belongs to the body is the lender's, whose body he wears: height, springs, wheels,
 * corners, views. */
static void newcar_rows(const TmNewCar& c)
{
    const bool files = c.files; char name[16] = {}; for (uint32_t i = 0; i < 15u && c.name[i]; i++) name[i] = (char)c.name[i];
    static constexpr struct { uint32_t base, size; } TAB[17] = { {0x00F37FB0u, 0x8u}, {0x00F38074u, 0x10u}, {0x00F382B8u, 0xC0u}, {0x00F3AE08u, 0x40u}, {0x00F3B410u, 0x90u}, {0x00F3C788u, 0x4u}, {0x00F3C960u, 0x40u}, {0x00F46A40u, 0x10u}, {0x00F473C4u, 0x4u}, {0x00F4748Cu, 0x4u}, {0x00F474F0u, 0x28u}, {0x00F478D8u, 0x4u}, {0x00F4793Cu, 0x4u}, {0x00F479A0u, 0x4u}, {0x00F47DF0u, 0x20u}, {0x00F5379Cu, 0x10u}, {0x00F53920u, 0x4u} };
    const TmNewCarRows& r = tm_newcar_rows(c.k);
    for (const auto& t : TAB) {
        const float* own = nullptr; uint32_t body = 0;                       /* body: these words only with the car's own files (one bit each) */
        switch (t.base) {
        case 0x00F382B8u: own = files ? r.camera : nullptr; break;
        case 0x00F3AE08u: own = r.handling; body = 1u << 11 | 1u << 12; break;
        case 0x00F3B410u: own = files ? r.wheels : nullptr; break;
        case 0x00F3C960u: own = files ? r.feelers : nullptr; break;
        case 0x00F4793Cu: own = &r.turbo_use; break;
        case 0x00F479A0u: own = &r.hack_time; break;
        case 0x00F47DF0u: own = r.explosion; break;
        }
        const auto ours = [&](uint32_t i, uint32_t& w) { uint32_t o; __builtin_memcpy(&o, &own[i], 4); if ((o & 0x7FFFFFFFu) <= 0x7F800000u) w = o; };      /* O is told by its bits, whatever the compiler thinks of NaN */
        const uint32_t from = t.base + t.size * (c.lender - 900u), to = t.base + t.size * tm_newcar_far(c.k);      /* wraps: that is the trick */
        for (uint32_t i = 0; i < t.size / 4u; i++) {
            uint32_t w = vm_read32(from + 4u * i);
            if (t.base == 0x00F38074u) w = (uint32_t)(uint8_t)name[4 * i] << 24 | (uint32_t)(uint8_t)name[4 * i + 1] << 16 | (uint32_t)(uint8_t)name[4 * i + 2] << 8 | (uint8_t)name[4 * i + 3];
            else if (t.base == 0x00F473C4u && r.ram_size >= 0) w = (uint32_t)r.ram_size;
            else if (own && (files || !(i < 32u && body >> i & 1u))) ours(i, w);
            if (vm_read32(to + 4u * i) != w) vm_write32(to + 4u * i, w);
        }
    }
}

namespace {
/* A mod's balance.csv changes ours by names like the game's own: CRAZY8_INITIAL_HEALTH, crazy8 - SpecialRegenTime, .. - HackTime, .. - RamSize. Online the program's numbers count, for everybody. */
void balance()
{
    if (tm_newcar_balance) for (uint32_t i = 0; i < OWN_ROWS; i++) {
        const TmNewCarEntry& e = k_newcar_list[i]; const TmNewCarRows& own = rows_of(i); TmNewCarRows& now = s_rows[i];
        const auto of = [&](int how, const char* what, float v, bool whole) { return !tm_is_number(v) ? v : tm_newcar_balance((std::string(how ? e.balance_small : e.balance) + what).c_str(), v, whole); };
        now.health = of(0, "_INITIAL_HEALTH", own.health, true); if (now.health < 1.f) now.health = 1.f; now.recharge = of(1, " - SpecialRegenTime", own.recharge, false);
        now.hack_time = of(1, " - HackTime", own.hack_time, false); now.ram_size = own.ram_size < 0 ? -1 : std::clamp((int)of(1, " - RamSize", (float)own.ram_size, true), 0, 5); }
    for (uint32_t k = 0; k < tm_newcars_n; k++) { const TmNewCarRows& r = tm_newcar_rows(k); s_cars[k].health = r.health; s_cars[k].recharge = r.recharge; }
}

uint32_t player_at(uint32_t n) { return PLAYERS + 0x200u * n; }
uint32_t vehicle_at(uint32_t place) { return place < TM_DRIVERS ? vm_read32(CARS + 4u * place) : 0; }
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
        Got& g = got[k]; const std::string p = key_of(path), name = std::string(k_newcar_list[k].file) + ".psarc"; const auto fits = [&](uint64_t a, uint64_t b) { if (rest > a || large > b) g.why = p + " is too large"; };
        if (p == "cars/" + name) g.near_ = true, fits(3300000, 7339000); else if (p == "rcars/" + name) g.far_ = true, fits(1110000, 2620000); else if (p == "ui/" + name) g.ui[0] = rest, g.ui[1] = large;
        const std::string host = text_of(dir / k_newcar_list[k].file / path); if (host.empty()) g.why = "the folder's name has letters the game cannot open"; g.files.emplace_back(p, host); };
    std::error_code ec; std::string stamp; { std::ifstream f(dir / "newcars.stamp", std::ios::binary); if (f) { stamp.assign(std::istreambuf_iterator<char>(f), {}); } }
    if (stamp.empty() && test) {
        fprintf(stderr, "[newcars] %s: no stamp, taken for a test\n", text_of(dir).c_str());
        for (uint32_t k = 0; k < TM_NEWCARS; k++)
            for (fs::recursive_directory_iterator it(dir / k_newcar_list[k].file, ec), end; !ec && it != end; it.increment(ec)) if (it->is_regular_file(ec)) {
                uint64_t a = 0, b = 0; if (it->path().extension() == ".psarc" && !archive_use(it->path(), a, b)) got[k].why = "an archive is not whole";
                take(k, text_of(it->path().lexically_relative(dir / k_newcar_list[k].file)).c_str(), a, b); }
    } else {
        int form = 0, lines = 0, end = -1; unsigned set = 0; const char* p = stamp.c_str(); bool good = sscanf(p, "CALYPSO NEW CARS %d %X", &form, &set) == 2 && form == 1;
        while (good && end < 0 && (p = strchr(p, '\n')) != nullptr && *++p) {
            char car[16], path[96]; unsigned len, rest, large; if (sscanf(p, "END %d", &end) == 1) break;
            if (sscanf(p, "%15s %u %u %u %95s", car, &len, &rest, &large, path) != 5 || strstr(path, "..") || strchr(path, ':')) { good = false; break; }
            lines++; for (uint32_t k = 0; k < TM_NEWCARS; k++) if (!strcmp(car, k_newcar_list[k].file)) {
                const uintmax_t n = fs::file_size(dir / car / path, ec); if (ec) got[k].why = std::string(path) + " is missing"; else if (n != len) got[k].why = std::string(path) + " has " + std::to_string(n) + " bytes, not " + std::to_string(len);
                take(k, path, rest, large); } }
        if (!good || end != lines || set != TM_NEWCARS_SET) { fprintf(stderr, "[newcars] left out: %s (set %08X, this program's %08X)\n", good && end == lines ? "the files belong to another version" : "the list of the files is not whole", set, (unsigned)TM_NEWCARS_SET); return; } }
    for (uint32_t i = 0; i < TM_NEWCARS; i++) {
        Got& g = got[i]; const TmNewCarEntry& e = k_newcar_list[i]; if (g.files.empty() || (e.out && !s_all)) continue;
        if (g.why.empty() && !(g.near_ && g.far_)) g.why = "a model is missing";
        if (!g.why.empty()) { fprintf(stderr, "[newcars] %s left out: %s\n", e.file, g.why.c_str()); continue; }
        for (uint32_t k = 0; k < tm_newcars_n; k++) if (TmNewCar& c = s_cars[k]; c.like == i) {
            c.files = true; if (!g.ui[0]) continue;
            if (g.ui[0] > TM_NEWCAR_UI_MAIN || g.ui[1] > TM_NEWCAR_UI_VIDEO) { fprintf(stderr, "[newcars] %s: his model for the menus is too large (%llu + %llu bytes, %u + %u are allowed): his place stays empty\n", e.file, (unsigned long long)g.ui[0], (unsigned long long)g.ui[1], TM_NEWCAR_UI_MAIN, TM_NEWCAR_UI_VIDEO); continue; }
            c.ui_main = (uint32_t)g.ui[0]; c.ui_video = (uint32_t)g.ui[1]; }
        bool large = false; for (auto& f : g.files) if (!f.first.compare(0, 3, "hd/")) large = true; else s_files.emplace(std::move(f.first), std::move(f.second));
        if (large) s_large.push_back(text_of(dir / e.file / "hd"));
        fprintf(stderr, "[newcars] %s: %zu files\n", e.file, g.files.size()); }
}

}   // namespace
const char* tm_newcars_why(void)      /* for the vehicle page: why some of ours, or all, are not in it; nullptr: all are there */
{
    static std::string text; text.clear(); uint32_t all = 0, here = 0; std::string names;
    for (uint32_t k = 0; k < tm_newcars_n; k++) { const TmNewCar& c = s_cars[k]; if (!c.entry || c.entry->out) continue; all++; if (c.files) { here++; continue; } char name[32] = {}; for (uint32_t i = 0; i < 31u && c.name[i]; i++) name[i] = (char)c.name[i]; names += (names.empty() ? "" : ", ") + std::string(name); }
    if (here == all) return nullptr;
    text = here ? "These added vehicles are missing, their files are not whole:\n" + names + "." : std::string("The added vehicles are missing, their files were not found or belong to another version.");
    text += "\n\nClose Calypso and start the newest Calypso-Setup.exe once more: it puts them back. Your saves, designs and music stay."; return text.c_str();
}
bool tm_newcar_file(const std::string& key) { return s_files.count(key) != 0; }      /* the list is made once at the start */
fs::path tm_newcars_folder(void) { return folder(false); }      /* tm_files.cpp */
namespace {
/* ---- tests: other cars than the chosen ones ---- */
const char *s_me, *s_bots; struct { uint32_t was, now; } s_put[TM_DRIVERS];
/* the letter for place i of a line of letters; @<file>: of what stands in the file at this moment (only letters count, so any editor will do) */
char test_letter(const char* s, uint32_t i)
{
    char t[64], *e = t;
    if (*s == '@') {
        if (FILE* f = fopen(s + 1, "rb")) { for (int c; e < t + sizeof t - 1 && (c = fgetc(f)) != EOF; ) if (c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'y') || c == '+') *e++ = (char)c; fclose(f); }
        *e = 0; s = t;
    }
    return *s ? s[i % strlen(s)] : '-';
}
uint32_t test_choice(uint32_t n, uint32_t want)
{
    if (!s_me && !s_bots) return want;
    bool here = false; for (uint32_t i = 0; i < 4; i++) here |= vm_read32(HERE + 4u * i) == player_at(n);
    const char c = here ? s_me ? test_letter(s_me, 0) : '-' : s_bots ? test_letter(s_bots, n) : '-';
    const uint32_t k = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'A' && c <= 'Z' ? 10u + (uint32_t)(c - 'A') : ~0u, t = k < tm_newcars_n ? tm_newcar_type(k) : c == '+' ? 960u : c >= 'a' && c <= 'y' ? 900u + (uint32_t)(c - 'a') : want;
    if (t != want) s_put[n] = { want, t };
    return t;
}
void test_note()      /* the caller of 1DAD9C has written the number it asked for: put right before anybody looks */
{
    for (uint32_t n = 0; n < TM_DRIVERS; n++) if (const uint32_t p = player_at(n); s_put[n].now && vm_read32(p + P_WANT) == s_put[n].was && vm_read32(p + P_HAS) == s_put[n].was) { vm_write32(p + P_WANT, s_put[n].now); vm_write32(p + P_HAS, s_put[n].now); s_put[n].now = 0; }
}

bool taken(uint32_t type) { for (uint32_t p = PLAYERS; p < player_at(TM_DRIVERS); p += 0x200u) if (vm_read32(p + 0x170u) && vm_read32(p + P_WANT) == type) return true; return false; }      /* somebody in the match has this car */
/* One of ours for a computer driver, as often as each of the game's own; 0: the game's draw stays. */
uint32_t draw(uint32_t games)
{
    static uint32_t x = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() | 1u; uint32_t mine[TM_NEWCARS_MOST], n = 0;
    for (uint32_t k = 0; k < tm_newcars_n; k++) if (const TmNewCar& c = s_cars[k]; tm_newcar_may(c.type) && !taken(c.type)) mine[n++] = c.type;
    if (!n) return 0;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5; const uint32_t i = x % (games + n); return i < n ? mine[i] : 0;
}

int s_making = -1;      /* the one of ours that 1DAD9C makes right now */
void name_of(ppu_context* ctx, uint32_t vehicle) { if (const TmNewCar* c = tm_newcar_of(vehicle)) ctx->gpr[4] = c->type + 100u; }      /* text "notrans" 1025.., 1016 */
}   // namespace

const TmNewCar* tm_newcar(uint32_t type) { const uint32_t k = tm_newcar_k(type); return k < TM_NEWCARS_MOST ? &s_cars[k] : nullptr; }
const TmNewCar* tm_newcar_of(uint32_t v) { const uint32_t at = v ? vm_read32(v + V_ROW) - TM_NEWCAR_FAR : ~0u, k = at >> 3; return k < TM_NEWCARS_MOST && !(at & 7u) && s_cars[k].entry ? &s_cars[k] : nullptr; }
bool tm_newcar_there(uint32_t type) { const TmNewCar* c = tm_newcar(type); return c && c->files; }
bool tm_newcar_may(uint32_t type) { const TmNewCar* c = tm_newcar(type); return c && (c->files || (s_all && c->entry->out)); }

void tm_newcars_install(void)
{
    const char *me = tm_test_env("TM_NEWCAR"), *bots = tm_test_env("TM_NEWCAR_BOTS"); if (me && *me) s_me = me; if (bots && *bots) s_bots = bots;
    find_files(s_me || s_bots);
    if (!s_files.empty()) { s_next = ppu_fs_path_hook; ppu_fs_path_hook = on_path; }
    tm_newcars_menu_start(); tm_newcars_paint_start(); tm_newcars_crew_start(); tm_newcars_sound_start(); tm_newcar_special_start();
    fflush(stderr);
}
/* The renderer knows such a picture by the bytes of the small one in the game's memory: another paint has other bytes and stays as it is. */
void tm_newcars_pictures(unsigned (*add)(const char* dir)) { for (const std::string& d : s_large) fprintf(stderr, "[newcars] %u large pictures in %s\n", add(d.c_str()), d.c_str()); }
static void room_rules();
void tm_newcars_frame(void)
{
    room_rules();
    static bool once; if (!once) { once = true; balance(); tm_newcars_sound_hook();
        for (const TmNewCar& c : s_cars) if (c.entry) for (uint32_t i = 0; i < 32; i++) { const size_t f = strlen(c.file); if (i < 16) vm_write8(TM_NC_FILES + 0x10u * c.k + i, i < f ? (uint8_t)c.file[i] : 0);
            size_t l = 0; while (c.name[l]) l++; vm_write8(TM_NC_NAMES + 0x20u * c.k + i, i < l ? (uint8_t)c.name[i] : 0); } }
    /* Cars 916 and 906 have real rows in the program, 16 and 6: "not in the menu of the quick return" (46B460; 18EAF4 sets it at the start). */
    for (uint32_t row = 0; row < 25u; row++) if (tm_newcar_there(900u + row) && vm_read8(0x01220AE0u + row)) vm_write8(0x01220AE0u + row, 0);
    if (s_me || s_bots) test_note();
    tm_newcar_special_frame();
    tm_aura_frame();      /* tm_aura.cpp: the aura of a tournament's winner */
}

/* ---- a car is made ---- */

/* (manager, number, place) -> 1 when there is a new one. The only place that makes cars. Ours are made as their lender with another file and another row of the tables. */
LIFTED(001DAD9C);
void func_001DAD9C(ppu_context* ctx)
{
    const uint32_t mgr = r(ctx, 3), n = r(ctx, 5) & 0xFFu;
    if (n >= TM_DRIVERS) { static int said; if (said++ < 8) { fprintf(stderr, "[newcars] a car for place %u of 0..%u: refused\n", n, TM_DRIVERS - 1); fflush(stderr); } ctx->gpr[3] = 0; return; }      /* it would be built over other memory */
    tm_carsize_rows(); tm_fullcars_room();
    const uint32_t want = test_choice(n, r(ctx, 4)), v = vehicle_at(vm_read8(player_at(n) + 0x168u)); const TmNewCar *is = tm_newcar(want), *has = tm_newcar_of(v);
    if (has && vm_read32(v + V_NUMBER) == has->type) vm_write32(v + V_NUMBER, has->lender);      /* 4E9098, 59178 below */
    const uint32_t type = is ? is->lender : want;
    if (v && is != has && type == vm_read32(v + V_NUMBER)) {      /* another car although the number is the same: the old one goes first, as the program does it with two numbers */
        if (vm_read32(v + V_STATE) != 4u) { ctx->gpr[3] = 0; return; }
        Frame f(ctx); f.call(0x001DAC50u, mgr, v); }
    if (is) { balance(); newcar_rows(*is); s_making = (int)is->k; }
    ctx->gpr[4] = type; ORIGINAL(001DAD9C); s_making = -1;
    if (is && r(ctx, 3) == 1u) { static int said; if (said++ < 64) { fprintf(stderr, "[newcars] place %u: %s%s\n", n, is->file, is->files ? "" : " in his lender's body"); fflush(stderr); } }
}
void tm_newcars_file(ppu_context* ctx)      /* in there: the name of the archive (r4) and the row (r26 -> vehicle+0x6C) */
{
    if (s_making < 0) return;
    const TmNewCar& c = s_cars[s_making]; ctx->gpr[26] = tm_newcar_far(c.k); if (c.files) ctx->gpr[4] = TM_NC_FILES + 0x10u * c.k;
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
    for (const uint32_t at : { 0x10u, 0x14u, 0x28u }) if (tm_float(v + at) == his && tm_is_number(c->health)) tm_float(v + at, c->health);      /* a leader has 200, whoever he is */
}
LIFTED(001CA538);
void func_001CA538(ppu_context* ctx)      /* a car is lost: the program counts them by number, for the limits of a room; ours would count for the lender */
{
    const uint32_t v = r(ctx, 3); const TmNewCar* c = tm_newcar_of(v); if (!c) { ORIGINAL(001CA538); return; }
    const uint32_t i = c->lender - 900u, place = vm_read8(v + 0x4F54u) & (TM_TAKEN_ROW - 1u), mode = vm_read8(MODE), team = mode >= 3u && mode <= 8u ? vm_read32(player_at(place) + 0x50u) & 1u : 0;
    const uint32_t a = TM_AT_TAKEN + TM_TAKEN_ROW * i + place, b = 0x016092EBu + 2u * i + team; const uint8_t was_a = vm_read8(a), was_b = vm_read8(b);
    ORIGINAL(001CA538); vm_write8(a, was_a); vm_write8(b, was_b);
}
LIFTED(00295EB0); void tm_name_check(ppu_context* ctx);      /* tm_name.cpp */
void func_00295EB0(ppu_context* ctx)      /* (player, name): a computer driver is called like his car. Three places ask for that, each with a table of its own that ends behind the game's cars: a guest's 0x04 (272688: F38074 + 16 x five bits), 2C3C60 (F47320 + 4 x number) and 2C766C (F48194 + 4 x row) */
{
    tm_name_check(ctx);
    if (const TmNewCar* c = tm_newcar(vm_read32(r(ctx, 3) + P_WANT))) {
        const uint32_t name = r(ctx, 4), from = (uint32_t)ctx->lr; bool car = from - 0x00272688u < 0x1520u || from - 0x002C3C60u < 0x254u || name - 0x00F38074u < 32u * 16u; for (uint32_t i = 0; i < 25 && !car; i++) car = name == vm_read32(0x00F48194u + 4u * i);
        const uint32_t row = (name - 0x00F38074u) / 16u; if (from == 0x0005D988u && row < 32u && row != c->type - 900u && row != c->lender - 900u) { const uint32_t n = (r(ctx, 3) - PLAYERS) / 0x200u, v = n < TM_DRIVERS ? vm_read32(CARS + 4u * n) : 0; car = v && vm_read16(v + 4u) == 2u && tm_newcar_of(v) == c; }      /* an opponent of the story, named by his vehicle's row: the choice is still that of a computer driver of the last match (the Health Semi was called Mr. Slam). With 16 in a room the Semi shares the last one's record: while that one drives his car he keeps his name */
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
void func_00182A08(ppu_context* ctx) { if (const TmNewCar* c = tm_newcar(r(ctx, 3))) ctx->gpr[3] = tm_newcar_may(c->type) && !tm_newcars_not_here ? 0 : 1; else ORIGINAL(00182A08); }      /* (number, .): is he locked? without his files he is, and in no menu */
void tm_newcars_team(ppu_context* ctx) { if (const TmNewCar* c = tm_newcar(vm_read32(r(ctx, 30) + P_WANT))) ctx->gpr[4] = c->type - 900u; }      /* sides are changed: ours stays; the original takes Death Warrant for a car it does not find */

/* The rules of a room by row: how many are left on each side, how many may have one, how many have one. The program counts for its own 25 rows; its pages read ours, 128 long, which are filled here right before each of the five readers
 * starts: whoever has written the program's in between, nothing is missed. Of ours there are always some left; of a row without a car there never are. */
LIFTED(004448C8); LIFTED(004BDBE4);
static void room_rules()
{
    for (uint32_t i = 0; i < 50u; i++) { vm_write8(TM_ROW_FREE + i, vm_read8(0x01609110u + i)); vm_write8(TM_ROW_USED + i, vm_read8(0x0160931Du + i)); if (i < 25u) vm_write8(TM_ROW_MOST + i, vm_read8(0x01609142u + i)); }
    const auto set = [](uint32_t row, bool there) { for (uint32_t side = 0; side < 2u; side++) vm_write8(TM_ROW_FREE + 2u * row + side, there), vm_write8(TM_ROW_USED + 2u * row + side, 0); vm_write8(TM_ROW_MOST + row, there ? 16 : 0); };
    for (uint32_t k = 0; k < TM_NEWCARS_MOST; k++) if (const uint32_t type = tm_newcar_type(k)) set(type - 900u, tm_newcar_may(type));
}
LIFTED(002B211C);
void func_002B211C(ppu_context* ctx) { ORIGINAL(002B211C); room_rules(); }      /* makes them anew; three of the pages call it first and read behind it. The others see what a frame began with */
/* "May this car stay?" of the game room (page, forced, row, pad) and of the page after a death (page, forced, row). A car they shall set themselves (forced) goes by those limits, too: we set it, and they only look. */
void func_004448C8(ppu_context* ctx)
{
    const uint32_t page = r(ctx, 3), i = r(ctx, 5);
    if ((r(ctx, 4) & 0xFFu) && i < TM_ROWS && tm_newcar_may(900u + i) && vm_read32(HERE_N) <= 1u) {
        { Frame f(ctx); f.call(0x005F1DB8u, vm_read32(page + 0x810u), i); vm_write32(page + 0x1EE8u, i); f.call(0x004444ACu, page, i, ~0u); }
        if (const uint32_t p = vm_read32(HERE); p && vm_read32(p + P_WANT) == 900u + i) ctx->gpr[4] = 0; }
    ORIGINAL(004448C8);
}
void func_004BDBE4(ppu_context* ctx)
{
    const uint32_t page = r(ctx, 3), i = r(ctx, 5);
    if ((r(ctx, 4) & 0xFFu) && i < TM_ROWS && tm_newcar_may(900u + i)) {
        uint32_t here; { Frame f(ctx); here = f.call(vm_read32(vm_read32(vm_read32(page) + 0x60u)), page); f.call(0x005F1DB8u, vm_read32(page + 0x100u), i); f.call(0x004BD8B8u, page, i); }
        if (const uint32_t p = here < 4u ? vm_read32(HERE + 4u * here) : 0; p && vm_read32(p + P_WANT) == 900u + i) ctx->gpr[4] = 0; }
    ORIGINAL(004BDBE4);
}

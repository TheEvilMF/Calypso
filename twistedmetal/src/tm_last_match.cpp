// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * "Your last match" on the launcher's first page: at the end of a match the game writes last_match\match.json beside Calypso.exe, and
 * a small picture of the match with it. The values are the ones the title's own results pages show: they are read right after such
 * a page has filled itself (1.06: 475298 challenge and split screen, 4E3E40 and 4E6F18 a won and a lost story event, 4B6630
 * online). A match that ends without a results page was left.
 *
 * No names of players, no addresses and no online numbers get into the file. It stays on this PC; only the launcher reads it.
 * The picture never shows a menu, the title's or ours: none is asked for while one is open, the last one before stays.
 * The place is the title's: 475298 puts everybody in order by the score of the table, so in a match that ends with one's own car (the challenge) the best of
 * the table can have lost. Such a place says nothing to a reader and is left out (ended); result and place in the file never speak against each other.
 * last_match\now.json says what is played this moment, for the player's status in Discord (launcher\Services\DiscordStatus.cs): menus or match, its kind, the map, the car.
 * In the match this costs a look at the title's table twice a second and, every ten seconds, one small copy by the graphics card
 * (rsx_small_picture.h). The files are written by a thread of their own. TM_LAST_MATCH=0 turns all of it off.
 */
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_last_match.h"
#include "tm_pointer.h"
#include "tm_report.h"
#include "tm_watch.h"

std::string tm_root(void);      /* the folder of Calypso.exe, with its last stroke (tm_pc_options_ui.cpp) */
extern "C" void rsx_live_draw_small_picture(void);
extern "C" void rsx_live_draw_small_picture_forget(void);
extern "C" unsigned char* rsx_live_draw_small_picture_get(unsigned* w, unsigned* h);

void func_00475298_lifted(ppu_context* ctx);
void func_004E3E40_lifted(ppu_context* ctx);
void func_004E6F18_lifted(ppu_context* ctx);
void func_004B6630_lifted(ppu_context* ctx);
void tm_eighteen_end(ppu_context* ctx, uint32_t page);      /* tm_eighteen_pages.cpp: 18 lines in its table */

namespace {
constexpr uint32_t ROWS = 0x015FB624u, ROW = 0x54u, SIDES = TM_AT_SIDES, ROW_COUNT = 0x01653A9Cu;      /* the table of the results: a row a place, then one a side (its score) */
constexpr uint32_t ORDER = 0x015FBFECu;                              /* online: the places, the best first */
constexpr uint32_t MODE = 0x016519D5u, MAP = 0x0121B620u, MAP_NOW = 0x016519D7u, AREA = 0x01651A0Eu, GAME = 0x012209E4u, PEOPLE = 0x01220A94u, LEVEL = 0x00F3EB44u, LEVEL_IS = 0x1C6Cu;
constexpr uint32_t LOCAL = 0x01695300u, PLAYERS = 0x01695380u, PLAYER = 0x200u, IN_USE = TM_AT_THERE;      /* our persons; all players; the places somebody has */
constexpr uint32_t ROOM = 0x0156CF08u, CLIENT = 0x0156CF24u, FACTIONS = 0x016519E2u, NUKE_WON = 0x00FC5324u, ROOM_MODE = 0x01651A3Du;
constexpr uint32_t STORY = 0x011F7238u, SAVE = 0x01220AB4u, REPLAYED = 0x00F37F54u;
constexpr uint32_t STORY_PAGES = 0x00F5283Cu;
constexpr int ENDURANCE_KILLS = 0xCB70;
enum { LEAST_SECONDS = 3, PICTURE_EVERY = 10000, LOOK_EVERY = 500 };

struct Match {
    std::string mode, map, event, car, result, winner; int kills = -1, deaths = -1, place = 0, of = 0, score = 0; double finish = 0, seconds = 0; bool teams = false, endurance = false; };
std::mutex s_mx;                                    /* s_now, s_state, s_job */
Match s_now; enum { NONE, LOADED, PLAYED, WRITTEN } s_state = NONE;
double s_since = 0;                                 /* seconds played since the last one was written: a room may play on in the same world */
uint32_t s_drove = 0, s_shown = 0; bool s_scene = false;      /* the game's thread: the car he drove, the one a scene gave him, a scene has played since */
struct Job { bool there = false; Match m; time_t at = 0; }; Job s_job; std::condition_variable s_wake; bool s_writer = false;
std::mutex s_files;                                 /* the writer, or the end of the program */

bool on() { static const bool v = [] { const char* e = getenv("TM_LAST_MATCH"); return !e || atoi(e); }(); return v; }
bool in_room() { const uint32_t t = vm_read32(ROOM); return (t == 1u || t == 2u) && (int32_t)vm_read32(CLIENT) > 0; }

std::string utf8(uint32_t at)      /* a text of the title: UTF-16, big end first */
{
    std::string s; if (at < 0x10000u) return s;
    for (uint32_t i = 0; i < 160; i++) {
        uint32_t c = vm_read16(at + 2 * i); if (!c) break;
        if (c >= 0xD800 && c < 0xDC00) { const uint32_t d = vm_read16(at + 2 * i + 2); if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i++; } }
        if (c < 0x20 || (c >= 0xD800 && c < 0xE000)) c = ' ';
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}
std::string named(Frame& f, uint32_t id) { const std::string s = utf8(tm_text(f, "notrans", id)); return s.find("CANNOT FIND") == 0 ? "" : s; }
std::string trimmed(std::string s)      /* "Suislide (M)", "LA Skyline ": without the size and the spaces */
{
    const auto end = [&] { while (!s.empty() && s.back() == ' ') s.pop_back(); }; end();
    if (s.size() > 4 && s.back() == ')') { const size_t a = s.rfind(" ("); if (a != std::string::npos && a && s.size() - a <= 5) { s.resize(a); end(); } }
    return s;
}
std::string map_name(Frame& f)
{
    uint32_t map = vm_read32(MAP); if (!map || map > 20) map = vm_read8(MAP_NOW); if (!map || map > 20) return "";
    const uint32_t area = vm_read8(AREA);
    if (area && area < 8 && map < 12 && map != 9) { const std::string s = trimmed(utf8(f.call(0x0013EE54u, f.call(0x0013F190u, map), area))); if (!s.empty()) return s; }      /* a part of the map has a name of its own */
    return trimmed(named(f, 100u + map));
}
uint32_t person(int i) { const uint32_t p = vm_read32(LOCAL + 4u * (uint32_t)i); return p >= PLAYERS && p < PLAYERS + TM_DRIVERS * PLAYER ? p : 0; }
int place_of(uint32_t p) { return p ? (int)((p - PLAYERS) / PLAYER) : -1; }

/* Our first person's row, his car, the map. Called while the match runs and again when its results are shown. */
void look(Frame& f, Match& m)
{
    const uint32_t game = vm_read32(GAME), mode = vm_read8(MODE); const bool room = in_room();
    m.mode = room ? "online" : game == 5u ? "story" : vm_read32(PEOPLE) > 1u ? "split" : "challenge";
    m.endurance = !room && (game == 3u || game == 4u); m.teams = mode >= 3u && mode <= (room ? 8u : 5u);
    if (const std::string s = map_name(f); !s.empty()) m.map = s;
    const uint32_t p = person(0); if (!p) return;
    const uint32_t rec = vm_read32(p + 0x104u); uint32_t type = rec > 0x10000u ? vm_read32(rec + 0x68u) : 0; if (type < 900u || type > 931u) type = vm_read32(p + 0x138u);
    /* The car he drives: the scene that unlocks a car gives him that one, and it stays his behind the page of the results (LEVEL_IS 5: a scene, 3: decided, 2: it is played, and again
     * after the scene). A car that is his since a scene is not one he drove; one from a garage is. */
    if (!room && type >= 900u && type <= 1027u) {
        const uint32_t level = vm_read32(LEVEL);
        if (level && vm_read32(level + LEVEL_IS) == 2u) {
            if (s_scene) { s_scene = false; if (s_drove && type != s_drove) s_shown = type; }
            if (type == s_shown) type = 0; else { s_drove = type; s_shown = 0; } }
        else if (!m.car.empty()) type = 0; }
    if (type >= 900u && type <= 1027u) if (const std::string s = named(f, type + 100u); !s.empty()) m.car = s;
    const int at = place_of(p); if (at < 0 || (uint32_t)at >= vm_read32(ROW_COUNT)) return;
    const uint32_t row = ROWS + ROW * (uint32_t)at; m.score = (int32_t)vm_read32(row + 0x0Cu); m.kills = vm_read16(row + 0x10u); m.deaths = vm_read16(row + 0x12u);
    if (m.endurance) if (const uint32_t level = vm_read32(LEVEL)) m.kills = (int)vm_read32(level + ENDURANCE_KILLS);
    if (m.kills > 9999) m.kills = -1;
}
/* The place of our first person in a list of places that ends with a negative one. */
void ranked(uint32_t list, Match& m)
{
    const int mine = place_of(person(0)); m.place = m.of = 0;
    for (uint32_t i = 0; i < TM_DRIVERS; i++) { const int32_t at = (int32_t)vm_read32(list + 4u * i); if (at < 0) break; if (at >= (int32_t)TM_DRIVERS) continue; m.of++; if (at == mine) m.place = m.of; }
}

/* ---- the files ----------------------------------------------------------------------------------------------------------- */

#ifdef _WIN32
void text(std::string& to, const char* key, const std::string& v) { to += std::string("  \"") + key + "\": \""; for (const char c : v) { if (c == '"' || c == '\\') to += '\\'; to += c; } to += "\",\n"; }
void number(std::string& to, const char* key, double v, int digits = 0) { char s[64]; snprintf(s, sizeof s, "%.*f", digits, std::isfinite(v) ? v : 0.0); to += std::string("  \"") + key + "\": " + s + ",\n"; }
/* In one go: under another name first, and onto the disc before it gets its own. */
bool put_file(const std::string& path, const std::vector<std::pair<const void*, size_t>>& parts)
{
    const std::string half = path + ".new"; const HANDLE h = CreateFileA(half.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true; for (const auto& p : parts) { DWORD n = 0; ok = ok && WriteFile(h, p.first, (DWORD)p.second, &n, nullptr) && n == p.second; }
    ok = ok && FlushFileBuffers(h); CloseHandle(h);
    for (int t = 0; ok && t < 5; t++) { if (MoveFileExA(half.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true; Sleep(40); }      /* somebody reads it just now */
    DeleteFileA(half.c_str()); return false;
}
std::string picture(const std::string& dir)      /* the newest picture of the match as a BMP; its name, or "" */
{
    unsigned w = 0, h = 0; unsigned char* const px = rsx_live_draw_small_picture_get(&w, &h); if (!px) return "";
    const uint32_t line = (w * 3u + 3u) & ~3u; std::vector<uint8_t> b(line * (size_t)h);
    for (uint32_t y = 0; y < h; y++) { const uint8_t* s = px + (size_t)(h - 1 - y) * w * 4; uint8_t* d = b.data() + (size_t)y * line; for (uint32_t x = 0; x < w; x++, s += 4, d += 3) { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; } }
    free(px);
    BITMAPFILEHEADER fh = {}; BITMAPINFOHEADER ih = {}; fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)b.size();
    ih.biSize = sizeof ih; ih.biWidth = (LONG)w; ih.biHeight = (LONG)h; ih.biPlanes = 1; ih.biBitCount = 24; ih.biSizeImage = (DWORD)b.size();
    /* two names in turn: match.json never speaks of a picture that is just being written */
    WIN32_FILE_ATTRIBUTE_DATA a[2] = {}; const char* const name[2] = { "picture_1.bmp", "picture_2.bmp" }; int to = 0; bool there[2];
    for (int i = 0; i < 2; i++) there[i] = GetFileAttributesExA((dir + name[i]).c_str(), GetFileExInfoStandard, &a[i]) != 0;
    if (there[0]) to = !there[1] || CompareFileTime(&a[0].ftLastWriteTime, &a[1].ftLastWriteTime) > 0 ? 1 : 0;
    return put_file(dir + name[to], { { &fh, sizeof fh }, { &ih, sizeof ih }, { b.data(), b.size() } }) ? name[to] : "";
}
void write(const Match& m, time_t at)
{
    const std::string dir = tm_root() + "last_match\\"; CreateDirectoryA(dir.c_str(), nullptr);
    std::string s = "{\n"; number(s, "version", 1); text(s, "mode", m.mode); text(s, "map", m.map); if (!m.event.empty()) text(s, "event", m.event); text(s, "car", m.car); text(s, "result", m.result);
    if (!m.winner.empty()) text(s, "winner", m.winner);
    if (m.mode != "story") { number(s, "kills", m.kills); number(s, "deaths", m.deaths); number(s, "score", m.score); }      /* the story's pages show the time instead */
    if (m.place) { number(s, "place", m.place); number(s, "of", m.of); }
    if (m.teams) s += "  \"teams\": true,\n"; if (m.endurance) s += "  \"endurance\": true,\n"; if (m.finish > 0) number(s, "finish", m.finish, 3);
    if (const std::string p = picture(dir); !p.empty()) text(s, "picture", p);
    number(s, "seconds", m.seconds); number(s, "ended", (double)at); s.resize(s.size() - 2); s += "\n}\n";      /* ended: seconds since 1970 */
    const bool ok = put_file(dir + "match.json", { { s.data(), s.size() } });
    fprintf(stderr, "[last-match] %s: %s, %s, %s, %d kills, place %d of %d, %s%s\n", m.result.c_str(), m.mode.c_str(), m.map.c_str(), m.car.c_str(), m.mode == "story" ? 0 : m.kills, m.place, m.of,
        m.finish > 0 ? (std::to_string(m.finish) + " s, ").c_str() : "", ok ? "written" : "NOT written"); fflush(stderr);
}
/* What is played now; written when it changes, by a thread of its own. */
std::mutex s_now_file; std::string s_now_text;
void now_is(const char* where, const Match& m)
{
    std::string s = "{\n"; text(s, "where", where); text(s, "mode", m.mode); text(s, "map", m.map); text(s, "car", m.car); s.resize(s.size() - 2); s += "\n}\n";
    { std::lock_guard<std::mutex> g(s_now_file); if (s == s_now_text) return; s_now_text = s; }
    std::thread([] { std::lock_guard<std::mutex> g(s_now_file); const std::string dir = tm_root() + "last_match\\"; CreateDirectoryA(dir.c_str(), nullptr); put_file(dir + "now.json", { { s_now_text.data(), s_now_text.size() } }); }).detach();
}
void write_job() { Job j; { std::lock_guard<std::mutex> g(s_mx); j = std::move(s_job); s_job = Job(); } if (j.there) write(j.m, j.at); }
void writer() { for (;;) { { std::unique_lock<std::mutex> g(s_mx); s_wake.wait(g, [] { return s_job.there; }); } std::lock_guard<std::mutex> f(s_files); write_job(); } }
void give() { s_job.there = true; s_job.m = s_now; s_job.at = time(nullptr); s_since = 0; if (!s_writer) { s_writer = true; std::thread(writer).detach(); } s_wake.notify_one(); }      /* with s_mx held */
void left() { if (s_state != PLAYED || s_now.seconds < LEAST_SECONDS) return; s_now.result = "left"; s_now.place = s_now.of = 0; give(); s_state = LOADED; }      /* the same; a results page may still follow */
extern "C" void ps3_at_leave(void (*fn)(void));
/* The window is closed or the game ended in the middle of a match. Every way out goes through ps3_host_leave(). */
void at_exit() { { std::lock_guard<std::mutex> g(s_mx); if (s_state == PLAYED) { s_writer = true; left(); } } std::unique_lock<std::mutex> f(s_files, std::defer_lock); for (int i = 0; i < 100 && !f.try_lock(); i++) Sleep(20); if (f.owns_lock()) write_job(); }
#else
void now_is(const char*, const Match&) {}
void give() {}
void left() {}
void at_exit() {}
#endif

/* A results page is up: m has its values. */
void ended(Match& m, const char* result)
{
    std::lock_guard<std::mutex> g(s_mx); if (s_state == NONE || (s_state == WRITTEN && s_since < 20.0)) return;      /* once a match; the page comes up again after a page of its own */
    if (!m.teams && ((!strcmp(result, "won") && m.place > 1) || (!strcmp(result, "lost") && m.place == 1))) {
        fprintf(stderr, "[last-match] %s, but place %d of %d by the score: no place\n", result, m.place, m.of); m.place = m.of = 0; }
    m.result = result; m.seconds = s_state == WRITTEN ? s_since : s_now.seconds; s_now = m; give(); s_state = WRITTEN;
}
Match looked(Frame& f) { Match m; { std::lock_guard<std::mutex> g(s_mx); m = s_now; } m.winner.clear(); m.event.clear(); m.finish = 0; m.place = m.of = 0; look(f, m); return m; }
uint32_t shown(Frame& f, uint32_t part, uint32_t n) { const uint32_t item = part ? f.call(0x005D8C24u, part, n) : 0; return item > 0x10000u ? vm_read32(item + 0x24u) : 0; }      /* the text a page has in this place */
}

void tm_last_match_world(const char* next)
{
    if (!on()) return;
    std::lock_guard<std::mutex> g(s_mx);
    if (!strcmp(next, "menus")) { now_is("menus", Match()); left(); if (s_state == PLAYED) s_state = LOADED; }
    else if (!strcmp(next, "match")) {
        static bool once; if (!once) { once = true; ps3_at_leave(at_exit); }
        s_now = Match(); now_is("match", s_now); s_state = LOADED; s_since = 0; s_drove = s_shown = 0; s_scene = false;
        rsx_live_draw_small_picture_forget(); rsx_live_draw_small_picture();      /* of the loading picture: what it needs is made now, not in the match */
    }
}

void tm_last_match_frame(ppu_context* ctx)      /* every frame of a match, also while it stands still */
{
    if (!on()) return;
    static ULONGLONG last, looked_at, pictured; const ULONGLONG now = GetTickCount64(); const double step = now - last < 250u ? (double)(now - last) * 0.001 : 0.0; last = now;
    const uint32_t level = vm_read32(LEVEL); if (!level) return;
    if (vm_read32(GAME) == 6u) { static ULONGLONG said; if (now - said > 2000u) { said = now; Match m; m.mode = "training"; now_is("match", m); } return; }      /* no training */
    if (tm_watching()) { static ULONGLONG said; if (now - said > 2000u) { said = now; Match m; m.mode = "online"; now_is("match", m); } return; }      /* he only watches: no match of his, no car */
    if (vm_read32(level + LEVEL_IS) == 5u) s_scene = true;
    static ULONGLONG menu_at; if (tm_match_menu()) { menu_at = now; if (now - pictured < 1000u) pictured = 0; }      /* the one just asked for may have been taken back: again after the menu */
    if (tm_match_halted()) return;
    bool first = false;
    { std::lock_guard<std::mutex> g(s_mx); if (s_state == NONE) return; if (s_state == WRITTEN) { s_since += step; if (s_since < 20.0 || !in_room()) return; }
      if (s_state == LOADED) { if (s_now.result == "left") return; s_state = PLAYED; first = true; }
      s_now.seconds += step; if (s_now.seconds < 1.0 && !first) return; }
    if (first) { rsx_live_draw_small_picture_forget(); pictured = now - PICTURE_EVERY + 2500u; menu_at = 0; looked_at = 0; }
    if (now - pictured >= PICTURE_EVERY && now - menu_at >= 600u) { pictured = now; rsx_live_draw_small_picture(); }
    if (now - looked_at < LOOK_EVERY) return;
    looked_at = now; Match m; { std::lock_guard<std::mutex> g(s_mx); m = s_now; } { Frame f(ctx); look(f, m); }
    std::lock_guard<std::mutex> g(s_mx); if (s_state == PLAYED) { m.seconds = s_now.seconds; s_now = m; now_is("match", m); }
}

/* ---- the results pages of the title --------------------------------------------------------------------------------------- */

void func_00475298(ppu_context* ctx)      /* (page, page before): challenge and split screen */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; func_00475298_lifted(ctx); drain(ctx); if (!on()) return;
    Frame f(ctx); Match m = looked(f);
    const uint32_t line = shown(f, vm_read32(page + 0xE8u), 0); const auto says = [&](uint32_t id) { const uint32_t t = tm_text(f, "trans", id); return t && line && (t == line || utf8(t) == utf8(line)); };
    const int me = place_of(person(0)); const uint32_t p = person(0); const char* result = "played";
    ranked(page + 0x134u, m);
    if (m.endurance) { m.place = m.of = 0; }                  /* it counts who was killed, nothing else */
    else if (vm_read32(PEOPLE) <= 1u) {
        if (says(0x2C0u)) result = "won"; else if (says(700u)) result = "lost"; else if (says(0x2BAu)) result = "tie";
        else { const uint32_t car = p ? f.call(0x002B8784u, p) : 0; if (car > 0x10000u) result = (int32_t)vm_read32(car + 0x4CE0u) < 0 ? "lost" : "won"; } }
    else if (says(0x2BAu)) result = "tie";
    else if (m.teams) {
        static const uint32_t team[4] = { 0x2BEu, 0x2BFu, 0x447u, 0x448u }; const uint32_t mine = p ? vm_read32(p + 0x50u) : 2u;
        const auto wins = [&](uint32_t side) { const uint32_t who = vm_read8(FACTIONS + side); return who < 4 && says(team[who]); };
        if (mine < 2u) result = wins(mine) ? "won" : wins(mine ^ 1u) ? "lost" : "played"; }
    else {      /* "Congratulations Player 2 Wins" */
        for (const char c : utf8(line)) if (c >= '1' && c <= '4') { const int who = c - '1'; m.winner = std::string("player ") + c; result = !who || (me >= 0 && place_of(person(who)) == me) ? "won" : "lost"; break; } }
    ended(m, result);
}

void story_ended(ppu_context* ctx, uint32_t page, bool won)
{
    Frame f(ctx); Match m = looked(f); m.mode = "story"; m.event = utf8(shown(f, vm_read32(page + 0x98u), 1));
    if (won) {
        int event = (int)f.call(0x0004B6BCu); if ((int32_t)vm_read32(REPLAYED) < 0) event--;      /* the game's own sum: the next event stands in the save already */
        const uint32_t chapter = vm_read8(page + 0x101u), save = vm_read32(SAVE);
        if (event >= 0 && chapter < 4 && save < 16) { const uint32_t w = vm_read32(STORY + save * 0x1C0u + chapter * 0x60u + (uint32_t)(event % 6) * 0x10u); float t; memcpy(&t, &w, 4); if (t > 0.0f && t < 86400.0f) m.finish = t; } }
    ended(m, won ? "won" : "lost");
}
void func_004E3E40(ppu_context* ctx)      /* (page, page before): a story event is won */
{
    const uint32_t page = (uint32_t)ctx->gpr[3], from = (uint32_t)ctx->gpr[4], all = vm_read32(STORY_PAGES); const bool back = all && (from == vm_read32(all + 0x3938u) || from == vm_read32(all + 0x38F4u));
    func_004E3E40_lifted(ctx); drain(ctx); if (on() && !back) story_ended(ctx, page, true);
}
void func_004E6F18(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; func_004E6F18_lifted(ctx); drain(ctx); if (on()) story_ended(ctx, page, false); }      /* (page): it is lost */

void func_004B6630(ppu_context* ctx)      /* (page, page before): online */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; const bool fills = vm_read8(page + 0x90Eu) != 0; func_004B6630_lifted(ctx); drain(ctx); if (fills) { tm_eighteen_end(ctx, page); tm_report_over(); } if (!on() || !fills || tm_watching()) return;
    Frame f(ctx); Match m = looked(f); m.mode = "online"; const char* result = "played"; const uint32_t mode = vm_read8(ROOM_MODE), p = person(0), side = p ? vm_read32(p + 0x50u) : 2u;
    m.teams = mode >= 3u && mode <= 8u;
    if (mode == 7u) result = vm_read32(NUKE_WON) ? "won" : "lost";
    else if (m.teams) { if (side < 2u) { const int32_t a = (int32_t)vm_read32(SIDES + ROW * side), b = (int32_t)vm_read32(SIDES + ROW * (side ^ 1u)); result = a > b ? "won" : a < b ? "lost" : "tie"; } }
    else {
        int mine = place_of(p), n = 0, best = -1; const uint32_t count = vm_read32(ROW_COUNT);
        for (uint32_t i = 0; i < TM_DRIVERS && i < count; i++) { const uint32_t at = vm_read32(ORDER + 4u * i); if (at >= TM_DRIVERS || !vm_read8(IN_USE + at)) continue; if (!n++) best = (int)at; if ((int)at == mine) m.place = n; }      /* the page's own loop */
        m.of = n; if (m.place) result = best == mine ? "won" : "lost"; }
    ended(m, result);
}

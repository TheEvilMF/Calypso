// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The store of the player's own designs: <root>\designs\designs (only the launcher writes it), chosen (launcher and game), last (the game). Formats: our notes 4.1.
 * A thread of its own looks at the files once a second and writes them; whoever asks here gets his answer out of memory. Unknown lines are kept, broken ones skipped,
 * a design whose picture files are missing is factory paint. One that has only its .cdz (out of the launcher's Showcase) gets its pictures here, those that somebody wears first. */
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string_view>
#include <vector>
#include "tm_designs.h"

namespace {
typedef std::string_view View;
struct Choice { int seat; uint32_t car; int design; bool operator==(const Choice&) const = default; };
struct File { const char* name; std::string text; FILETIME time; uint32_t size; };
constexpr const char* DESIGNS_1 = "calypso designs 1"; constexpr const char* CHOSEN_1 = "calypso chosen 1";
constexpr uint32_t BIGGEST = 4u << 20;      /* of a list: about 20,000 designs */

/* ---- files ---- */
/* 1: read, 0: there is none, -1: there, but nobody can read it just now */
int read_file(const std::string& path, std::string& text, FILETIME* time)
{
    const HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? 0 : -1; }
    LARGE_INTEGER n = {}; DWORD got = 0; bool good = GetFileSizeEx(h, &n) && n.QuadPart <= BIGGEST; if (time) *time = {}, GetFileTime(h, nullptr, nullptr, time);
    text.resize(good ? (size_t)n.QuadPart : 0); if (good && n.QuadPart) good = ReadFile(h, text.data(), (DWORD)n.QuadPart, &got, nullptr) != 0; text.resize(got); CloseHandle(h); return good ? 1 : -1;
}
/* Whole or not at all: a file beside it, then renamed over it. 0 = good, else Windows' error. Name and arguments of ps3emu/ps3_write_safely.h, which takes its place when it is there */
int write_file_safely(const char* path, const void* data, size_t n)
{
    char beside[1024 + 40]; snprintf(beside, sizeof beside, "%s.%lu.new", path, GetCurrentProcessId());
    const HANDLE h = CreateFileA(beside, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return (int)GetLastError();
    DWORD done = 0, e = WriteFile(h, data, (DWORD)n, &done, nullptr) && done == n && FlushFileBuffers(h) ? 0 : GetLastError(); if (!CloseHandle(h) && !e) e = GetLastError(); if (!e && done != n) e = ERROR_DISK_FULL;
    for (int i = 0; !e; i++) {      /* the other one has it open for a moment */
        if (MoveFileExA(beside, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
        const DWORD x = GetLastError(); if (i >= 20 || (x != ERROR_SHARING_VIOLATION && x != ERROR_ACCESS_DENIED)) e = x; else Sleep(25);
    }
    DeleteFileA(beside); return (int)e;
}
bool picture_there(const std::string& path) { WIN32_FILE_ATTRIBUTE_DATA a; return GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a) && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && a.nFileSizeLow > 148u; }

/* ---- lines ---- */
bool line(View& text, View& l)
{
    if (text.empty()) return false;
    const size_t n = text.find('\n'); l = text.substr(0, n); text.remove_prefix(n == View::npos ? text.size() : n + 1); if (!l.empty() && l.back() == '\r') l.remove_suffix(1); return true;
}
View word(View& l) { const size_t a = l.find_first_not_of(' '); if (a == View::npos) { l = {}; return {}; } l.remove_prefix(a); const View w = l.substr(0, l.find(' ')); l.remove_prefix(w.size()); return w; }
bool number(View w, uint32_t from, uint32_t to, uint32_t& v) { v = 0; if (w.empty() || w.size() > 9) return false; for (const char c : w) { if (c < '0' || c > '9') return false; v = v * 10u + (uint32_t)(c - '0'); } return v >= from && v <= to; }
bool hex(View w, uint8_t* to, size_t n)
{
    if (w.size() != 2 * n) return false;
    for (size_t i = 0; i < 2 * n; i++) { const char c = w[i]; const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (v < 0) return false; to[i / 2] = (uint8_t)(i & 1 ? to[i / 2] | v : v << 4); }
    return true;
}
bool parse(View l, const std::string& dir, TmDesign& d)      /* <number> <id> <document> <car> <K1> <skin> <K2> <wheel> <look> <NAME> */
{
    uint32_t n, skin; uint8_t id[16]; d = {}; if (!number(word(l), 1u, 999999999u, n)) return false; const View name = word(l); if (!hex(name, id, 16) || !hex(word(l), id, 16)) return false;
    if (!number(word(l), 900u, 899u + TM_DESIGN_CARS, d.car) || !hex(word(l), d.k1, 3) || !number(word(l), 0u, 11u, skin) || !hex(word(l), d.k2, 3) || !hex(word(l), d.wheel, 3) || !hex(word(l), d.look, 16)) return false;
    d.number = (int)n; d.skin = (uint8_t)skin; const size_t a = l.find_first_not_of(' '); if (a != View::npos) l.remove_prefix(a); else l = {};
    for (size_t i = 0; i < l.size() && i < sizeof d.name - 1; i++) { const char c = l[i]; d.name[i] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c < ' ' || c > '~' ? '?' : c; }
    if (!d.name[0]) snprintf(d.name, sizeof d.name, "DESIGN %u", n);
    const std::string b = dir + std::string(name); d.colour = b + "_colour.dds"; d.finish = b + "_finish.dds"; d.cdz = b + ".cdz"; return true;
}
bool parse(View l, Choice& c) { uint32_t pad, car, n; if (!number(word(l), 0u, 3u, pad) || !number(word(l), 900u, 899u + TM_DESIGN_CARS, car) || !number(word(l), 0u, 999999999u, n) || !word(l).empty()) return false; c = { (int)pad, car, (int)n }; return true; }
View without_mark(View t) { if (t.substr(0, 3) == "\xEF\xBB\xBF") t.remove_prefix(3); return t; }      /* some editors write one in front of UTF-8 */

/* The file `chosen` with our changes in it: every other line stays as it is. A text that is no list of choices: only what can be read as one is kept. */
std::string with(View text, std::vector<Choice> mine)
{
    std::string out = std::string(CHOSEN_1) + "\n"; View l; text = without_mark(text); View rest = text; const bool good = line(rest, l) && l == CHOSEN_1; if (good) text = rest;
    while (line(text, l)) {
        Choice c; const bool is = parse(l, c); if (!is && !good) continue;
        if (is) { const auto m = std::find_if(mine.begin(), mine.end(), [&](const Choice& x) { return x.car == c.car && x.seat == c.seat; }); if (m != mine.end()) continue; }
        out.append(l); out += '\n';
    }
    for (const Choice& c : mine) { char s[40]; snprintf(s, sizeof s, "%d %u %d\n", c.seat, c.car, c.design); out += s; }
    return out;
}

/* ---- what is known ---- */
struct Store {
    std::mutex lock;      /* list, there, chosen, mine, last */
    std::vector<TmDesign> list; std::vector<bool> there;      /* newest first; there: both pictures lie beside it */
    std::vector<Choice> chosen, mine;      /* mine: made in this game and not in the file yet */
    uint32_t last = 0; std::atomic<uint32_t> changed{ 1 }; HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    /* only the keeper's */
    std::string dir = tm_root() + "designs\\"; File designs = { "designs", {}, {}, 0 }, choices = { "chosen", {}, {}, 0 }; uint32_t last_written = 0; ULONGLONG not_before = 0;      /* after a failed write */ std::vector<int> hopeless;      /* designs whose pictures cannot be made: not tried again in this game */

    bool again(File& f)      /* true: the text is another one than before */
    {
        WIN32_FILE_ATTRIBUTE_DATA a = {}; std::string t; const std::string p = dir + f.name; FILETIME now; GetSystemTimeAsFileTime(&now);
        if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            if (const DWORD e = GetLastError(); !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) return false;
            f.time = {}; f.size = 0; if (f.text.empty()) return false; f.text.clear(); return true; }
        const uint64_t was = (uint64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime, is = (uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime;
        if (!CompareFileTime(&a.ftLastWriteTime, &f.time) && a.nFileSizeLow == f.size && is > was + 30000000ull) return false;      /* younger than three seconds: a second change may have the same time */
        FILETIME time; if (read_file(p, t, &time) != 1) return false;      /* somebody has it just now: next time */
        f.time = time; f.size = (uint32_t)t.size(); if (t == f.text) return false; f.text.swap(t); return true;
    }
    static std::vector<Choice> choices_of(View t)
    {
        std::vector<Choice> c; View l; t = without_mark(t); if (!line(t, l) || l != CHOSEN_1) return c;
        while (line(t, l)) { Choice x; if (!parse(l, x)) continue; const auto m = std::find_if(c.begin(), c.end(), [&](const Choice& y) { return y.car == x.car && y.seat == x.seat; }); if (m == c.end()) c.push_back(x); else *m = x; }
        return c;
    }
    void look()
    {
        const bool a = again(designs), b = again(choices); int broken = 0; std::vector<TmDesign> l; std::vector<bool> was, is; std::vector<Choice> c; if (b) c = choices_of(choices.text);
        if (a) {
            View t = without_mark(designs.text), s;
            if (line(t, s) && s == DESIGNS_1) while (line(t, s)) { TmDesign d; if (parse(s, dir, d) && std::none_of(l.begin(), l.end(), [&](const TmDesign& x) { return x.number == d.number; })) l.push_back(d); else if (!s.empty() && s.substr(0, 5) != "next ") broken++; }
            else if (!designs.text.empty()) broken++;
            std::stable_sort(l.begin(), l.end(), [](const TmDesign& x, const TmDesign& y) { return x.number > y.number; }); was.assign(l.size(), true);
        }
        else { std::lock_guard<std::mutex> g(lock); l = list; was = there; }      /* only this thread changes them */
        bool other = a || b;
        for (size_t i = 0; i < l.size(); i++) {      /* the pictures: all of them when a list is new, else only those that were missing */
            if (was[i] && !a && !b) { is.push_back(true); continue; }
            const bool colour = picture_there(l[i].colour), finish = picture_there(l[i].finish); is.push_back(colour && finish); if (is[i] == was[i]) continue; other = true;
            fprintf(stderr, "[design] own: design %d %s: %s\n", l[i].number, l[i].name, is[i] ? "its pictures are here" : ((colour ? l[i].finish : l[i].colour).substr(dir.size()) + " is missing: factory paint").c_str());
        }
        if (!other) return;
        const int n = (int)l.size(); int k; { std::lock_guard<std::mutex> g(lock); if (a) list.swap(l); there.swap(is); if (b) chosen.swap(c); k = (int)std::count_if(chosen.begin(), chosen.end(), [](const Choice& x) { return x.design != 0; }); } changed++;
        if (a || b) fprintf(stderr, "[design] own: %d designs, %d put on%s\n", n, k, broken ? ", broken lines in the list" : "");
    }
    void write()
    {
        std::vector<Choice> now; uint32_t car; { std::lock_guard<std::mutex> g(lock); now = mine; car = last; }
        if ((now.empty() && car == last_written) || GetTickCount64() < not_before) return;
        CreateDirectoryA(dir.c_str(), nullptr); int e = 0;
        if (!now.empty()) {
            const std::string p = dir + choices.name; std::string t; if (read_file(p, t, nullptr) < 0) return;      /* in a second */
            t = with(t, now); e = write_file_safely(p.c_str(), t.data(), t.size());
            if (!e) { choices.text = t; choices.time = {}; std::vector<Choice> c = choices_of(t); std::lock_guard<std::mutex> g(lock); chosen.swap(c); for (const Choice& x : now) mine.erase(std::remove(mine.begin(), mine.end(), x), mine.end()); changed++; }
        }
        if (!e && car != last_written) { char s[16]; const int n = snprintf(s, sizeof s, "%u\n", car); e = write_file_safely((dir + "last").c_str(), s, (size_t)n); if (!e) last_written = car; }
        if (e && !not_before) fprintf(stderr, "[design] own: designs\\ cannot be written (Windows error %d): what is chosen now counts until the game ends\n", e);
        not_before = e ? GetTickCount64() + 30000 : 0;
    }
    bool make()      /* one design; true: there was one, so there may be another */
    {
        TmDesign d; bool found = false;
        { std::lock_guard<std::mutex> g(lock);
          for (int worn = 1; !found && worn >= 0; worn--) for (size_t i = 0; !found && i < list.size(); i++) {
              const TmDesign& x = list[i]; if (there[i] || std::find(hopeless.begin(), hopeless.end(), x.number) != hopeless.end()) continue;
              const auto wears = [&](const Choice& c) { return c.design == x.number; }; if (worn && std::none_of(chosen.begin(), chosen.end(), wears) && std::none_of(mine.begin(), mine.end(), wears)) continue;
              if (picture_there(x.cdz)) { d = x; found = true; } } }
        if (!found) return false;
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); if (!tm_design_make(d)) hopeless.push_back(d.number); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); return true;      /* look() finds them */
    }
    static DWORD WINAPI keeper(void* p) { for (Store* s = (Store*)p;;) { const bool more = s->make(); WaitForSingleObject(s->wake, more ? 0 : 1000); s->write(); s->look(); } }
    void start() { std::string t; uint32_t v; if (read_file(dir + "last", t, nullptr) == 1) { View r = t, l; if (line(r, l) && number(l, 900u, 899u + TM_DESIGN_CARS, v)) last = last_written = v; } look(); }

    /* below: with the lock */
    const TmDesign* find(int design) const { for (size_t i = 0; i < list.size(); i++) if (list[i].number == design) return there[i] ? &list[i] : nullptr; return nullptr; }
    const Choice* choice(int seat, uint32_t car) const { for (const auto* v : { &mine, &chosen }) for (const Choice& c : *v) if (c.seat == seat && c.car == car) return &c; return nullptr; }
};
Store& store()      /* made once and never taken apart: its thread and the game's threads may still run when the program ends */
{
    static Store* const s = [] { Store* n = new Store; n->start(); if (const HANDLE h = CreateThread(nullptr, 0, Store::keeper, n, 0, nullptr)) CloseHandle(h); return n; }(); return *s;
}
bool coat_of(int design, uint32_t veh) { return design >= TM_COATS && (uint32_t)(design - TM_COATS) / 100u == veh - 900u && tm_coat(design, nullptr); }
}   // namespace

bool tm_design_get(int design, TmDesign* out) { if (design >= TM_COATS && tm_coat(design, out)) return true; Store& s = store(); std::lock_guard<std::mutex> g(s.lock); const TmDesign* d = s.find(design); if (d) *out = *d; return d != nullptr; }
int tm_design_for(int seat, uint32_t veh)
{
    Store& s = store(); std::lock_guard<std::mutex> g(s.lock); const Choice* c = s.choice(seat, veh); if (c && coat_of(c->design, veh)) return c->design; const TmDesign* d = c && c->design ? s.find(c->design) : nullptr; return d && d->car == veh ? d->number : 0;
}
bool tm_design_chose(int seat, uint32_t veh) { Store& s = store(); std::lock_guard<std::mutex> g(s.lock); return s.choice(seat, veh) != nullptr; }
void tm_design_choose(int seat, uint32_t veh, int design)
{
    Store& s = store();
    { std::lock_guard<std::mutex> g(s.lock); const TmDesign* d = design ? s.find(design) : nullptr; if (seat < 0 || seat > 3 || veh < 900u || veh >= 900u + TM_DESIGN_CARS || (design && !coat_of(design, veh) && (!d || d->car != veh))) return;
      if (const Choice* c = s.choice(seat, veh); c && c->design == design) return;
      const Choice n = { seat, veh, design }; const auto m = std::find_if(s.mine.begin(), s.mine.end(), [&](const Choice& x) { return x.car == veh && x.seat == seat; }); if (m == s.mine.end()) s.mine.push_back(n); else *m = n; }
    s.changed++; SetEvent(s.wake);
}
int tm_design_next(uint32_t veh, int design, int step)
{
    Store& s = store(); std::lock_guard<std::mutex> g(s.lock); std::vector<int> ring = { 0 }; for (size_t i = 0; i < s.list.size(); i++) if (s.list[i].car == veh && s.there[i]) ring.push_back(s.list[i].number);
    for (int i = 0, k = tm_coats_of(veh); i < k; i++) if (const int c = TM_COATS + 100 * (int)(veh - 900u) + i; tm_coat(c, nullptr)) ring.push_back(c);
    const int n = (int)ring.size(); int at = (int)(std::find(ring.begin(), ring.end(), design) - ring.begin()); if (at == n) at = 0; return ring[(size_t)(((at + step) % n + n) % n)];
}
std::string tm_design_file(int design) { Store& s = store(); std::string p; if (TmDesign c; design >= TM_COATS && tm_coat(design, &c)) p = c.cdz; else { std::lock_guard<std::mutex> g(s.lock); if (const TmDesign* d = s.find(design)) p = d->cdz; } return !p.empty() && GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES ? p : std::string(); }
bool tm_designs_any(void) { if (tm_coats_any()) return true; Store& s = store(); std::lock_guard<std::mutex> g(s.lock); return std::find(s.there.begin(), s.there.end(), true) != s.there.end(); }
uint32_t tm_designs_changed(void) { return store().changed; }
void tm_designs_last(uint32_t veh) { Store& s = store(); { std::lock_guard<std::mutex> g(s.lock); if (s.last == veh) return; s.last = veh; } SetEvent(s.wake); }

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The player's own music on Linux: the game's side of the two files (tm_music_files.h). */
#define NOMINMAX
#include "tm_music_files.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
std::string tm_root(void);                        /* tm_page.h */

namespace {
constexpr ULONGLONG GONE = 7000;                  /* the launcher counts its beat up every two seconds */
constexpr size_t MOST = 16 * 1024;
const char* test() { static const char* const e = getenv("TM_MUSIC_FILES"); return e && *e ? e : nullptr; }
const std::string& dir()
{
    static const std::string d = [] { if (test()) { std::string s = test(); if (s.back() != '\\') s += '\\'; return s; } const std::string c = tm_root() + "cache"; CreateDirectoryA(c.c_str(), nullptr); return c + "\\music\\"; }();
    CreateDirectoryA(d.c_str(), nullptr); return d;
}
const std::string& run() { static const std::string r = [] { FILETIME f; GetSystemTimeAsFileTime(&f); char t[40]; snprintf(t, sizeof t, "%08lx%08lx", f.dwLowDateTime ^ GetCurrentProcessId() * 2654435761ul, f.dwHighDateTime); return std::string(t); }(); return r; }

std::mutex s_mx;      /* the end of the program writes too */
struct Asked { std::string line; ULONGLONG at; }; std::deque<Asked> s_last;      /* only what is younger than five seconds: a launcher that comes back must not do it all once more */
unsigned s_no; int s_loud = 100; bool s_on, s_owed;      /* s_owed: it could not be written, once more with the next look */
void write()
{
    std::string s = "calypso 1\nrun " + run() + "\non " + (s_on ? "1" : "0") + "\nloud " + std::to_string(s_loud) + "\n"; while (!s_last.empty() && GetTickCount64() - s_last.front().at > 5000) s_last.pop_front(); for (auto& l : s_last) s += l.line + "\n";
    const std::string to = dir() + "do.txt", by = to + ".new"; const HANDLE h = CreateFileA(by.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) { s_owed = true; return; }
    DWORD n = 0; const bool ok = WriteFile(h, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size(); CloseHandle(h); s_owed = !ok || !MoveFileExA(by.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}
bool read(std::string& s)
{
    const HANDLE h = CreateFileA((dir() + "now.txt").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    char b[MOST]; DWORD n = 0; const bool ok = ReadFile(h, b, MOST, &n, nullptr) && n && n < MOST; CloseHandle(h); if (ok) s.assign(b, n); return ok;
}
}   // namespace

bool tm_music_by_files(void) { static const bool is = test() || GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version"); return is; }

const TmMusicHanded& tm_music_handed(void)
{
    std::lock_guard<std::mutex> lk(s_mx); static TmMusicHanded now; static std::string beat; static ULONGLONG since, heard, again; const ULONGLONG t = GetTickCount64();
    if (!s_on) { s_on = true; since = again = t; heard = 0; beat.clear(); now = {}; write(); } else if (s_owed) write();
    if ((!heard || t - heard > GONE) && t - again > 2000) { again = t; write(); }      /* nobody answers: a launcher that has just begun tidies up first */
    std::string s; TmMusicHanded o; std::string b, r; unsigned lines = 0; bool ours = false;
    if (read(s)) for (size_t i = 0; i < s.size() && lines < 40;) {
        size_t e = s.find('\n', i); if (e == s.npos) break;      /* a line without its end is none */
        const std::string l = s.substr(i, e - i); i = e + 1; const size_t k = l.find(' '); if (k == l.npos) continue; const std::string w = l.substr(0, k), v = l.substr(k + 1); const unsigned n = (unsigned)strtoul(v.c_str(), nullptr, 10);
        if (!lines++) { ours = l == "calypso 1"; if (!ours) break; continue; }
        if (w == "run") r = v; else if (w == "beat") b = v; else if (w == "desktop") o.side = n ? TmMusicHanded::HERE : TmMusicHanded::NO_DESKTOP; else if (w == "player") o.player = n; else if (w == "plays") o.plays = n == 1; else if (w == "loud") o.loud = n == 1;
        else if (w == "id") o.id = v; else if (w == "name") o.name = v; else if (w == "title") o.title = v; else if (w == "artist") o.artist = v; else if (w == "picture") o.picture = n;
        else if (w == "opened") { o.opened = n; const size_t h = v.find(' '); o.how = h == v.npos || h + 1 >= v.size() ? 0 : v[h + 1]; } }
    if (ours && r == run() && !b.empty()) { if (b != beat) { beat = b; heard = t; } now = o; }      /* what an earlier game left lying there is not for this one */
    if (!heard || t - heard > GONE) { const bool long_enough = t - (heard ? heard : since) > GONE; now = {}; now.side = long_enough ? TmMusicHanded::NOBODY_THERE : TmMusicHanded::WAITS; }
    return now;
}
unsigned tm_music_hand(const std::string& what) { std::lock_guard<std::mutex> lk(s_mx); s_last.push_back({ std::to_string(++s_no) + " " + what, GetTickCount64() }); while (s_last.size() > 12) s_last.pop_front(); write(); return s_no; }
void tm_music_hand_loud(int percent) { std::lock_guard<std::mutex> lk(s_mx); if (percent < 0) percent = 0; if (percent > 100) percent = 100; if (percent == s_loud) return; s_loud = percent; if (s_on) write(); }
void tm_music_hand_off(void) { std::lock_guard<std::mutex> lk(s_mx); if (!s_on) return; s_on = false; s_loud = 100; s_last.clear(); write(); }
std::string tm_music_handed_picture(unsigned n) { return dir() + "picture_" + std::to_string(n); }

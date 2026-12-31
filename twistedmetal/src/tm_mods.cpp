// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Mods. TM_MODS=<folder>|<folder>...  (the launcher's Mods page gives the ones that are on; the first wins a file two of them
 * have). A mod's folder:
 *   files\<path under USRDIR>            in place of the game's file: files\cars\axel\axl_prot.rtt, a whole levels\*.psarc ...
 *   textures\<hash>_<w>x<h>.dds          in place of a texture, named as in the Evil HD pack (evilhd\pack), any size
 *   balance.csv                          name,value: the game's tuning variables (mods\balance_names.csv lists them all)
 * The game's own files are never written to. Mods are for playing offline: while one is on there is no online play, whatever it
 * holds (np_vlan_keep_off). A texture can be a cheat too: walls to see through.
 */
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "tm_addr.h"

namespace fs = std::filesystem;
extern "C" {
extern void (*ppu_fs_path_hook)(const char* guest, char* host, size_t cap);
extern const char* ppu_vfs_root;
unsigned rsx_live_draw_add_textures(const char* dir);
void np_vlan_keep_off(void);
}

namespace {
std::unordered_map<std::string, std::string> s_files;        /* path under USRDIR, small letters, '/' -> the mod's file */
std::vector<std::string> s_balance;                          /* the mods' balance.csv, the first wins */
void (*s_next)(const char*, char*, size_t);

/* Names of folders and files stay in Windows' own letters here; the rest of the program opens them by a text in the code page in use (UTF-8 with our
 * manifest). "": that page does not have every letter. (The conversions of std::filesystem throw then: the game ended before its first picture.) */
std::string text_of(const std::wstring& w, UINT page = CP_ACP)
{
    const bool utf8 = page == CP_UTF8 || GetACP() == CP_UTF8; BOOL lost = FALSE; std::string s(w.size() * 3, 0);
    s.resize(WideCharToMultiByte(page, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, utf8 ? nullptr : &lost));
    return lost ? "" : s;
}
fs::path path_of(const char* t)
{
    std::wstring w(strlen(t), 0); w.resize(MultiByteToWideChar(CP_ACP, 0, t, (int)strlen(t), w.data(), (int)w.size()));
    return w;
}
std::string key_of(const char* p)
{
    std::string k; for (; *p; p++) { const char c = *p == '\\' ? '/' : (char)tolower((unsigned char)*p); if (c == '/' && (k.empty() || k.back() == '/')) continue; k += c; }
    return k;
}
void on_path(const char* guest, char* host, size_t cap)
{
    if (!s_files.empty() && (!strncmp(guest, "/dev_bdvd/", 10) || !strncmp(guest, "/dev_hdd0/game/", 15) || !strncmp(guest, "/app_home/", 10)))
        if (const char* u = strstr(guest, "/USRDIR/")) {
            const auto it = s_files.find(key_of(u + 8));
            if (it != s_files.end()) {
                snprintf(host, cap, "%s", it->second.c_str());
                static int said; if (said++ < 60) { fprintf(stderr, "[mods] %s from %s\n", u + 8, host); fflush(stderr); }
            }
        }
    if (s_next) s_next(guest, host, cap);
}
/* The title's cache of the disc on the hard drive (boot_main.cpp: off; what an older Calypso left there goes away). With it on, PS3_SYSCACHE=1: it
 * goes by the files' names, so with other files it starts empty. */
void fresh_cache(const std::string& what)
{
    std::error_code ec; const char* h = getenv("PS3_HDD1_ROOT");
    const fs::path dir = path_of(h && *h ? h : ppu_vfs_root) / "cache"; const fs::path note = dir / "mods.txt";
    if (const char* on = getenv("PS3_SYSCACHE"); on && *on == '0') {
        for (const char* n : { "cache.idx", "cache.dat" }) if (fs::remove(dir / "TMX_FILECACHE" / "FIOSCACHE" / n, ec)) fprintf(stderr, "[mods] the old disc cache's %s removed\n", n);
        return;
    }
    std::string was; if (FILE* f = _wfopen(note.c_str(), L"rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) was.append(b, n); fclose(f); }
    if (was == what) return;
    for (const char* n : { "cache.idx", "cache.dat" }) fs::remove(dir / "TMX_FILECACHE" / "FIOSCACHE" / n, ec);
    fs::create_directories(dir, ec);
    if (FILE* f = _wfopen(note.c_str(), L"wb")) { fwrite(what.data(), 1, what.size(), f); fclose(f); }
    fprintf(stderr, "[mods] other files than the last time: the game's file cache starts empty\n");
}
}   // namespace

const std::vector<std::string>& tm_mods_balance(void) { return s_balance; }
static bool s_mod_on; bool tm_mods_on(void) { return s_mod_on; }      /* a mod is on, so there is no online play (tm_lobby.cpp) */

void tm_mods_install(void)      /* after the others who look at paths: they get the mod's file */
{
    std::vector<std::wstring> dirs; const wchar_t* e = _wgetenv(L"TM_MODS");
    for (const wchar_t* p = e ? e : L""; *p;) { const wchar_t* q = wcschr(p, L'|'); const std::wstring d(p, q ? (size_t)(q - p) : wcslen(p)); if (!d.empty()) dirs.push_back(d); p = q ? q + 1 : p + wcslen(p); }
    std::string sum; bool any = !dirs.empty();      /* every folder that is on counts, whatever is in it: one of a mod with a program of its own has only its settings here */
    for (const std::wstring& d : dirs) {
        std::error_code ec; const fs::path root = d; const std::string name = text_of(d, CP_UTF8); size_t files = 0, odd = 0; unsigned tex = 0;
        if (!fs::is_directory(root, ec)) { fprintf(stderr, "[mods] %s: not there\n", name.c_str()); continue; }
        if (text_of(d).empty()) { fprintf(stderr, "[mods] %s: left out, this Windows cannot open a folder with these letters for the game\n", name.c_str()); continue; }
        const fs::path from = root / "files";
        if (fs::is_directory(from, ec))
            for (fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string file = text_of(it->path().generic_wstring()), k = key_of(text_of(it->path().lexically_relative(from).generic_wstring()).c_str());
                if (file.empty()) { odd++; continue; }
                if (s_files.emplace(k, file).second) {
                    files++; char line[64]; const auto t = fs::last_write_time(it->path(), ec).time_since_epoch().count();
                    snprintf(line, sizeof line, " %llu %lld\n", (unsigned long long)fs::file_size(it->path(), ec), (long long)t); sum += file + line; }
            }
        for (const char* t : { "textures", ".calypso" }) if (fs::is_directory(root / t, ec)) tex += rsx_live_draw_add_textures(text_of(root / t).c_str());      /* .calypso: what the launcher made of PNGs */
        const bool bal = fs::is_regular_file(root / "balance.csv", ec); if (bal) s_balance.push_back(text_of(root / "balance.csv"));
        fprintf(stderr, "[mods] %s: %zu files, %u textures%s%s\n", name.c_str(), files, tex, bal ? ", balance" : "", odd ? "; files with other letters in their names left out" : "");
    }
    fresh_cache(sum);
    s_mod_on = any; if (any) np_vlan_keep_off();
    if (!s_files.empty()) { s_next = ppu_fs_path_hook; ppu_fs_path_hook = on_path; }
    fflush(stderr);
}

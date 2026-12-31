// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The ready coats: colour shift and pearl on the whole car without the launcher's Paint Shop. They stand in the ring of a car behind the player's own designs, so in the row DESIGN of CUSTOM PAINT SHOP, in the row PAINT and
 * behind L2 / R2 (tm_designs_menu.cpp). A coat is a design like any other, only that its three files are made here when somebody wants it: calypso_designs.dll makes the file for the others out of the car's own two
 * paint files (cdz/src/coat.rs: what the Paint Shop gets with this paint on the whole car), and out of that file come the two pictures, so everybody sees the same. Half a second, on a thread of its own.
 * They lie in <root>\designs\coats\<car>_<which>_<sum>.., 3 MB each; sum: over place, size and date of the paint files, so a car that a mod has changed gets a coat that fits. What nobody wears goes a day later.
 * TM_READY_COATS=0: there are none. */
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "calypso_designs.h"
#include "tm_designs.h"
#include "tm_newcars.h"

extern "C" void ppu_fs_host_path(char* out, size_t cap, const char* guest);      /* also what a mod or a new car puts in place of the disc's file */

namespace {
/* The same sixteen as in the launcher (MIXES and PEARLS in film.js). Colour shift: straight on, half way round, at the edge. Pearl: paint, pearl */
struct Coat { const char* name; bool pearl; uint32_t a, b, c; };
const Coat COATS[] = {
    { "CALYPSO", false, 0x5b17a6, 0x0a8f8c, 0xe8a321 }, { "SNAKE OIL", false, 0x1f9a2c, 0x0b5c74, 0x7a1fb8 }, { "BLOWTORCH", false, 0x0b49d6, 0x7a2fb0, 0xff7a12 }, { "BLACK WIDOW", false, 0x14090c, 0x6d0612, 0xff2414 },
    { "BAD BLOOD", false, 0xb30f1e, 0xa01a78, 0xf0b02e }, { "GHOUL", false, 0xb8b51c, 0x1c8f3c, 0x0d4fb0 }, { "COTTON CANDY", false, 0xe0368c, 0x8a4be0, 0x22b8d8 }, { "DEAD SEA", false, 0x0d7f86, 0x1b3fc4, 0xa12bd0 },
    { "BONE", true, 0xefe9df, 0xe0a83a, 0xe0a83a }, { "GHOST", true, 0xeef1f4, 0x4a9dff, 0x4a9dff }, { "BLACK ICE", true, 0x0b0d12, 0x2f8cff, 0x2f8cff }, { "ROSE", true, 0x7d0f2a, 0xff6ab0, 0xff6ab0 },
    { "VENOM", true, 0x0f3d1c, 0xb6f03c, 0xb6f03c }, { "BRUISE", true, 0x2a1550, 0xe05ad0, 0xe05ad0 }, { "EMBER", true, 0x3a0b06, 0xff8a2a, 0xff8a2a }, { "TIDE", true, 0x0d3b66, 0x4ff0d8, 0x4ff0d8 } };
constexpr int N = (int)(sizeof COATS / sizeof *COATS); constexpr uint32_t ROWS = TM_DESIGN_CARS;
/* the disc's cars that take paint: 900 + row, folder under cars/, how their files begin */
const struct { uint8_t row; const char *folder, *pre; } DISC[] = { { 0, "cab", "cab" }, { 1, "crimson", "crm" }, { 2, "grim", "grm" }, { 4, "tankcar", "tnk" }, { 5, "sweet", "swt" }, { 8, "towtruck", "tow" }, { 9, "semi", "sem" }, { 10, "muscle", "mus" },
    { 12, "suv", "suv" }, { 13, "teranova", "ter" }, { 14, "classic", "cls" }, { 15, "esport", "esp" }, { 17, "ambu", "amb" }, { 18, "commvan", "van" }, { 19, "hearse", "hrs" }, { 21, "axel", "axl" }, { 24, "helia", "hel" } };

struct Dll { cdz_coat_fn coat; cdz_free_file_fn free_file; cdz_pictures_fn pictures; cdz_free_fn free; bool good; };
const Dll& dll()
{
    static const Dll d = [] { Dll x = {}; const char* off = getenv("TM_READY_COATS"); const HMODULE m = LoadLibraryExW(L"calypso_designs.dll", nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
        if (m) { x.coat = (cdz_coat_fn)GetProcAddress(m, "cdz_coat"); x.free_file = (cdz_free_file_fn)GetProcAddress(m, "cdz_free_file"); x.pictures = (cdz_pictures_fn)GetProcAddress(m, "cdz_pictures"); x.free = (cdz_free_fn)GetProcAddress(m, "cdz_free"); }
        x.good = !(off && off[0] == '0') && x.coat && x.free_file && x.pictures && x.free; if (!x.good) fprintf(stderr, "[design] no ready coats (%s)\n", off && off[0] == '0' ? "switched off" : "calypso_designs.dll is missing or older"); return x; }();
    return d;
}

std::mutex s_lock;      /* everything below; the maker holds it only to look and to write down */
struct Source { int state; std::string colr, prot; uint32_t sum; } s_source[ROWS];      /* state 1: both paint files are here, -1: not */
std::unordered_map<int, int> s_state;      /* 1: its files are here, -1: they cannot be made */
std::vector<int> s_want; HANDLE s_wake;      /* the newest last: that one is on the screen */

const Source* source(uint32_t veh)      /* with the lock */
{
    const uint32_t row = veh - 900u; if (row >= ROWS || !dll().good) return nullptr;
    Source& s = s_source[row]; if (s.state) return s.state > 0 ? &s : nullptr;
    const char *folder = nullptr, *pre = nullptr; for (const auto& d : DISC) if (d.row == row) { folder = d.folder; pre = d.pre; }
    if (!folder) { const TmNewCar* c = tm_newcar_there(veh) ? tm_newcar(veh) : nullptr; if (!c) return nullptr; folder = c->file; pre = c->pre; }
    uint32_t sum = 2166136261u; const auto add = [&](const void* p, size_t n) { for (size_t i = 0; i < n; i++) sum = (sum ^ ((const uint8_t*)p)[i]) * 16777619u; }; s.state = 1;
    for (int i = 0; i < 2; i++) {
        char guest[128], host[1100] = ""; snprintf(guest, sizeof guest, "/dev_bdvd/PS3_GAME/USRDIR/cars/%s/%s_%s.rtt", folder, pre, i ? "prot" : "colr"); ppu_fs_host_path(host, sizeof host, guest);
        WIN32_FILE_ATTRIBUTE_DATA a = {}; if (!GetFileAttributesExA(host, GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow < 128u + 1048576u || a.nFileSizeLow > 8u << 20) s.state = -1;
        add(host, strlen(host)); add(&a.nFileSizeLow, 4); add(&a.ftLastWriteTime, 8); (i ? s.prot : s.colr) = host; }
    s.sum = sum; return s.state > 0 ? &s : nullptr;
}
bool split(int number, uint32_t& veh, int& which) { const int k = number - TM_COATS; veh = 900u + (uint32_t)(k / 100); which = k % 100; return k >= 0 && veh < 900u + ROWS && which < N; }
uint8_t stored(uint32_t seen)      /* as the game keeps a colour: half as bright (cdz/src/lib.rs) */
{ const double v = seen / 255.0, l = 0.5 * (v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4)); return (uint8_t)(255.0 * (l <= 0.0031308 ? l * 12.92 : 1.055 * pow(l, 1.0 / 2.4) - 0.055) + 0.5); }

/* ---- making one ---- */
std::string whole(const std::string& path) { std::string s; if (FILE* f = fopen(path.c_str(), "rb")) { fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET); s.resize(n > 0 && n <= 8 << 20 ? (size_t)n : 0); if (fread(s.data(), 1, s.size(), f) != s.size()) s.clear(); fclose(f); } return s; }
bool put(const std::string& path, const void* a, size_t na, const void* b, size_t nb)      /* beside it first: a file with this name is whole */
{
    const std::string t = path + ".new"; FILE* f = fopen(t.c_str(), "wb"); if (!f) return false;
    bool good = fwrite(a, 1, na, f) == na && fwrite(b, 1, nb, f) == nb; good &= !fclose(f); if (good) good = MoveFileExA(t.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; if (!good) DeleteFileA(t.c_str()); return good;
}
bool dds(const std::string& path, uint32_t w, const uint8_t* d, uint32_t n, uint32_t sheets = 1u)      /* BC7, sheet after sheet, all mips (bake.js) */
{
    uint32_t h[37] = { 0x20534444u, 124u, 0x000A1007u, w, w, (w / 4u) * (w / 4u) * 16u, 1u }; for (uint32_t k = w; k; k >>= 1) h[7]++;
    h[19] = 32u; h[20] = 4u; h[21] = 0x30315844u; h[27] = 0x401008u; h[32] = 98u; h[33] = 3u; h[35] = sheets; return put(path, h, sizeof h, d, n);
}
bool make(int number)
{
    TmDesign d; uint32_t veh; int which; std::string colr, prot; if (!split(number, veh, which) || !tm_coat(number, &d)) return false;
    const auto there = [](const std::string& p) { WIN32_FILE_ATTRIBUTE_DATA a; return GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow > 148u; }; if (there(d.colour) && there(d.finish) && there(d.cdz)) return true;
    { std::lock_guard<std::mutex> g(s_lock); const Source* s = source(veh); if (!s) return false; colr = s->colr; prot = s->prot; }
    const ULONGLONG t = GetTickCount64(); const Coat& k = COATS[which]; uint8_t c[9]; for (int i = 0; i < 9; i++) c[i] = (uint8_t)((i < 3 ? k.a : i < 6 ? k.b : k.c) >> (16 - i % 3 * 8));
    const std::string a = whole(colr), p = whole(prot); uint8_t* file = nullptr; uint32_t n = 0; cdz_pics pics = {}; const char* why = "the car's paint files are not as they should be"; bool good = false;
    if (dll().coat((const uint8_t*)a.data(), (uint32_t)a.size(), (const uint8_t*)p.data(), (uint32_t)p.size(), (uint16_t)veh, k.pearl, c, &file, &n)) {
        if (dll().pictures(file, n, 0, &pics)) {
            const std::string root = tm_root() + "designs"; CreateDirectoryA(root.c_str(), nullptr); CreateDirectoryA((root + "\\coats").c_str(), nullptr);
            good = pics.sheets == 1 && dds(d.colour, pics.w, pics.colour, pics.colour_len) && dds(d.finish, pics.fw, pics.finish, pics.finish_len) && put(d.cdz, file, n, "", 0); why = "designs\\coats\\ cannot be written"; dll().free(&pics); }
        dll().free_file(file, n); }
    if (good) fprintf(stderr, "[design] ready coat %s for car %u: %u KB for the others, %llu ms\n", d.name, veh, n >> 10, GetTickCount64() - t); else fprintf(stderr, "[design] ready coat %s for car %u: %s\n", d.name, veh, why);
    return good;
}
void tidy()      /* what nobody wears and is older than a day, and what a stopped game has left */
{
    const std::string dir = tm_root() + "designs\\coats\\"; WIN32_FIND_DATAA f; FILETIME now; GetSystemTimeAsFileTime(&now); const HANDLE h = FindFirstFileA((dir + "*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        const auto t = [](const FILETIME& x) { return (uint64_t)x.dwHighDateTime << 32 | x.dwLowDateTime; }; if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || t(now) < t(f.ftLastWriteTime) + 864000000000ull) continue;
        unsigned veh = 0, which = 0; bool worn = false; TmDesign d; if (sscanf(f.cFileName, "%u_%u_", &veh, &which) != 2 || veh < 900u || veh >= 900u + ROWS || which >= (unsigned)N) continue;
        const int number = TM_COATS + 100 * (int)(veh - 900u) + (int)which; for (int pad = 0; pad < 4; pad++) worn |= tm_design_for(pad, veh) == number;
        if (!worn || !tm_coat(number, &d) || (dir + f.cFileName != d.colour && dir + f.cFileName != d.finish && dir + f.cFileName != d.cdz)) DeleteFileA((dir + f.cFileName).c_str());
    } while (FindNextFileA(h, &f)); FindClose(h);
}
DWORD WINAPI maker(void*)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); tidy();      /* before the first is made: an old one that is wanted again must not go from under the car */
    for (;;) {
        int n = 0; { std::lock_guard<std::mutex> g(s_lock); if (!s_want.empty()) { n = s_want.back(); s_want.pop_back(); } }
        if (n) { const bool good = make(n); std::lock_guard<std::mutex> g(s_lock); s_state[n] = good ? 1 : -1; }
        else WaitForSingleObject(s_wake, INFINITE);
    }
}
}   // namespace

/* A paint job out of the launcher's Showcase comes as the one small file (.cdz) that other players get, too: its two pictures are made here, by the same reader that makes theirs, so he sees what they see. Half a second; the store's own thread. */
bool tm_design_make(const TmDesign& d)
{
    const ULONGLONG t = GetTickCount64(); const std::string file = whole(d.cdz); cdz_pics p = {}; const char* why = "calypso_designs.dll is missing"; bool good = false;
    if (dll().pictures && dll().free) {
        why = "its file is damaged";
        if (!file.empty() && dll().pictures((const uint8_t*)file.data(), (uint32_t)file.size(), 0, &p)) {
            const uint32_t s = p.sheets, fs = p.look[9] == 2 ? 3u * s : s; const uint8_t* fin = p.finish; uint32_t fw = p.fw, fn = p.finish_len; std::vector<uint8_t> flat;
            if (fw < 64u && fn >= 16u * fs) {      /* the same finish on the whole car: one block. The renderer takes nothing below 64 */
                constexpr uint32_t BLOCKS = 256u + 64u + 16u + 4u + 3u; flat.resize((size_t)BLOCKS * 16u * fs); for (uint32_t i = 0; i < fs; i++) for (uint32_t k = 0; k < BLOCKS; k++) memcpy(&flat[((size_t)i * BLOCKS + k) * 16u], p.finish + (size_t)i * (fn / fs), 16);
                fw = 64u; fin = flat.data(); fn = (uint32_t)flat.size(); }
            if (p.vehicle != d.car || memcmp(p.look, d.look, 16)) why = "its file is for another car or another paint";
            else { good = dds(d.colour, p.w, p.colour, p.colour_len, s) && dds(d.finish, fw, fin, fn, fs); why = "designs\\ cannot be written"; }
            dll().free(&p); } }
    if (good) fprintf(stderr, "[design] own: design %d %s: its pictures are made, %llu ms\n", d.number, d.name, GetTickCount64() - t); else fprintf(stderr, "[design] own: design %d %s: no pictures, %s\n", d.number, d.name, why);
    return good;
}

int tm_coats_of(uint32_t veh) { std::lock_guard<std::mutex> g(s_lock); return source(veh) ? N : 0; }
bool tm_coats_any(void) { return dll().good; }
bool tm_coat(int number, TmDesign* out)
{
    uint32_t veh; int which; if (!split(number, veh, which)) return false;
    char at[64]; { std::lock_guard<std::mutex> g(s_lock); const Source* s = source(veh); const auto it = s_state.find(number); if (!s || (it != s_state.end() && it->second < 0)) return false; snprintf(at, sizeof at, "designs\\coats\\%u_%02d_%08x", veh, which, s->sum); }
    if (!out) return true;
    const Coat& c = COATS[which]; TmDesign& d = *out; d = {}; d.number = number; d.car = veh; snprintf(d.name, sizeof d.name, "%s", c.name);
    static const uint8_t look[10] = { 128, 77, 175, 128, 0, 0, 0, 0, 46, 1 }; memcpy(d.look, look, sizeof look);      /* as in the file, coat.rs */
    for (int i = 0; i < 3; i++) { const int to = 16 - 8 * i; d.k1[i] = stored(c.a >> to & 0xFFu); d.k2[i] = 0xFF; d.wheel[i] = 0xAA; d.look[10 + i] = (uint8_t)(c.b >> to); d.look[13 + i] = (uint8_t)(c.c >> to); }
    const std::string b = tm_root() + at; d.colour = b + "_colour.dds"; d.finish = b + "_finish.dds"; d.cdz = b + ".cdz"; return true;
}
int tm_design_ready(int design)
{
    uint32_t veh; int which; if (design < TM_COATS || !split(design, veh, which)) return 1;
    std::lock_guard<std::mutex> g(s_lock); if (const auto it = s_state.find(design); it != s_state.end()) return it->second;
    if (std::find(s_want.begin(), s_want.end(), design) == s_want.end()) {      /* asked every frame while a car shows it: what was turned past falls out, and comes again if it is wanted after all */
        if (s_want.size() >= 6u) s_want.erase(s_want.begin()); s_want.push_back(design);
        if (!s_wake) { s_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (const HANDLE h = CreateThread(nullptr, 0, maker, nullptr, 0, nullptr)) CloseHandle(h); } SetEvent(s_wake); }
    return 0;
}

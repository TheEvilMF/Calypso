// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The cars of everybody else as their owners see them. BCUS98106 1.06.
 *
 * The disc has every car twice: cars/<name>.psarc for the player at this PC, rcars/<name>.psarc for all others and for everybody in split screen: a lighter body with half the picture, no relief, plain
 * wheels, and here and there a side that is not the owner's (Sweet Tooth's menu board and rear panel). So a car, and a paint job, looked different on the others' screens.
 * The setup makes one of the two (root tools/othercars): <Calypso>\othercars\<name>.psarc, the full car with the disc's light one behind it for far away. Here it is given to the game when it asks for
 * rcars/<name>.psarc. It needs 9.5 MB, the game's place for such a car has 3.6: the places (15, with 18 cars 17) get their main part anew in memory no console had (the video part stays).
 * othercars.stamp, written last: a head line, "<name>.psarc <length>" for each file, "END <lines>". Only whole files count; a car without one looks as on the console. A mod's file is left alone.
 * TM_FULL_CARS=0: all as on the console. TM_OTHERCARS_DIR: another folder than othercars\ beside or above the program.
 */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_fullcars.h"
namespace fs = std::filesystem;
extern "C" { extern void (*ppu_fs_path_hook)(const char* guest, char* host, size_t cap); int32_t cellGcmMapEaIoAddress(uint32_t ea, uint32_t io, uint32_t size); }

namespace {
/* AT: free in this title (the runtime keeps 0x50000000..0x58000000 for itself and does not use it); offset for the RSX = address - 0x40000000, as everywhere in this title. The end has to stay below 0x60000000: the RSX
 * calls a list of commands by 29 bits of its offset, and a car whose lists lie at 0x20000000 or above has wheels and people but no body (seen with 18 cars: the place at 0x60400000). */
constexpr uint32_t AT = 0x50800000u, MAIN = 0x700000u, PLACES = TM_DRIVERS - 1u, END = AT + PLACES * MAIN, PAGER = 0x00F481F8u, THEIRS = 0x119999u /* the console's main part of such a place */;
static_assert(END <= 0x58000000u);
constexpr uint32_t B_NEXT = 4u, B_MAIN = 0x3C0u, B_OWN = 0x40Cu;
std::unordered_map<std::string, std::string> s_files; void (*s_next)(const char*, char*, size_t); bool s_on, s_room;

bool ours(uint32_t bin) { const uint32_t a = vm_read32(bin + B_MAIN); return a >= AT && a < END; }
template <class F> void bins(F&& f) { if (const uint32_t p = vm_read32(PAGER)) for (const uint32_t list : { p + 0x18u + 4u, p + 0x18u + 0xCu }) { uint32_t b = vm_read32(list); for (int i = 0; b && i < 32; i++, b = vm_read32(b + B_NEXT)) f(b); } }
bool room()
{
    static bool tried; if (tried) return s_room; tried = true;
#ifdef _WIN32
    for (uint64_t a = AT; a < END; ) { MEMORY_BASIC_INFORMATION m{}; if (!VirtualQuery(vm_base + a, &m, sizeof m)) return false; if (m.State == MEM_COMMIT) { fprintf(stderr, "[fullcars] somebody has the memory at 0x%08X: the others' cars stay as on the console\n", (unsigned)a); return false; } a = (uint64_t)((uint8_t*)m.BaseAddress + m.RegionSize - vm_base); }
    if (!VirtualAlloc(vm_base + AT, END - AT, MEM_COMMIT, PAGE_READWRITE)) { fprintf(stderr, "[fullcars] no memory: the others' cars stay as on the console\n"); return false; }      /* at once: files are read straight into it */
#endif
    if (cellGcmMapEaIoAddress(AT, AT - 0x40000000u, END - AT) != 0) { fprintf(stderr, "[fullcars] no memory: the others' cars stay as on the console\n"); return false; }
    return s_room = true;
}
/* The title finds the archive an address belongs to in a list sorted by address (3B559C). It expects every car inside the memory of globals.psarc and cuts that entry in two around it (3B500C); a car that lies
 * behind everything it files in the wrong order and does not find again. So our memory gets such an entry as well, of the same owner: cars cut it and leave it whole again (3B537C) as they do with the title's own. */
void listed()
{
    constexpr uint32_t POOL = 0x01729308u, MOST = 60u; const uint32_t n = vm_read8(POOL + 0x310u); uint32_t theirs = 0, owner = 0; auto at = [](uint32_t i, uint32_t k) { return POOL + 0x10u + 12u * i + 4u * k; };
    bins([&](uint32_t b) { if (!theirs && !ours(b)) theirs = vm_read32(b + B_MAIN); });
    for (uint32_t i = 0; i < n; i++) { const uint32_t from = vm_read32(at(i, 1)), to = vm_read32(at(i, 2)); if (from >= AT && from < END) return; if (theirs >= from && theirs < to) owner = vm_read32(at(i, 0)); }
    if (!n || n >= MOST) return; if (!owner) owner = vm_read32(at(n - 1u, 0));
    vm_write32(at(n, 0), owner); vm_write32(at(n, 1), AT); vm_write32(at(n, 2), END - 1u); vm_write8(POOL + 0x310u, (uint8_t)(n + 1u));
}
/* The same for places of the title's own kind that lie outside globals.psarc: 16 and 17 with 18 people (tm_eighteen_cars.cpp has their memory from another stack). Without an entry a car there was filed in the wrong order,
 * and when the search missed it, it was built without its data: number 0, 50 health, the default sounds. One entry for each such place, in its order by address, while an empty place still tells whose memory it is. */
void places_listed()
{
    constexpr uint32_t POOL = 0x01729308u, MOST = 60u; auto at = [](uint32_t i, uint32_t k) { return POOL + 0x10u + 12u * i + 4u * k; }; auto count = [] { return (uint32_t)vm_read8(POOL + 0x310u); };
    auto entry = [&](uint32_t a) { const uint32_t n = count(); for (uint32_t i = 0; i < n; i++) if (a >= vm_read32(at(i, 1)) && a < vm_read32(at(i, 2))) return i; return n; };
    uint32_t owner = 0, out[4], outs = 0;
    bins([&](uint32_t b) {
        const uint32_t s = b + B_MAIN, base = vm_read32(s), low = (base + 3u) & ~3u, i = base ? entry(base) : 0; if (!base || ours(b)) return;
        if (i == count()) { if (outs < 4) out[outs++] = s; } else if (!owner && vm_read32(s + 4u) == low + 4u && vm_read32(s + 8u) == low) owner = vm_read32(at(i, 0)); });
    if (!outs || !owner) return;
    for (uint32_t k = 0; k < outs; k++) {
        const uint32_t n = count(), from = vm_read32(out[k]), to = vm_read32(out[k] + 0xCu); if (n >= MOST || to <= from) return;
        uint32_t i = n; for (; i && vm_read32(at(i - 1u, 1)) > from; i--) for (uint32_t w = 0; w < 3; w++) vm_write32(at(i, w), vm_read32(at(i - 1u, w)));
        vm_write32(at(i, 0), owner); vm_write32(at(i, 1), from); vm_write32(at(i, 2), to); vm_write8(POOL + 0x310u, (uint8_t)(n + 1u));
        static int said; if (said++ < 8) { fprintf(stderr, "[fullcars] the place for a car at 0x%08X is in the list of archives now (entry %u of %u)\n", from, i, n + 1u); fflush(stderr); }
    }
}
/* The place that is being filled gets its large main part: asked when the archive is opened, before the loader (36C714) takes the first byte of it. The places are made anew for every match, behind the first
 * cars' requests. The game never gives such memory back piece by piece, a place is only marked as empty (4ED8AC), so what it had lies idle. */
void enlarge(uint32_t bin)
{
    const uint32_t s = bin + B_MAIN, base = vm_read32(s), low = (base + 3u) & ~3u;
    if (!base || vm_read8(bin + B_OWN) || vm_read32(s + 0xCu) - base != THEIRS || vm_read32(s + 4u) != low + 4u || vm_read32(s + 8u) != low || vm_read32(s + 0x10u) != vm_read32(s + 0x14u)) return;      /* the player's, a boss's, or something is in it */
    uint32_t used = 0, k = 0; bins([&](uint32_t b) { if (ours(b)) used |= 1u << (vm_read32(b + B_MAIN) - AT) / MAIN; }); while (k < PLACES && used >> k & 1u) k++; if (k == PLACES) return;
    const uint32_t a = AT + k * MAIN, top = a + MAIN - 4u;      /* as 4ED9FC and 4ED8AC leave an empty one: a mark at each end */
    vm_write32(a, 0); vm_write32(top, 0); vm_write32(s, a); vm_write32(s + 0xCu, a + MAIN); vm_write32(s + 8u, a); vm_write32(s + 4u, a + 4u); vm_write32(s + 0x14u, top); vm_write32(s + 0x10u, top);
}
std::string text_of(const fs::path& p) { try { return p.generic_string(); } catch (...) { return {}; } }
fs::path folder()
{
    fs::path at; std::error_code ec;
#ifdef _WIN32
    if (const wchar_t* e = _wgetenv(L"TM_OTHERCARS_DIR"); e && *e) return fs::path(e);
    wchar_t exe[2048]; const DWORD n = GetModuleFileNameW(nullptr, exe, 2048); if (n && n < 2048) at = fs::path(exe).parent_path();
#else
    if (const char* e = getenv("TM_OTHERCARS_DIR"); e && *e) return fs::path(e);
    at = fs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
    for (int i = 0; i < 5 && !at.empty(); i++, at = at.parent_path()) { if (fs::is_regular_file(at / "othercars" / "othercars.stamp", ec)) return at / "othercars"; if (at == at.root_path()) break; }
    return {};
}
void on_path(const char* guest, char* host, size_t cap)
{
    const char* u = strstr(guest, "/USRDIR/rcars/"); const uint32_t pager = u && s_room ? vm_read32(PAGER) : 0, bin = pager ? vm_read32(pager + 0x28u) : 0;      /* the place that is being filled */
    if (bin && !strstr(host, "/mods/") && !strstr(host, "\\mods\\")) {
        std::string name; for (u += 14; *u; u++) name += *u >= 'A' && *u <= 'Z' ? (char)(*u + 32) : *u;
        const char* what = nullptr;
        if (const auto it = s_files.find(name); it != s_files.end()) {
            if (!ours(bin)) enlarge(bin);
            if (ours(bin)) { snprintf(host, cap, "%s", it->second.c_str()); what = "the full car"; }
            else if (vm_read8(bin + B_OWN)) {      /* split screen: the first player sits in the large place of the player at this PC, and the car made for it fits */
                std::string full = host; std::error_code ec; const size_t at = full.rfind("rcars"); if (at != std::string::npos) full.erase(at, 1); if (at != std::string::npos && fs::is_regular_file(fs::path(full), ec)) { snprintf(host, cap, "%s", full.c_str()); what = "the player's own model"; } }
        }
        static int said; static uint32_t last; if (const uint32_t now = vm_read32(bin + B_MAIN) ^ (uint32_t)std::hash<std::string>()(name); now != last && said++ < 200) { last = now; fprintf(stderr, "[fullcars] %s: %s (at 0x%08X)\n", name.c_str(), what ? what : "as on the console", vm_read32(bin + B_MAIN)); fflush(stderr); }      /* each file is asked for four times */
    }
    if (s_next) s_next(guest, host, cap);
}
}   // namespace

void tm_fullcars_install(void)
{
    if (const char* e = getenv("TM_FULL_CARS"); e && *e == '0') { fprintf(stderr, "[fullcars] off: the others' cars as on the console\n"); return; }
    const fs::path dir = folder(); if (dir.empty()) return;
    std::ifstream f(dir / "othercars.stamp"); std::string line; int n = 0, end = -1; std::error_code ec; if (!std::getline(f, line) || line.rfind("CALYPSO OTHER CARS 1", 0)) { fprintf(stderr, "[fullcars] left out: the files belong to another version\n"); return; }
    while (std::getline(f, line)) {
        std::istringstream s(line); std::string name; uint64_t len = 0; if (!(s >> name >> len)) break; if (name == "END") { end = (int)len; break; } n++;
        const uintmax_t is = fs::file_size(dir / name, ec); const std::string host = text_of(dir / name); if (ec || is != len || host.empty()) fprintf(stderr, "[fullcars] %s left out: missing or not whole\n", name.c_str()); else s_files.emplace(name, host); }
    if (end != n) { fprintf(stderr, "[fullcars] left out: the list of the files is not whole\n"); s_files.clear(); return; }
    if (s_files.empty()) return;
    s_on = true; s_next = ppu_fs_path_hook; ppu_fs_path_hook = on_path; fprintf(stderr, "[fullcars] %zu cars look to others as to their owners (TM_FULL_CARS=0: as on the console)\n", s_files.size()); fflush(stderr);
}
void tm_fullcars_room(void) { if (!vm_read32(PAGER)) return; places_listed(); if (s_on && room()) listed(); }
/* Paint was ordered for this picture (CBBF0): in full size only for the one player at the PC. With the wrong size nothing is painted at all, so a 1024 one gets the full one. */
bool tm_fullcars_on(void) { return s_on; }
void tm_fullcars_paint(uint32_t mixer, uint32_t tex)
{
    const uint32_t n = vm_read32(mixer + 0x14B8u), e = mixer + 40u * (n - 1u);
    if (n && n < 64u && vm_read32(e + 0x568u) == tex) vm_write32(e + 0x574u, 1u);
}

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The program's files, for the server: he lets nobody play with others whose game is changed. Offline everything goes, and nothing is read.
 *
 * Eight kinds, in the order of np_files_t: exe (this program), code (the game's code file; none in our own builds), program (the PS3's), cars (the new cars), data (the game's data, tm_files_table.h);
 * memory (is our code still what it was at the start), switches (a test's switch is set in a player's program), extra (a DLL that is not ours). The server knows the right sums and says which kinds
 * count (server/src/files.rs); here nobody judges. It is no wall: who builds his own Calypso can let it say what he likes.
 *
 * One thread of the lowest priority does it all, in matches, too: it takes no lock of the network (np_vlan.h says which functions have none), and writes no file with its own. exe and program are read at the start, cars and data (3.4 GB) once, while the menus are up and never in a match; later only what is another file than
 * then (cache\files.txt). The code in memory goes round while the server is there, a quarter of a MB twenty times a second.
 * changed.txt beside Calypso.exe tells the launcher what the server did not like: the version, then "<kind> <path>" a line (launcher/Services/GameFiles.cs).
 * Tests, our own builds only: TM_FILES_TEST=exe|code|program|cars|data|memory|switches|extra[,..][,late]   these are changed; late: from the first match on.
 */
#include "tm_files.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "tm_files_sums.h"
#include "tm_gamefile.h"
#include "tm_newcars_set.h"
#include "tm_test_env.h"
#include "tm_version.h"
#include "np_vlan.h"
#include "ps3emu/ps3_write_safely.h"
void tm_notice(const char* text);                   /* tm_notice.cpp */
std::string tm_root(void);                          /* the folder of Calypso.exe, with \ at the end */
std::filesystem::path tm_newcars_folder(void);      /* tm_newcars.cpp: where this program takes them from; empty: nowhere */
extern "C" const char* ppu_vfs_root;

namespace {
enum { EXE, CODE, PROGRAM, CARS, DATA, MEMORY, SWITCHES, EXTRA, KINDS, SUMS = 5 };
const char* const k_name[KINDS] = { "exe", "code", "program", "cars", "data", "memory", "switches", "extra" };
using Ms = ULONGLONG;

/* Left alone at the end: the thread still works when the program ends. */
struct State {
    std::mutex mx; np_files_t say; std::vector<std::string> data;      /* what the server hears; which of the game's data are changed */
    TmSums sums; std::wstring eboot; int fails[SUMS] = {}; Ms due[SUMS] = {};      /* the thread's */
    struct Range { const uint8_t* at; size_t size; uint8_t sum[32]; }; std::vector<Range> code; BCRYPT_HASH_HANDLE hash = nullptr; size_t range = 0, pos = 0; Ms step = 0;
    std::string said; Ms looked = 0, joined = 0; bool kept = true;     /* changed.txt */
};
State& S = *new State;
std::atomic<bool> s_menus{false}, s_late{false}; bool s_on;
uint8_t s_test; bool s_test_late;

/* What no player's game is started with. A list of the forbidden ones, not of the allowed: one we do not know keeps nobody out. The launcher takes the same ones away (GameLauncher.cs, ClearedVars); it sets TM_MODS, TM_BALANCE and TM_PC_TOOL itself. */
bool test_switches()
{
    static const char* const one[] = { "TM_GAME_FILE", "TM_POKE32", "TM_NEWCARS_DIR", "TM_OTHERCARS_DIR", "TM_NEWCAR", "TM_NEWCAR_BOTS", "TM_SLAM_TEST", "TM_MINION_TEST", "TM_PHYS_DT", "TM_VBLANK_HZ", "TM_FLIP_HZ", "TM_THROTTLE", "TM_RATE", "TM_CRANE",
        "TM_TALON", "TM_MASH", "TM_AIM_ARC", "TM_NET_CHECK", "TM_FULL_CARS", "TM_HANG_CMD", "TM_TOOLS", "TM_TEST_ROOM", "TM_TEST_WATCH", "TM_FILES_TEST", "TM_WATCH", "TM_NAME_LIE", "TM_CHEAT_TEST", "TM_SKY", "TM_SKY_SOUND_LOG", "TM_SKY_SOUND_OUT", "TM_SKY_LIVE", "LD_EVIL_SHADERS", "PS3_NET_PC" };
    static const char* const like[] = { "TM_JOIN_", "TM_DOOR", "TM_WATCH_", "TM_E18_", "TM_REPORT", "TM_CAGE", "TM_LOCK", "LD_WX_" }; bool any = false; const auto say = [&](const std::string& n) { any = true; fprintf(stderr, "[files] a test's switch is set: %s\n", n.c_str()); };
    for (const char* n : one) if (const char* e = getenv(n); e && *e) say(n);
    for (char** e = _environ; e && *e; e++) { const char* q = strchr(*e, '='); if (q && q[1]) for (const char* l : like) if (!_strnicmp(*e, l, strlen(l))) say(std::string(*e, (size_t)(q - *e))); }
    return any;
}

void answer(np_files_t* out)      /* the server's thread */
{
    { std::lock_guard<std::mutex> g(S.mx); *out = S.say; }
    if (s_test && (!s_test_late || s_late)) for (int k = 0; k < KINDS; k++) if (s_test >> k & 1) { if (k < SUMS && out->state[k] == TM_FILE_SUM) out->sum[k][0] ^= 1; else out->state[k] = TM_FILE_CHANGED; }
}
void set(int k, uint8_t state, const uint8_t* sum = nullptr)
{
    { std::lock_guard<std::mutex> g(S.mx); S.say.state[k] = state; if (k < SUMS) { if (sum && (state == TM_FILE_SUM || state == TM_FILE_ODD)) memcpy(S.say.sum[k], sum, 32); else memset(S.say.sum[k], 0, 32); } }
    np_vlan_files_again();
}
std::string say(int k)      /* for the log */
{
    static const char* const w[] = { "", "none", "cannot be read", "?", "odd", "CHANGED" }; const uint8_t s = S.say.state[k]; char b[24]; if (s != TM_FILE_SUM && s != TM_FILE_ODD) return std::string(k_name[k]) + ' ' + w[s < 6 ? s : 3];
    snprintf(b, sizeof b, " %02x%02x%02x%02x%s", S.say.sum[k][0], S.say.sum[k][1], S.say.sum[k][2], S.say.sum[k][3], s ? " (odd)" : ""); return k_name[k] + std::string(b);
}

/* ---- our code in memory ---- */
bool online() { return np_vlan_state() == NP_VLAN_JOINED; }
void code_ranges()
{
    const uint8_t* exe = (const uint8_t*)GetModuleHandleW(nullptr); const auto* nt = (const IMAGE_NT_HEADERS*)(exe + ((const IMAGE_DOS_HEADER*)exe)->e_lfanew); const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) if (s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE && !(s[i].Characteristics & IMAGE_SCN_MEM_WRITE)) S.code.push_back({ exe + s[i].VirtualAddress, s[i].Misc.VirtualSize, {} });
    if (tm_game_code_lo) S.code.push_back({ (const uint8_t*)tm_game_code_lo, tm_game_code_hi - tm_game_code_lo, {} });
    for (auto& r : S.code) if (!tm_sha256(r.at, r.size, r.sum)) { S.code.clear(); return; }
}
void code_step(Ms t)
{
    if (S.code.empty() || t < S.step || !online()) return; S.step = t + 50; auto& r = S.code[S.range]; constexpr size_t PIECE = 256 * 1024;
    if (!S.hash && BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &S.hash, nullptr, 0, nullptr, 0, 0) < 0) { S.hash = nullptr; return; }
    const size_t n = r.size - S.pos < PIECE ? r.size - S.pos : PIECE; const bool ok = BCryptHashData(S.hash, (PUCHAR)(r.at + S.pos), (ULONG)n, 0) >= 0; S.pos += n; if (ok && S.pos < r.size) return;
    uint8_t sum[32]; const bool other = ok && BCryptFinishHash(S.hash, sum, 32, 0) >= 0 && memcmp(sum, r.sum, 32); BCryptDestroyHash(S.hash); S.hash = nullptr; S.pos = 0; S.range = (S.range + 1) % S.code.size();
    if (other) { fprintf(stderr, "[files] changed: memory\n"); S.code.clear(); set(MEMORY, TM_FILE_CHANGED); }
}

/* ---- DLLs: ours are not the ones of engine\release.json, or one lies in Calypso's folder that is not in it. The upscalers' makers' and drivers' are left alone ---- */
void extra()
{
    if (!g_tm_gameface) return; wchar_t b[2048]; const DWORD n = GetModuleFileNameW(nullptr, b, 2048); if (!n || n >= 2048) return; std::wstring dir(b, n); dir.resize(dir.find_last_of(L'\\')); const std::wstring root = dir.substr(0, dir.find_last_of(L'\\') + 1);
    const std::string list = [&] { std::string s; if (FILE* f = _wfopen((dir + L"\\release.json").c_str(), L"rb")) { char t[4096]; for (size_t k; (k = fread(t, 1, sizeof t, f)) > 0;) s.append(t, k); fclose(f); } return s; }(); if (list.empty()) return;
    std::string bad; char hex[65];
    for (const char* own : { "calypso_at3.dll", "calypso_designs.dll" }) { const size_t p = list.find("\"engine/" + std::string(own) + '"'); uint8_t sum[32]; if (p == list.npos || tm_sum_file(dir + L'\\' + std::wstring(own, own + strlen(own)), sum) != TM_FILE_SUM) continue;
        for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", sum[i]); if (list.compare(list.find('"', list.find('[', p)) + 1, 64, hex)) (bad += ' ') += own; }
    HMODULE m[512]; DWORD got = 0; if (K32EnumProcessModules(GetCurrentProcess(), m, sizeof m, &got)) for (DWORD i = 1; i < got / sizeof *m && i < 512; i++) {
        const DWORD k = GetModuleFileNameW(m[i], b, 2048); if (!k || k >= 2048 || k <= root.size() || _wcsnicmp(b, root.c_str(), root.size())) continue; std::string p; for (const wchar_t* q = b + root.size(); *q; q++) p += *q == L'\\' ? '/' : *q < 128 ? (char)*q : '?';
        const auto low = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c |= 32; return s; }; static const std::string all = low(list); if (all.find('"' + low(p) + '"') == all.npos) (bad += ' ') += p.substr(p.find_last_of('/') + 1); }
    if (!bad.empty()) { fprintf(stderr, "[files] changed: extra (%s )\n", bad.c_str()); set(EXTRA, TM_FILE_CHANGED); }
}

/* ---- for the launcher ---- */
void tell_launcher(Ms t)
{
    if (t < S.looked) return; S.looked = t + 250; uint32_t kinds = 0; const int is = np_vlan_files(&kinds); if (!online() || is) S.joined = 0; else if (!S.joined) S.joined = t;
    const std::string file = tm_root() + "changed.txt";
    if (is == 1) {
        const std::string root = tm_root(), id = g_tm_gameface ? g_tm_gameface->id : ""; std::string s = std::string(TM_VERSION) + "\r\n";
        { std::lock_guard<std::mutex> g(S.mx); for (int k = 0; k < KINDS; k++) if (kinds >> k & 1) {      /* not while it writes: answer() waits for this lock, and with it all that the server's thread has to do */
            if (k == DATA && !S.data.empty()) { for (const auto& d : S.data) s += "data game/disc/" + d + "\r\n"; continue; }
            s += std::string(k_name[k]) + ' ' + (k == EXE ? "engine/TwistedMetal.exe" : k == CODE ? "game/code/" + id + ".dat" : k == PROGRAM ? "game/program/EBOOT.ELF" : k == CARS ? "newcars" : k == DATA ? "game/disc" : "-") + "\r\n"; } }
        if (s != S.said) { S.said = s; S.kept = true; if (const int e = write_file_safely_to(file.c_str(), s.data(), s.size(), nullptr)) fprintf(stderr, "[files] changed.txt cannot be written (Windows error %d)\n", e); }
    } else if (S.kept && S.joined && t > S.joined + 10000) { S.kept = false; S.said.clear(); DeleteFileA(file.c_str()); }      /* the server has had time to ask, and has nothing against him */
}

/* ---- the thread ---- */
void turn() { const Ms t = GetTickCount64(); code_step(t); tell_launcher(t); }
bool may_read() { const int s = np_vlan_state(); return s_menus && s != NP_VLAN_OFF && s != NP_VLAN_NOT_YET; }
void breath() { for (;;) { turn(); if (may_read()) return; Sleep(50); } }      /* no match waits for the drive because of this */
std::wstring wide(const std::string& s) { const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w((size_t)(n > 0 ? n : 0), 0); if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
void measure(int k)
{
    uint8_t sum[32] = {}, is = TM_FILE_HELD; int files = 0; const int before = S.sums.read; const Ms t0 = GetTickCount64(); std::vector<std::string> changed;
    if (k == EXE) { wchar_t b[2048]; const DWORD n = GetModuleFileNameW(nullptr, b, 2048); if (n && n < 2048) is = tm_sum_file(std::wstring(b, n), sum); }
    else if (k == PROGRAM) is = tm_sum_program(S.eboot, sum);
    else if (k == CARS) is = tm_sum_cars(S.sums, tm_newcars_folder().wstring(), TM_NEWCARS_SET, sum, &files);
    else if (k == DATA) is = tm_sum_data(S.sums, std::filesystem::path(ppu_vfs_root).wstring(), wide(tm_root()) + L"setup\\disc.odd", sum, &files, &changed);
    if (is == TM_FILE_HELD) { static const Ms wait[] = { 5000, 30000, 60000 }; const int n = S.fails[k]++; S.due[k] = GetTickCount64() + wait[n < 2 ? n : 2]; if (!n) fprintf(stderr, "[files] %s cannot be read, again in a moment\n", k_name[k]); } else S.due[k] = ~0ull;
    if (k == DATA) { std::lock_guard<std::mutex> g(S.mx); S.data = changed; }
    set(k, is, sum); if (k != CARS && k != DATA) return;
    S.sums.keep(); if (is == TM_FILE_HELD) return;
    fprintf(stderr, "[files] %s (%d files, %d read, %.1f s)\n", say(k).c_str(), files, S.sums.read - before, (GetTickCount64() - t0) / 1000.0);
    for (size_t i = 0; i < changed.size() && i < 5; i++) fprintf(stderr, "[files] not as we know it: %s\n", changed[i].c_str());
}
void work()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); measure(EXE); measure(PROGRAM); fprintf(stderr, "[files] %s, %s, %s\n", say(EXE).c_str(), say(CODE).c_str(), say(PROGRAM).c_str());
    code_ranges(); SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);      /* the drive serves everybody else first */
    extra(); S.sums.breath = breath; S.sums.open(wide(tm_root()) + L"cache\\files.txt"); breath();
    for (Ms look = GetTickCount64() + 60000;; Sleep(50)) {
        turn(); if (!may_read()) continue; const Ms t = GetTickCount64();
        for (const int k : { EXE, PROGRAM, CARS, DATA }) if (t >= S.due[k]) { measure(k); break; }
        if (t >= look && S.say.state[EXTRA] != TM_FILE_CHANGED) { look = t + 60000; extra(); } }
}
}   // namespace

void tm_files_start(const char* eboot)
{
    const char* lan = getenv("PS3_NET_LAN"); if (!lan || !*lan || !strcmp(lan, "none")) return;      /* no online play: nothing to answer, nothing to read */
    memset(&S.say, 0, sizeof S.say); for (const int k : { EXE, PROGRAM, CARS, DATA }) S.say.state[k] = TM_FILE_LOOKING; S.eboot = wide(eboot ? eboot : "");
    if (const uint8_t* c = tm_gamefile_sum()) memcpy(S.say.sum[CODE], c, 32); else S.say.state[CODE] = TM_FILE_NONE;      /* the loader has just compared it */
    if (g_tm_gameface && test_switches()) S.say.state[SWITCHES] = TM_FILE_CHANGED;
    if (const char* e = tm_test_env("TM_FILES_TEST")) { const std::string s = "," + std::string(e) + ","; for (int k = 0; k < KINDS; k++) if (s.find("," + std::string(k_name[k]) + ",") != s.npos) s_test |= (uint8_t)(1 << k); s_test_late = s.find(",late,") != s.npos; fprintf(stderr, "[files] test: %s\n", e); }
    s_on = true; np_vlan_files_handler(answer); std::thread(work).detach();
}
void tm_files_frame(bool menus)
{
    if (!s_on) return; if (!menus && s_menus && !s_late) { s_late = true; if (s_test_late) np_vlan_files_again(); }
    s_menus = menus;
}

/* ---- the words ---- */
static const uint32_t SWITCH = 1u << SWITCHES;
static bool looking(uint32_t kinds) { std::lock_guard<std::mutex> g(S.mx); for (int k = 0; k < KINDS; k++) if (kinds >> k & 1 && S.say.state[k] == TM_FILE_LOOKING) return true; return false; }
bool tm_files_notice(void)
{
    uint32_t kinds = 0; const int is = np_vlan_files(&kinds); if (is != 1 && is != 2) return false;
    tm_notice(is == 2 ? looking(kinds) ? "Your game files are still being checked.\n\nStay in the menus for a while, then try again." : "Your game files could not be checked.\n\nA virus scanner may be in the way. Restart Calypso and try again."
        : kinds == SWITCH ? "This game was started with test switches.\n\nStart it from Calypso to play online." : "Your game files are changed.\n\nThey work offline, not online.\nClose the game: Calypso says what to do.");
    return true;
}
const char* tm_files_line(void)
{
    uint32_t kinds = 0; const int is = np_vlan_files(&kinds);
    return is == 1 ? kinds == SWITCH ? "Started with test switches." : "Your game files are changed." : is == 3 || (is == 2 && looking(kinds)) ? "Checking your game files..." : is == 2 ? "Your game files could not be checked." : nullptr;
}
#else
void tm_files_start(const char*) {}
void tm_files_frame(bool) {}
bool tm_files_notice(void) { return false; }
const char* tm_files_line(void) { return nullptr; }
#endif

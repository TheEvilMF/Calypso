// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The thread of src/tm_files.cpp without the game: it has the lowest priority and runs in matches, too, so nobody may ever wait for it. files_test.py builds and runs it. */
#include <chrono>
#include <cstdarg>
#include "../../src/tm_files.cpp"
static int bad; static void is(bool ok, const char* what, const std::string& seen = "") { printf("%-4s %s%s\n", ok ? "ok" : "BAD", what, ok || seen.empty() ? "" : ("   seen: " + seen).c_str()); bad += !ok; }
static std::atomic<int> s_verdict{ 0 }, s_writing{ 0 }, s_writes{ 0 }; static std::atomic<bool> s_locks{ false }; static std::string s_written; static np_vlan_files_fn s_fn; static std::mutex s_wm;
/* the network: tests/test_np_vlan.c holds its lock and looks who waits; here any other function of it than these is one too many, the program would not link */
extern "C" {
int  np_vlan_state(void) { return NP_VLAN_JOINED; }
int  np_vlan_files(uint32_t* kinds) { const int v = s_verdict; if (kinds) *kinds = v ? 1u << DATA | 1u << EXE : 0; return v; }
void np_vlan_files_again(void) {}
void np_vlan_files_handler(np_vlan_files_fn fn) { s_fn = fn; }
const char* ppu_vfs_root = "nowhere"; extern const tm_gameface* const g_tm_gameface = nullptr; uintptr_t tm_game_code_lo, tm_game_code_hi; const uint8_t* tm_gamefile_sum(void) { return nullptr; }
int write_file_safely_to(const char*, const void* d, size_t n, const char*) { { std::lock_guard<std::mutex> g(s_wm); s_written.assign((const char*)d, n); } s_writing = 1; Sleep(400); s_writing = 0; s_writes++; return 0; }      /* a slow drive */
}
void tm_notice(const char*) {}
std::string tm_root(void) { return ".\\"; }
std::filesystem::path tm_newcars_folder(void) { return {}; }
/* the drive */
void TmSums::open(const std::wstring&) {}
void TmSums::keep() {}
uint8_t tm_sum_file(const std::wstring&, uint8_t s[32]) { memset(s, 1, 32); return TM_FILE_SUM; }
uint8_t tm_sum_program(const std::wstring&, uint8_t s[32]) { memset(s, 2, 32); return TM_FILE_SUM; }
uint8_t tm_sum_cars(TmSums&, const std::wstring&, uint32_t, uint8_t s[32], int*) { memset(s, 3, 32); return TM_FILE_SUM; }
uint8_t tm_sum_data(TmSums&, const std::wstring&, const std::wstring&, uint8_t s[32], int*, std::vector<std::string>* c) { memset(s, 4, 32); c->push_back("PS3_GAME/USRDIR/cars/a.psarc"); return TM_FILE_SUM; }
bool tm_sha256(const void*, size_t, uint8_t s[32]) { memset(s, 0, 32); return false; }      /* the code in memory is not looked at */
template <class T> static bool until(T what, int ms) { for (int i = 0; i < ms / 5; i++) { if (what()) return true; Sleep(5); } return what(); }
int main()
{
    _putenv("PS3_NET_LAN=127.0.0.1"); tm_files_start("nothing.elf"); tm_files_frame(true); np_files_t f{};
    is(until([&] { s_fn(&f); return f.state[DATA] == TM_FILE_SUM && f.sum[DATA][0] == 4; }, 5000), "all is measured, the server gets it"); tm_files_frame(false);
    s_verdict = 1; is(until([] { return s_writing == 1; }, 3000), "changed: the launcher is told, in a match too"); const auto t = std::chrono::steady_clock::now(); s_fn(&f); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    is(s_writing == 1 && ms < 100, "the server's answer does not wait for the drive", std::to_string(ms) + " ms"); is(until([] { return s_writes == 1; }, 2000), "written");
    std::string w; { std::lock_guard<std::mutex> g(s_wm); w = s_written; } is(w == std::string(TM_VERSION) + "\r\nexe engine/TwistedMetal.exe\r\ndata game/disc/PS3_GAME/USRDIR/cars/a.psarc\r\n", "the version, then a line for each", w); Sleep(700); is(s_writes == 1, "once");
    printf(bad ? "%d BAD\n" : "all good\n", bad); fflush(stdout); _exit(bad != 0);      /* its thread still runs */
}

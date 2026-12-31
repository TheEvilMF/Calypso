// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A tool for tests: who still uses a table that has moved (18 people, tm_eighteen.h)? TM_E18_TRAP=<file>, a line for each old table: from, to (hexadecimal, without the end). While the file is there, the pages with
 * these tables are closed to everybody; whoever touches one is let through for one instruction. If he meant an old table, his function is written down, once, with the address: "[e18] old table". The file goes: all as before.
 * What Windows itself reads for another program (ReadProcessMemory) or writes for a call of ours fails on a closed page: name only tables whose pages no test looks into. Slow, and Windows only. */
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include "tm_test_env.h"
#ifdef _WIN32
#include <atomic>
#include <map>
#include <mutex>
#include <vector>
#include <windows.h>
#include "../../ps3recomp/runtime/platform/ps3_backtrace.h"
extern "C" uint8_t* vm_base;
namespace {
std::vector<std::pair<uint32_t, uint32_t>> s_old; std::vector<uint8_t> s_page(1 << 20); std::atomic<bool> s_on; std::mutex s_m; std::map<uint64_t, uint32_t> s_seen;
thread_local uint32_t t_open[4], t_n;
void shut(uint32_t page, bool on) { DWORD was; VirtualProtect(vm_base + ((size_t)page << 12), 4096, on ? PAGE_NOACCESS : PAGE_READWRITE, &was); }
LONG CALLBACK veh(EXCEPTION_POINTERS* e)
{
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    if (r->ExceptionCode == EXCEPTION_SINGLE_STEP && t_n) { while (t_n) { const uint32_t p = t_open[--t_n]; if (s_on) shut(p, true); } return EXCEPTION_CONTINUE_EXECUTION; }
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r->NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t at = r->ExceptionInformation[1], base = (uintptr_t)vm_base; if (at < base || at - base >= 0x100000000ull) return EXCEPTION_CONTINUE_SEARCH;
    const uint32_t a = (uint32_t)(at - base), p = a >> 12; if (!s_page[p]) return EXCEPTION_CONTINUE_SEARCH;
    if (s_on) for (const auto& o : s_old) if (a >= o.first && a < o.second) {
        std::lock_guard<std::mutex> l(s_m); const uint64_t ip = e->ContextRecord->Rip; if (s_seen.size() < 4000 && s_seen.emplace(ip, a).second) { char n[200]; fprintf(stderr, "[e18] old table %08X (of %08X) %s by %s\n", a, o.first, r->ExceptionInformation[0] ? "written" : "read", ps3_code_name((void*)ip, n, sizeof n)); }
        break; }
    shut(p, false); if (t_n < 4) t_open[t_n++] = p; e->ContextRecord->EFlags |= 0x100; return EXCEPTION_CONTINUE_EXECUTION;
}
void arm(const char* file)
{
    FILE* f = fopen(file, "r"); if (!f) return; unsigned a, b; std::vector<std::pair<uint32_t, uint32_t>> v; while (fscanf(f, "%x %x", &a, &b) == 2) if (a < b) v.push_back({ a, b }); fclose(f);
    if (v.empty()) return; s_old = v; for (const auto& o : v) for (uint32_t p = o.first >> 12; p <= (o.second - 1) >> 12; p++) s_page[p] = 1;
    static const bool once = AddVectoredExceptionHandler(1, veh) != nullptr; (void)once; s_on = true; unsigned n = 0; for (uint32_t p = 0; p < s_page.size(); p++) if (s_page[p]) { shut(p, true); n++; }
    fprintf(stderr, "[e18] %zu old tables in %u pages are watched\n", v.size(), n);
}
const int s_start = [] {
    const char* f = tm_test_env("TM_E18_TRAP"); if (!f || !*f) return 0;
    CreateThread(nullptr, 0, [](void* f) -> DWORD { for (;; Sleep(250)) { const bool there = GetFileAttributesA((const char*)f) != INVALID_FILE_ATTRIBUTES; if (there && !s_on) arm((const char*)f); else if (!there && s_on) {
        s_on = false; for (uint32_t p = 0; p < s_page.size(); p++) if (s_page[p]) shut(p, false); fprintf(stderr, "[e18] the old tables are open again; %zu places in the program used one\n", s_seen.size()); } } }, _strdup(f), 0, nullptr); return 1; }();
}   // namespace
#endif

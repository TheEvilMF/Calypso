// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See tm_gamefile.h. */
#include "tm_gamefile.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" void ps3_stdio_flush_crash(void);
extern "C" void ppu_set_function_table(const void* rows, const uint64_t* count, const uintptr_t* sv);      /* ppu_loader.cpp */
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>
#include "../../ps3recomp/runtime/platform/ps3_backtrace.h"

extern "C" uintptr_t tm_game_code_lo = 0, tm_game_code_hi = 0;
extern "C" void tm_door_closed(int door)
{
    fprintf(stderr, "[gamefile] %s was called before the game's code is loaded\n", g_tm_gameface ? g_tm_gameface->door[door] : "?");
    ps3_stdio_flush_crash(); fflush(nullptr); ExitProcess(7);
}

/* Every name of Rust's own library that the file asks for (maker face). */
extern "C" void tm_rust_panic(void) { fprintf(stderr, "[gamefile] the game's code stopped itself (a panic)\n"); abort(); }

namespace {
constexpr uint32_t HEAD = 192, PIECE = 4u << 20;      /* gamefile.rs */
struct Part { uint32_t at, size, bytes; };
struct Head { char magic[8]; uint8_t sum[32]; char id[24]; uint32_t image, exports, exports_size, imports, imports_size, fix, rel32, abs64, names, progs, progs_size, pdata, pdata_size; Part part[4]; uint32_t skip; };
static_assert(sizeof(Head) == 168);

uint8_t* s_base; Head s_h; const uint32_t* s_names; std::vector<const char*> s_progs;      /* for crash reports */

/* The file's bytes at once to where they run, the checksum of each 4 MB beside it. */
bool read_all(HANDLE f, uint8_t* to, uint64_t size, uint8_t sum[32], DWORD* err)
{
    const uint64_t n = (size - 40 + PIECE - 1) / PIECE; std::vector<uint8_t> each(32 * n); std::atomic<uint64_t> read{0}, next{0}; std::atomic<bool> bad{false};
    const auto end = [&](uint64_t i) { const uint64_t e = 40 + (i + 1) * PIECE; return e < size ? e : size; };
    const auto work = [&] {
        for (uint64_t i; (i = next.fetch_add(1)) < n;) {
            for (uint64_t r; (r = read.load(std::memory_order_acquire)) <= i;) { if (bad) return; read.wait(r); }
            if (bad) return; if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, to + 40 + i * PIECE, (ULONG)(end(i) - (40 + i * PIECE)), &each[32 * i], 32)) bad = true;
        } };
    unsigned k = std::thread::hardware_concurrency(); k = k > 8 ? 7 : k > 1 ? k - 1 : 0; std::vector<std::thread> t; for (unsigned i = 0; i < k; i++) t.emplace_back(work);
    uint64_t at = 0; for (uint64_t i = 0; i < n && !bad; i++) { while (at < end(i)) { DWORD got = 0; if (!ReadFile(f, to + at, (DWORD)(end(i) - at), &got, nullptr) || !got) { *err = GetLastError(); bad = true; break; } at += got; } read.store(i + 1, std::memory_order_release); read.notify_all(); }
    if (bad) { read.store(n); read.notify_all(); } work(); for (auto& x : t) x.join();
    return !bad && !BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, each.data(), (ULONG)each.size(), sum, 32);
}

/* Room of this size with all of it, and all of the program, within 2 GB of each other. */
uint8_t* room_near(size_t size)
{
    const uint8_t* exe = (const uint8_t*)GetModuleHandleW(nullptr); const auto* nt = (const IMAGE_NT_HEADERS*)(exe + ((const IMAGE_DOS_HEADER*)exe)->e_lfanew); const uintptr_t lo = (uintptr_t)exe, hi = lo + nt->OptionalHeader.SizeOfImage, reach = 0x7ff00000;
    MEMORY_BASIC_INFORMATION m; constexpr uintptr_t G = 0xffff;
    for (uintptr_t a = hi; a + size < lo + reach && VirtualQuery((void*)a, &m, sizeof m);) {
        const uintptr_t b = ((uintptr_t)m.BaseAddress + G) & ~G, e = (uintptr_t)m.BaseAddress + m.RegionSize;
        if (m.State == MEM_FREE && b >= hi && b + size <= e && b + size < lo + reach) if (void* p = VirtualAlloc((void*)b, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return (uint8_t*)p;
        a = e; }
    for (uintptr_t a = lo - 1; a > 0x10000 && a + reach > hi && VirtualQuery((void*)a, &m, sizeof m);) {
        const uintptr_t b = (uintptr_t)m.BaseAddress, e = b + m.RegionSize; if (m.State == MEM_FREE && m.RegionSize >= size) { const uintptr_t p = (e - size) & ~G; if (p >= b && p + reach > hi) if (void* q = VirtualAlloc((void*)p, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return (uint8_t*)q; }
        if (!b) break; a = b - 1; }
    return nullptr;
}

int code_name(const void* address, char* out, unsigned size)
{
    const uint8_t* p = (const uint8_t*)address; if (!s_base || p < s_base + s_h.part[0].at || p >= s_base + s_h.part[0].at + s_h.part[0].size) return 0;
    const uint32_t at = (uint32_t)(p - s_base); uint32_t lo = 0, hi = s_h.names; while (lo < hi) { const uint32_t mid = (lo + hi) / 2; if (s_names[2 * mid] <= at) lo = mid + 1; else hi = mid; }
    if (!lo) { snprintf(out, size, "game+0x%X", at); return 1; }
    const uint32_t n = s_names[2 * lo - 1], off = at - s_names[2 * lo - 2], a = n & 0x0fffffffu; static const char* const form[] = { "func_%08X+0x%X", "rf_%08X+0x%X", "sv_%08X+0x%X", "func_%08X_lifted+0x%X" };
    if (n >> 31) snprintf(out, size, "%s:%05X+0x%X", (n >> 20 & 0x7ff) < s_progs.size() ? s_progs[n >> 20 & 0x7ff] : "?", n & 0xfffff, off); else snprintf(out, size, form[n >> 28 & 3], a, off);
    return 1;
}

std::wstring wide(const std::string& s)      /* arguments and variables: UTF-8 with our manifest, else the system's */
{
    for (UINT cp : { (UINT)CP_UTF8, (UINT)CP_ACP }) { const int n = MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, s.data(), (int)s.size(), nullptr, 0); if (n > 0) { std::wstring w((size_t)n, 0); MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), w.data(), n); return w; } }
    return {};
}
std::string narrow(const std::wstring& w) { const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s((size_t)(n > 0 ? n : 0), 0); if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }

/* TM_GAME_FILE, else <the program's folder>\..\code\<id>.dat (a player's folder: game\program\EBOOT.ELF, game\code\), else beside this program (there also as game.dat, as our own build writes it). */
std::vector<std::wstring> places(const char* eboot)
{
    std::vector<std::wstring> v; if (const wchar_t* e = _wgetenv(L"TM_GAME_FILE"); e && *e) { v.push_back(e); return v; }
    const std::wstring name = wide(std::string(g_tm_gameface->id) + ".dat"); std::wstring d = wide(eboot ? eboot : ""); size_t p = d.find_last_of(L"\\/"); d = p == d.npos ? L"." : d.substr(0, p); v.push_back(d + L"\\..\\code\\" + name);
    wchar_t exe[2048]; const DWORD n = GetModuleFileNameW(nullptr, exe, 2048); if (n && n < 2048) { d.assign(exe, n); p = d.find_last_of(L"\\/"); if (p != d.npos) { v.push_back(d.substr(0, p + 1) + name); v.push_back(d.substr(0, p + 1) + L"game.dat"); } }
    return v;
}
}

extern "C" const uint8_t* tm_gamefile_sum(void) { return s_base ? s_h.sum : nullptr; }
extern "C" int tm_gamefile_load(const char* eboot, const char** head, const char** line)
{
    if (!g_tm_gameface) return 1;
    const tm_gameface& F = *g_tm_gameface; LARGE_INTEGER t0, t1, t2, hz; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&t0);
    const auto ms = [&](LARGE_INTEGER a, LARGE_INTEGER b) { return (b.QuadPart - a.QuadPart) * 1000.0 / hz.QuadPart; };
    std::wstring path; HANDLE f = INVALID_HANDLE_VALUE; DWORD err = 0;
    for (const auto& p : places(eboot)) { path = p; f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (f != INVALID_HANDLE_VALUE) break; const DWORD e = GetLastError(); if (!err || err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) err = e; }
    *line = "Open Calypso: it puts this right. If it does not,\ndelete the folder \"game\\code\" and open Calypso again.";      /* (its Setup comes back by itself when the file is not there or too short) */
    const auto fail = [&](const std::string& what, const char* player) { fprintf(stderr, "[gamefile] %s: %s\n", narrow(path).c_str(), what.c_str()); *head = player; if (f != INVALID_HANDLE_VALUE) CloseHandle(f); return 0; };
    const char* const again = "THE GAME'S CODE IS MISSING OR DAMAGED", * const other = "THE GAME'S CODE IS FOR ANOTHER CALYPSO";
    if (f == INVALID_HANDLE_VALUE) return fail(err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND ? "is not there" : "cannot be opened (Windows error " + std::to_string(err) + ")", again);
    Head h; DWORD got = 0; LARGE_INTEGER len; if (!GetFileSizeEx(f, &len) || !ReadFile(f, &h, sizeof h, &got, nullptr)) return fail("cannot be read (Windows error " + std::to_string(GetLastError()) + ")", again);
    if (got != sizeof h || memcmp(h.magic, "CALYPSO1", 8)) return fail("is no game file", again);
    h.id[23] = 0; if (strcmp(h.id, F.id)) return fail(std::string("belongs to another version of Calypso (") + h.id + ", this one needs " + F.id + ")", other);
    /* before anything is trusted: do the numbers fit the file and each other? */
    const uint64_t L = (uint64_t)len.QuadPart, tables = (((uint64_t)HEAD + h.exports_size + h.imports_size + h.progs_size + 3) & ~3ull) + 4ull * ((uint64_t)h.fix + h.rel32 + h.abs64 + 2ull * h.names);
    bool ok = L < 0x40000000 && h.image < 0x40000000 && !(h.skip & 4095) && !(h.image & 4095) && tables <= (uint64_t)h.skip + 4096 && h.pdata == h.part[2].at && h.pdata_size == h.part[2].bytes; uint64_t last = 4096, tail = 0;
    for (const Part& p : h.part) { ok = ok && !(p.at & 4095) && p.at >= last && p.bytes <= p.size && (uint64_t)p.at + p.size <= h.image && (uint64_t)p.at + p.bytes + h.skip <= L; last = (uint64_t)p.at + p.size; if (p.bytes) tail = (uint64_t)p.at + p.bytes + h.skip; }
    if (!ok || tail != L) return fail("is damaged (its parts do not fit)", again);
    uint8_t* const room = room_near((size_t)h.skip + h.image); if (!room) { *line = "Close some other programs, then start again."; return fail("no room in memory near the program (" + std::to_string(((uint64_t)h.skip + h.image) >> 20) + " MB, Windows error " + std::to_string(GetLastError()) + ")", "NOT ENOUGH MEMORY"); }
    uint8_t sum[32]; SetFilePointer(f, 0, nullptr, FILE_BEGIN); err = 0;
    if (!read_all(f, room, L, sum, &err) || memcmp(sum, h.sum, 32) || memcmp(room, &h, sizeof h)) { VirtualFree(room, 0, MEM_RELEASE); return fail(err ? "cannot be read (Windows error " + std::to_string(err) + ")" : "is damaged (checksum)", again); }
    CloseHandle(f); f = INVALID_HANDLE_VALUE; QueryPerformanceCounter(&t1);

    /* the checksum is right: from here on the tables are what the maker wrote */
    uint8_t* const base = room + h.skip; const char* q = (const char*)room + HEAD; const auto u32 = [](const void* p) { uint32_t v; memcpy(&v, p, 4); return v; };
    std::unordered_map<std::string_view, uint8_t*> offered; offered.reserve(h.exports * 2); for (uint32_t i = 0; i < h.exports; i++) { const std::string_view n(q + 4); offered[n] = base + u32(q); q += 5 + n.size(); }
    std::unordered_map<std::string_view, uint64_t> here; here.reserve(F.outside * 2); for (unsigned i = 0; i < F.outside; i++) here[F.out[i]] = (uint64_t)(uintptr_t)F.at[i];
    struct Need { uint32_t n32, n64; uint64_t at; }; std::vector<Need> need; std::string lack;
    for (uint32_t i = 0; i < h.imports; i++) { const std::string_view n(q + 8); const auto e = here.find(n); if (e == here.end()) (lack += ' ') += n; need.push_back({ u32(q), u32(q + 4), e == here.end() ? 0 : e->second }); q += 9 + n.size(); }
    for (uint32_t i = 0; i < h.progs; i++) { s_progs.push_back(q); q += strlen(q) + 1; }
    for (unsigned i = 0; i < F.doors; i++) if (!offered.count(F.door[i])) (lack += ' ') += F.door[i];
    const auto table = [&](const char* n) { const auto e = offered.find(n); if (e == offered.end()) { (lack += ' ') += n; return (uint8_t*)nullptr; } return e->second; };
    uint8_t* const rows = table("function_table"), * const count = table("function_table_count"), * const sv = table("function_table_sv");
    const uint32_t* w = (const uint32_t*)(((uintptr_t)q + 3) & ~(uintptr_t)3); bool away = false;
    for (uint32_t i = 0; i < h.fix; i++) *(uint64_t*)(base + *w++) += (uint64_t)(uintptr_t)base;
    for (const Need& n : need) { const int64_t d = (int64_t)(n.at - (uint64_t)(uintptr_t)base); for (uint32_t i = 0; i < n.n32; i++) { int32_t* p = (int32_t*)(base + *w++); const int64_t v = *p + d; away = away || (n.at && v != (int32_t)v); *p = (int32_t)v; } }
    for (const Need& n : need) for (uint32_t i = 0; i < n.n64; i++) *(uint64_t*)(base + *w++) += n.at;
    if (away) lack += " (more than 2 GB away)";
    if (!lack.empty()) { VirtualFree(room, 0, MEM_RELEASE); s_progs.clear(); return fail("does not fit this program:" + lack, other); }
    s_names = w;
    DWORD old; const DWORD right[4] = { PAGE_EXECUTE_READ, PAGE_READONLY, PAGE_READONLY, PAGE_READWRITE }; ok = VirtualProtect(room, (size_t)h.skip + 4096, PAGE_READONLY, &old) != 0;      /* never writable and executable at once */
    for (int i = 0; i < 4; i++) if (h.part[i].size) ok = ok && VirtualProtect(base + h.part[i].at, h.part[i].size, right[i], &old);
    FlushInstructionCache(GetCurrentProcess(), base, h.image);
    if (!ok || !RtlAddFunctionTable((PRUNTIME_FUNCTION)(base + h.pdata), h.pdata_size / 12, (DWORD64)(uintptr_t)base)) { *line = "A virus scanner may be in the way. Let it allow Calypso, then start again."; return fail("Windows does not let the code run (error " + std::to_string(GetLastError()) + ")", "WINDOWS DOES NOT LET THE GAME RUN"); }
    ppu_set_function_table(rows, (const uint64_t*)count, (const uintptr_t*)sv); for (unsigned i = 0; i < F.doors; i++) F.slot[i] = offered[F.door[i]];
    s_h = h; s_base = base; tm_game_code_lo = (uintptr_t)base + h.part[0].at; tm_game_code_hi = tm_game_code_lo + h.part[0].size; g_ps3_code_name_hook = code_name; QueryPerformanceCounter(&t2);
    fprintf(stderr, "[gamefile] %s: %s, %.1f MB at %p (the program is at %p), read and checked in %.0f ms, put in place in %.0f ms; %u functions, %u SPU programs\n", narrow(path).c_str(), h.id, L / 1e6, (void*)base, (void*)GetModuleHandleW(nullptr), ms(t0, t1), ms(t1, t2), (unsigned)*(const uint64_t*)count, h.progs);
    return 1;
}
#else
extern "C" uintptr_t tm_game_code_lo = 0, tm_game_code_hi = 0;
extern "C" int tm_gamefile_load(const char*, const char**, const char**) { return 1; }
extern "C" const uint8_t* tm_gamefile_sum(void) { return nullptr; }
extern "C" void tm_door_closed(int) {}
#endif

// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * WHO HOLDS THE GAME. A match that stands still says so: which thread holds it, and where in the game's own code.
 *
 * Until 1.1.12 a player's log said "match frame stuck for 4 s", written by the thread of the picture (so nothing at all when that one stood), and the places where the threads are only after 20 to 40 s, when he had long closed the
 * window; and a new start wrote over the log. So twelve games of one room stood still at once and nobody could say where.
 * A thread of its own looks four times a second whether the title has asked for a picture. Has none come for 3 s, it writes, once at 3 s, at 10 s and at 30 s:
 *   - the game thread: sixteen looks 15 ms apart, what is the same in all of them (the functions that wait or go round and round) and what lies above it, its registers and the title's own chain of calls;
 *   - every other thread: does it work or wait, where, and since when with which call of the system;
 *   - the match: map, mode, and for each place the car, its health, its place, speed and spin; what is no number, or faster than anything drives, is marked;
 *   - which of our cars' specials are going on.
 * The same words go into the file standstill.txt beside the log. The next start puts them into its own log ("[stood]"), so a player who starts again and only then reports it still hands them in.
 * Between two matches (menus, a level that loads from a slow disk) it waits for 20 s in place of 3: a picture that stays away there is mostly no standstill.
 * Nothing is changed by it: a game that stands does not feel it, one that runs is never stopped. It ends nobody's game.
 *
 * TM_STANDSTILL=0 off; =<ms> (tests) so many ms instead of 3000. Names of functions: func_/rf_/sv_ = the game's code by its address on the console, rva = this program (twistedmetal.map, tools/rva.py).
 */
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "../../ps3recomp/runtime/syscalls/sys_ppu_thread.h"
#include "../../ps3recomp/runtime/platform/ps3_backtrace.h"
#include "tm_version.h"

extern "C" uint8_t* vm_base;
extern "C" uint32_t cellGcm_flip_request_count(void);
extern "C" volatile long g_tm_frame_upd;             /* hle_extra.cpp: frames of the match */
extern "C" uint32_t g_last_hle_nid; extern "C" const char* g_last_hle_name; extern "C" const char* g_hle_inflight[];
extern "C" ppu_context* volatile g_ppu_main_ctx;     /* ppu_loader.cpp: the game thread's registers */
extern "C" uintptr_t tm_game_code_lo, tm_game_code_hi;
void tm_newcars_standstill(void (*say)(const char*));  /* tm_newcars_special.cpp: which specials go on */

namespace {
DWORD s_game;      /* the game thread */
FILE* s_file;
void say(const char* form, ...)
{
    char b[1400]; va_list a; va_start(a, form); vsnprintf(b, sizeof b, form, a); va_end(a);
    fprintf(stderr, "[stand] %s\n", b); if (s_file) fprintf(s_file, "%s\n", b);
}
void say_line(const char* t) { say("%s", t); }

/* ---- where a thread is: it is stopped only while its registers and its stack are copied, and nothing that could wait for a lock of its is called meanwhile ---- */
constexpr size_t MOST = 1u << 20, ROOM = 1u << 20;      /* of a stack; zeros behind it, for a frame that lies across the end */
alignas(16) uint8_t s_stack[MOST + ROOM];
constexpr int DEEP = 64;
struct Look { int n = 0; uint64_t at[DEEP]; CONTEXT c; bool ok = false; };
void look(HANDLE th, Look& k)
{
    k.n = 0; k.ok = false; CONTEXT& c = k.c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    uint64_t lo = 0; size_t n = 0;
    if (SuspendThread(th) == (DWORD)-1) return;
    if (GetThreadContext(th, &c)) { MEMORY_BASIC_INFORMATION m;
        if (VirtualQuery((LPCVOID)(uintptr_t)c.Rsp, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
            lo = c.Rsp & ~15ull; const uint64_t end = (uint64_t)(uintptr_t)m.BaseAddress + m.RegionSize; n = (size_t)(end - lo); if (n > MOST) n = MOST; memcpy(s_stack, (const void*)(uintptr_t)lo, n); } }
    ResumeThread(th);
    if (!n) return;
    k.ok = true; const uint64_t here = (uint64_t)(uintptr_t)s_stack; if (n < MOST) memset(s_stack + n, 0, n + 65536 < sizeof s_stack ? 65536 : sizeof s_stack - n);
    CONTEXT w = c; DWORD64* const reg = &w.Rax;      /* Rax, Rcx, Rdx, Rbx, Rsp, Rbp, Rsi, Rdi, R8 .. R15 */
    while (k.n < DEEP && w.Rip) {
        k.at[k.n++] = w.Rip;
        for (int i = 0; i < 16; i++) if (reg[i] >= lo && reg[i] < lo + n) reg[i] = reg[i] - lo + here;      /* the copy instead of the stack itself */
        if (w.Rsp < here || w.Rsp > here + n - 8 || (w.Rsp & 7)) break;
        DWORD64 base = 0; const PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(w.Rip, &base, nullptr);
        if (f) { const uint8_t* u = (const uint8_t*)(uintptr_t)(base + (f->UnwindData & ~1u)); const int fr = (f->UnwindData & 1u) ? 0 : u[3] & 15;      /* its stack begins where a register says: is it one of this stack? */
            if (fr && (reg[fr] < here || reg[fr] > here + n + 4096)) break;
            void* data; DWORD64 frame; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, w.Rip, f, &w, &data, &frame, nullptr); }
        else if (k.n == 1) { w.Rip = *(const DWORD64*)(uintptr_t)w.Rsp; w.Rsp += 8; }
        else break; }
}
std::string name_of(uint64_t at) { char b[300]; return ps3_code_name((const void*)(uintptr_t)at, b, sizeof b); }
bool game_code(uint64_t at) { return at >= tm_game_code_lo && at < tm_game_code_hi; }
void chain(const char* head, const uint64_t* at, int n)
{
    std::string t = head; int k = 0;
    for (int i = 0; i < n; i++) { t += k++ ? " < " : " "; t += name_of(at[i]); if (t.size() > 700 && i + 1 < n) { say("%s", t.c_str()); t = "    <"; k = 0; } }
    say("%s", t.c_str());
}
uint64_t worked(HANDLE th) { FILETIME a, b, k, u; if (!GetThreadTimes(th, &a, &b, &k, &u)) return 0; return ((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime); }      /* 100 ns */
std::string called(HANDLE th, DWORD id)      /* what a thread is called, else where it began */
{
    typedef HRESULT (WINAPI* get_fn)(HANDLE, PWSTR*); static const get_fn get = (get_fn)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetThreadDescription");
    std::string s; PWSTR w = nullptr; if (get && SUCCEEDED(get(th, &w)) && w) { for (int i = 0; w[i] && i < 60; i++) s += w[i] < 128 && w[i] >= 32 ? (char)w[i] : '?'; LocalFree(w); }
    if (id == s_game) return "THE GAME THREAD"; if (!s.empty()) return s;
    typedef LONG (WINAPI* ask_fn)(HANDLE, int, PVOID, ULONG, PULONG); static const ask_fn ask = (ask_fn)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
    void* from = nullptr; if (ask && ask(th, 9 /* ThreadQuerySetWin32StartAddress */, &from, sizeof from, nullptr) >= 0 && from) return "began at " + name_of((uint64_t)(uintptr_t)from); return "no name";
}

/* ---- the title's memory, read beside the game thread ---- */
uint32_t rd(uint32_t a) { const uint8_t* p = vm_base + a; return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
float rf(uint32_t a) { const uint32_t u = rd(a); float f; memcpy(&f, &u, 4); return f; }
bool there(uint32_t a) { if (a < 0x10000u) return false; MEMORY_BASIC_INFORMATION m; return VirtualQuery(vm_base + a, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS)); }
void guest_chain(const char* head, const ppu_context* c)      /* the title's own stack: whom it goes back to */
{
    std::string t = head; char b[32]; snprintf(b, sizeof b, " lr %08X |", (uint32_t)c->lr); t += b; uint32_t sp = (uint32_t)c->gpr[1];
    for (int i = 0; i < 32 && there(sp) && !(sp & 15u); i++) { const uint32_t up = rd(sp + 4); if (up <= sp || up - sp > 0x200000u || !there(up + 0x14u)) break; snprintf(b, sizeof b, " %08X", rd(up + 0x14u)); t += b; sp = up; }
    say("%s", t.c_str());
}
constexpr uint32_t CARS = 0x012BB0F0u, V_HEALTH = 0x28u, V_TYPE = 0x68u, V_KIND = 0x94u, V_BODY = 0x5A48u, V_COPTER = 0x59F4u, MODE = 0x016519D5u, MAP = 0x0121B620u, HERE = 0x0156CF30u, B_PLACE = 0x120u, B_SPEED = 0x1B0u, B_SPIN = 0x1C0u;
void match()
{
    say("map %u, mode %u, this PC is number %d; %ld frames of the match, %u pictures asked for", rd(MAP), vm_base[MODE], (int)rd(HERE), (long)g_tm_frame_upd, cellGcm_flip_request_count());
    for (uint32_t p = 0; p < 18u; p++) { const uint32_t v = rd(CARS + 4 * p); if (!there(v) || !there(v + V_BODY)) continue; const uint32_t b = rd(v + (vm_base[v + V_KIND] == 2 ? V_COPTER : V_BODY)); char t[400];
        int k = snprintf(t, sizeof t, "  place %2u: car %u, health %.0f", p, rd(v + V_TYPE), rf(v + V_HEALTH));
        if (!there(b)) { say("%s, no body (%08X)", t, b); continue; }
        const char* wrong = ""; for (uint32_t o : { B_PLACE, B_SPEED, B_SPIN }) for (uint32_t i = 0; i < 3; i++) { const float f = rf(b + o + 4 * i); if (!std::isfinite(f)) wrong = "  <== NO NUMBER"; else if (!*wrong && std::fabs(f) > (o == B_SPIN ? 200.f : o == B_SPEED ? 900.f : 20000.f)) wrong = "  <== far too much"; }
        snprintf(t + k, sizeof t - k, ", at %.1f %.1f %.1f, speed %.1f %.1f %.1f, spin %.1f %.1f %.1f%s", rf(b + B_PLACE), rf(b + B_PLACE + 4), rf(b + B_PLACE + 8), rf(b + B_SPEED), rf(b + B_SPEED + 4), rf(b + B_SPEED + 8), rf(b + B_SPIN), rf(b + B_SPIN + 4), rf(b + B_SPIN + 8), wrong);
        say("%s", t); }
}

struct Thread { DWORD id; HANDLE h; uint64_t w0, w1; };
constexpr int LOOKS = 16;
Look s_look[LOOKS];
void report(double since, int nth)
{
    say("===== Calypso " TM_VERSION ": THE GAME STANDS STILL for %.1f s (look %d). The last call of the system was %s (%08X)", since, nth, g_last_hle_name ? g_last_hle_name : "none", g_last_hle_nid);
    std::vector<Thread> all; const DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId(); THREADENTRY32 te; te.dwSize = sizeof te;
    if (HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); snap != INVALID_HANDLE_VALUE) {
        if (Thread32First(snap, &te)) do { if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue; if (HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID)) all.push_back({ te.th32ThreadID, h, worked(h), 0 }); } while (Thread32Next(snap, &te));
        CloseHandle(snap); }
    LARGE_INTEGER hz, t0, t1; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&t0);
    /* the game thread, again and again */
    for (const Thread& t : all) if (t.id == s_game) { int got = 0; for (int i = 0; i < LOOKS; i++) { look(t.h, s_look[got]); if (s_look[got].n) got++; Sleep(15); }
        if (!got) { say("the game thread could not be looked at"); break; }
        const Look& last = s_look[got - 1]; int same = last.n;      /* so many of the outer frames are the same in all looks */
        for (int i = 0; i < got - 1; i++) { int k = 0; while (k < same && k < s_look[i].n && s_look[i].at[s_look[i].n - 1 - k] == last.at[last.n - 1 - k]) k++; same = k; }
        bool still = true; for (int i = 0; i < got; i++) still = still && s_look[i].n == last.n && s_look[i].at[0] == last.at[0] && same == last.n;
        say("the game thread, %d looks in %d ms: %s", got, got * 15, still ? "it did not move" : "it moves");
        if (!still && same < last.n) { std::vector<std::pair<std::string, int>> top;      /* who goes round: the first frame that changes, and what it was in */
            for (int i = 0; i < got; i++) { const Look& q = s_look[i]; if (q.n <= same) continue; std::string a = name_of(q.at[q.n - 1 - same]); const std::string in = a.substr(0, a.find('+')); bool had = false; for (auto& e : top) if (e.first == in) e.second++, had = true; if (!had) top.push_back({ in, 1 }); }
            std::string l = "  goes round in:"; for (const auto& e : top) l += " " + e.first + " x" + std::to_string(e.second) + ";"; say("%s", l.c_str());
            std::vector<std::pair<std::string, int>> in; for (int i = 0; i < got; i++) for (int j = 0; j < s_look[i].n; j++) if (game_code(s_look[i].at[j])) { std::string a = name_of(s_look[i].at[j]); a = a.substr(0, a.find('+')); bool had = false; for (auto& e : in) if (e.first == a) e.second++, had = true; if (!had) in.push_back({ a, 1 }); break; }
            l = "  innermost of the game's code:"; for (const auto& e : in) l += " " + e.first + " x" + std::to_string(e.second) + ";"; say("%s", l.c_str()); }
        if (same) chain("  always there:", last.at + (last.n - same), same);
        if (!still) { chain("  a look:", last.at, last.n - same < 24 ? last.n - same : 24); const Look& q = s_look[got / 2]; if (q.n > same) chain("  another:", q.at, q.n - same < 24 ? q.n - same : 24); }
        const CONTEXT& c = last.c; say("  registers: rip %016llX rax %llX rcx %llX rdx %llX rbx %llX rsi %llX rdi %llX rbp %llX r8 %llX r9 %llX r10 %llX r11 %llX r12 %llX r13 %llX r14 %llX r15 %llX", c.Rip, c.Rax, c.Rcx, c.Rdx, c.Rbx, c.Rsi, c.Rdi, c.Rbp, c.R8, c.R9, c.R10, c.R11, c.R12, c.R13, c.R14, c.R15); }
    if (const ppu_context* g = g_ppu_main_ctx) { guest_chain("  as the title sees it:", g); std::string l = "  r:"; char b[24]; for (int i = 1; i < 32; i++) { snprintf(b, sizeof b, " %X", (uint32_t)g->gpr[i]); l += b; } say("%s; ctr %X", l.c_str(), (uint32_t)g->ctr); l = "  f:"; for (int i = 0; i < 32; i++) { snprintf(b, sizeof b, " %.5g", g->fpr[i]); l += b; } say("%s", l.c_str()); }
    match(); tm_newcars_standstill(say_line);
    /* all the others: which work, which wait; those who stand at the same place stand in one line */
    QueryPerformanceCounter(&t1); const double took = (double)(t1.QuadPart - t0.QuadPart) / (double)hz.QuadPart; for (Thread& t : all) t.w1 = worked(t.h);
    struct Same { std::vector<uint64_t> at; std::string who; int n; }; std::vector<Same> wait;
    for (const Thread& t : all) { const double part = took > 0 ? (double)(t.w1 - t.w0) / 1e7 / took : 0; Look k; look(t.h, k); const std::string n = called(t.h, t.id); char b[200];
        if (t.id == s_game) { say("%s has worked %.0f %% of the time", n.c_str(), 100 * part); continue; }
        if (part > .2) { snprintf(b, sizeof b, "%s (%lu) WORKS, %.0f %%:", n.c_str(), (unsigned long)t.id, 100 * part); chain(b, k.at, k.n < 20 ? k.n : 20); continue; }
        std::vector<uint64_t> at(k.at, k.at + (k.n < 14 ? k.n : 14)); bool had = false; for (Same& s : wait) if (s.at == at) { s.n++; if (s.who.size() < 200) s.who += ", " + n; had = true; break; }
        if (!had) wait.push_back({ at, n, 1 }); }
    for (const Same& s : wait) { const std::string h = (s.n > 1 ? std::to_string(s.n) + " wait: " : std::string("waits: ")) + s.who + ":"; chain(h.c_str(), s.at.data(), (int)s.at.size()); }
    for (int i = 0; i < PPU_THREAD_MAX; i++) { const ppu_thread_info& t = g_ppu_threads[i]; if (t.state != PPU_THREAD_STATE_RUNNING) continue; const uint64_t id = t.ctx.thread_id; char b[140]; snprintf(b, sizeof b, "title's thread %llu '%.40s' in %s:", (unsigned long long)id, t.name, id < 64 && g_hle_inflight[id] ? g_hle_inflight[id] : "its own code"); guest_chain(b, &t.ctx); }
    for (const Thread& t : all) CloseHandle(t.h);
    say("===== end of look %d", nth); fflush(stderr);
}

DWORD WINAPI watch(LPVOID arg)
{
    const DWORD first = (DWORD)(uintptr_t)arg; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    uint32_t pictures = cellGcm_flip_request_count(); ULONGLONG since = GetTickCount64(), before = since, played = 0; long frames = 0; int said = 0, stands = 0;
    /* No window any more: the program is being closed and takes its time over it. That is no standstill (seen 01-01: 3 s at the end of a test, and the next start told of it). */
    const auto closing = [] { static bool had; struct Mine { DWORD pid; bool yes; } w{ GetCurrentProcessId(), false };
        EnumWindows([](HWND h, LPARAM p) -> BOOL { Mine& w = *(Mine*)p; DWORD id = 0; GetWindowThreadProcessId(h, &id); if (id != w.pid || !IsWindowVisible(h)) return TRUE; w.yes = true; return FALSE; }, (LPARAM)&w); if (w.yes) had = true; return had && !w.yes; };
    for (;;) { Sleep(250); if (closing()) continue; if (const long f = g_tm_frame_upd; f != frames) { frames = f; played = GetTickCount64(); } const uint32_t n = cellGcm_flip_request_count(); const ULONGLONG t = GetTickCount64();
        if (t - before > 2000) since += t - before - 250;      /* this PC slept, or nobody here was given a processor: no standstill of the game */
        before = t;
        if (n != pictures) { if (said) { fprintf(stderr, "[stand] the game goes on after %.1f s\n", (double)(t - since) / 1000); if (FILE* f = fopen("standstill.txt", "ab")) { fprintf(f, "the game went on after %.1f s\n", (double)(t - since) / 1000); fclose(f); } fflush(stderr); } pictures = n; since = t; said = 0; continue; }
        if (g_tm_frame_upd <= 0 || stands >= 60 || said >= 3) continue;      /* before the first match: the start has its own words (boot_main.cpp) */
        const DWORD much = played + 1500 > since ? 0 : first < 3000 ? first * 6 : 17000, due[3] = { first + much, first + much + 7000, first + much + 27000 }; if (t - since < due[said]) continue;      /* `played`: was the match going on when the pictures stopped? */
        said++; stands++; s_file = fopen("standstill.txt", said == 1 && stands > 3 ? "wb" : "ab"); if (much) say("(no match was going on: a level that loads, or the menus)"); report((double)(t - since) / 1000, said); if (s_file) fclose(s_file); s_file = nullptr; }
}
}

/* Called by the game thread itself right before the title begins. */
extern "C" void tm_standstill_start(void)
{
    s_game = GetCurrentThreadId(); DWORD first = 3000; if (const char* e = getenv("TM_STANDSTILL")) { first = (DWORD)atoi(e); if (!first) return; }
    if (FILE* f = fopen("standstill.txt", "rb")) {      /* what the start before this one had to say */
        char l[1500]; int n = 0; while (n < 700 && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; fprintf(stderr, "[stood] %s\n", l); n++; } fclose(f); DeleteFileA("standstill_before.txt"); MoveFileA("standstill.txt", "standstill_before.txt"); }
    HANDLE h = CreateThread(nullptr, 1u << 20, watch, (LPVOID)(uintptr_t)first, 0, nullptr); if (h) CloseHandle(h);
}
#else
extern "C" void tm_standstill_start(void) {}
#endif
